#include "scope_input.h"
#include "board_config.h"

#include "inc/hw_memmap.h"
#include "inc/hw_types.h"
#include "inc/hw_gpio.h"
#include "driverlib/sysctl.h"
#include "driverlib/gpio.h"

#define DEBOUNCE_MS         20U     /* 20ms 按键消抖 */
#define LONG_PRESS_MS       700U    /* 700ms 判定为长按 */
#define BTN_QUEUE_SIZE      8U      /* 8 深度环形按键队列，刷屏期间不丢按键 */

static volatile ScopeButton_t g_btn_queue[BTN_QUEUE_SIZE];
static volatile uint8_t       g_q_head = 0;
static volatile uint8_t       g_q_tail = 0;
static volatile int8_t        g_enc_delta = 0;

/* 3 路按键状态机: [0]=SW1(PF4), [1]=SW2(PF0), [2]=ENC_C(PC6) */
typedef struct {
    uint8_t  debounce_cnt;
    bool     stable_pressed;
    uint16_t hold_ms;
    bool     long_fired;
} KeyTracker_t;

static KeyTracker_t g_keys[3] = {0};

/* 正交编码器灰码状态迁移表 */
static const int8_t g_qem_table[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
};
static uint8_t g_enc_prev_ab = 0;
static int8_t  g_enc_accum   = 0;

void ScopeInput_Init(void)
{
    uint32_t enc_pins;

    /* 1. 使能 Port F 时钟 (板载按键 SW1/SW2 + RGB LED) */
    SysCtlPeripheralEnable(KEY_GPIO_PERIPH);
    while (!SysCtlPeripheralReady(KEY_GPIO_PERIPH)) {}

    /* 解锁 PF0 (SW2 默认被芯片锁定为 NMI，必须先写 LOCK_KEY 解锁) */
    HWREG(KEY_GPIO_BASE + GPIO_O_LOCK) = GPIO_LOCK_KEY;
    HWREG(KEY_GPIO_BASE + GPIO_O_CR)  |= KEY_PIN_SW2;
    HWREG(KEY_GPIO_BASE + GPIO_O_LOCK) = 0;

    GPIOPinTypeGPIOInput(KEY_GPIO_BASE, KEY_ALL_PINS);
    GPIOPadConfigSet(KEY_GPIO_BASE, KEY_ALL_PINS,
                     GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);

    GPIOPinTypeGPIOOutput(LED_GPIO_BASE, LED_PIN_RED | LED_PIN_BLUE | LED_PIN_GREEN);
    GPIOPinWrite(LED_GPIO_BASE, LED_PIN_RED | LED_PIN_BLUE | LED_PIN_GREEN, 0);

    /* 2. 初始化旋钮编码器 (PC4=A, PC5=B, PC6=C/SW, 内部上拉输入) */
    SysCtlPeripheralEnable(ENC_GPIO_PERIPH);
    while (!SysCtlPeripheralReady(ENC_GPIO_PERIPH)) {}
    GPIOPinTypeGPIOInput(ENC_GPIO_BASE, ENC_ALL_PINS);
    GPIOPadConfigSet(ENC_GPIO_BASE, ENC_ALL_PINS,
                     GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);

    enc_pins = GPIOPinRead(ENC_GPIO_BASE, ENC_PIN_A | ENC_PIN_B);
    g_enc_prev_ab = ((enc_pins & ENC_PIN_A) ? 2U : 0U) |
                    ((enc_pins & ENC_PIN_B) ? 1U : 0U);
}

static void push_button_event(ScopeButton_t evt)
{
    uint8_t next_head = (uint8_t)((g_q_head + 1U) % BTN_QUEUE_SIZE);
    if (evt != BTN_NONE && next_head != g_q_tail) {
        g_btn_queue[g_q_head] = evt;
        g_q_head = next_head;
    }
}

/*
 * 通用按键扫描:
 *   若 long_evt == BTN_NONE (如 SW1)，按下瞬间即触发 short_evt，响应最干脆零延迟；
 *   若设置了 long_evt (如 SW2 / 旋钮 C)，长按满 700ms 触发 long_evt，松手时若未满则触发 short_evt
 */
static void update_key(uint8_t slot,
                       bool pressed_now,
                       ScopeButton_t short_evt,
                       ScopeButton_t long_evt)
{
    KeyTracker_t *k = &g_keys[slot];

    if (pressed_now != k->stable_pressed) {
        if (++k->debounce_cnt >= DEBOUNCE_MS) {
            k->stable_pressed = pressed_now;
            k->debounce_cnt = 0;

            if (pressed_now) {
                k->hold_ms    = 0;
                k->long_fired = false;
                if (long_evt == BTN_NONE) {
                    push_button_event(short_evt);
                }
            } else {
                if (long_evt != BTN_NONE && !k->long_fired) {
                    push_button_event(short_evt);
                }
                k->hold_ms    = 0;
                k->long_fired = false;
            }
        }
    } else {
        k->debounce_cnt = 0;
        if (k->stable_pressed && long_evt != BTN_NONE && !k->long_fired) {
            if (++k->hold_ms >= LONG_PRESS_MS) {
                k->long_fired = true;
                push_button_event(long_evt);
            }
        }
    }
}

void ScopeInput_Tick1ms(void)
{
    uint32_t pf = GPIOPinRead(KEY_GPIO_BASE, KEY_ALL_PINS);
    uint32_t pc = GPIOPinRead(ENC_GPIO_BASE, ENC_ALL_PINS);
    uint8_t curr_ab, idx;
    int8_t step;

    /* 1. 扫描 SW1(按下即切 RUN/HOLD)、SW2(短按 AUTO / 长按切边沿)、旋钮 C(短按切项 / 长按切模式) */
    update_key(0, (pf & KEY_PIN_SW1) == 0, BTN_SW1_PRESS, BTN_NONE);
    update_key(1, (pf & KEY_PIN_SW2) == 0, BTN_SW2_SHORT, BTN_SW2_LONG);
    update_key(2, (pc & ENC_PIN_C)   == 0, BTN_ENC_SHORT, BTN_ENC_LONG);

    /* 2. 旋钮 A(PC4) / B(PC5) 正交解码 */
    curr_ab = ((pc & ENC_PIN_A) ? 2U : 0U) |
              ((pc & ENC_PIN_B) ? 1U : 0U);
    idx = (uint8_t)((g_enc_prev_ab << 2) | curr_ab);
    g_enc_prev_ab = curr_ab;

    step = g_qem_table[idx];
    if (step != 0) {
        g_enc_accum += step;
        if (g_enc_accum >= ENC_STEPS_PER_DETENT) {
            g_enc_delta++;
            g_enc_accum = 0;
        } else if (g_enc_accum <= -ENC_STEPS_PER_DETENT) {
            g_enc_delta--;
            g_enc_accum = 0;
        }
    }
}

ScopeButton_t ScopeInput_PopButton(void)
{
    ScopeButton_t btn = BTN_NONE;
    if (g_q_tail != g_q_head) {
        btn = g_btn_queue[g_q_tail];
        g_q_tail = (uint8_t)((g_q_tail + 1U) % BTN_QUEUE_SIZE);
    }
    return btn;
}

int8_t ScopeInput_PopEncoderDelta(void)
{
    int8_t d = g_enc_delta;
    g_enc_delta = 0;
    return d;
}

void ScopeInput_SetStatusLED(bool is_running, bool triggered)
{
    uint8_t mask = 0;
    if (is_running) {
        mask |= LED_PIN_GREEN;
        if (triggered) {
            mask |= LED_PIN_BLUE;
        }
    } else {
        mask |= LED_PIN_RED;
    }
    GPIOPinWrite(LED_GPIO_BASE, LED_PIN_RED | LED_PIN_BLUE | LED_PIN_GREEN, mask);
}
