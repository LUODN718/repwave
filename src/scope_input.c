#include "scope_input.h"
#include "board_config.h"

#include "inc/hw_memmap.h"
#include "inc/hw_types.h"
#include "inc/hw_gpio.h"
#include "driverlib/sysctl.h"
#include "driverlib/gpio.h"
#include "driverlib/interrupt.h"

#define DEBOUNCE_MS         20U     /* 20ms 按键消抖 */
#define LONG_PRESS_MS       700U    /* 700ms 判定为长按 */
#define BTN_QUEUE_SIZE      8U      /* 8 深度环形按键队列，刷屏期间不丢按键 */

static volatile ScopeButton_t g_btn_queue[BTN_QUEUE_SIZE];
static volatile uint8_t       g_q_head    = 0;
static volatile uint8_t       g_q_tail    = 0;
static volatile int8_t        g_enc_delta = 0;

/* 2 路板载按键状态机: [0]=SW1(PF4), [1]=SW2(PF0) */
typedef struct {
    uint8_t  debounce_cnt;
    bool     stable_pressed;
    uint16_t hold_ms;
    bool     long_fired;
} KeyTracker_t;

static KeyTracker_t g_keys[2] = {0};

/* 与 STM32 完全一致的 1ms SysTick 轮询 + 正交灰码状态迁移表 */
static const int8_t g_qem_table[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
};
static uint8_t g_enc_prev_ab = 0;
static int8_t  g_enc_accum   = 0;
static volatile uint32_t g_enc_edges = 0;   /* A/B 任意电平变化总次数 (诊断用) */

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

    /* 2. 使能 Port E 时钟: PE4 输出低电平 0V 供 C/COM 使用，PE1(A)/PE2(B) 上拉输入 */
    SysCtlPeripheralEnable(ENC_GPIO_PERIPH);
    while (!SysCtlPeripheralReady(ENC_GPIO_PERIPH)) {}

    GPIOPinTypeGPIOOutput(ENC_SW_GPIO_BASE, ENC_PIN_C);
    GPIOPinWrite(ENC_SW_GPIO_BASE, ENC_PIN_C, 0);

    GPIOPinTypeGPIOInput(ENC_GPIO_BASE, ENC_AB_PINS);
    GPIOPadConfigSet(ENC_GPIO_BASE, ENC_AB_PINS,
                     GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);

    enc_pins = GPIOPinRead(ENC_GPIO_BASE, ENC_AB_PINS);
    g_enc_prev_ab = (uint8_t)(((enc_pins & ENC_PIN_A) ? 2U : 0U) |
                              ((enc_pins & ENC_PIN_B) ? 1U : 0U));
    g_enc_accum = 0;
    g_enc_delta = 0;
}

static void push_button_event(ScopeButton_t evt)
{
    uint8_t next_head = (uint8_t)((g_q_head + 1U) % BTN_QUEUE_SIZE);
    if (evt != BTN_NONE && next_head != g_q_tail) {
        g_btn_queue[g_q_head] = evt;
        g_q_head = next_head;
    }
}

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

/* 1ms SysTick 中断: 与 STM32 一模一样的轮询解码方案 */
void ScopeInput_Tick1ms(void)
{
    uint32_t pf = GPIOPinRead(KEY_GPIO_BASE, KEY_ALL_PINS);
    uint32_t ab = GPIOPinRead(ENC_GPIO_BASE, ENC_AB_PINS);
    uint8_t curr_ab = (uint8_t)(((ab & ENC_PIN_A) ? 2U : 0U) |
                                ((ab & ENC_PIN_B) ? 1U : 0U));
    uint8_t idx = (uint8_t)((g_enc_prev_ab << 2) | curr_ab);
    int8_t step = g_qem_table[idx];

    /* 1. 板载双按键扫描 */
    update_key(0, (pf & KEY_PIN_SW1) == 0, BTN_SW1_SHORT, BTN_SW1_LONG);
    update_key(1, (pf & KEY_PIN_SW2) == 0, BTN_SW2_SHORT, BTN_SW2_LONG);

    /*
     * 2. 旋钮 A(PE1) / B(PE2) "回到卡位才计数"解码:
     *    EC11 在卡位静止时 A=B=1 (状态 11)。两个卡位之间累加合法步进方向，
     *    回到 11 时只要累加 |acc| >= 2 就计 1 格，中间丢 1~2 个边沿也不影响。
     */
    if (curr_ab != g_enc_prev_ab) {
        g_enc_edges++;
        g_enc_accum += step;
        if (curr_ab == 3U) {
            if (g_enc_accum >= 2) {
                g_enc_delta++;
            } else if (g_enc_accum <= -2) {
                g_enc_delta--;
            }
            g_enc_accum = 0;
        }
        g_enc_prev_ab = curr_ab;
    }
}

ScopeButton_t ScopeInput_PopButton(void)
{
    bool prev_disabled = IntMasterDisable();
    ScopeButton_t btn = BTN_NONE;
    if (g_q_tail != g_q_head) {
        btn = g_btn_queue[g_q_tail];
        g_q_tail = (uint8_t)((g_q_tail + 1U) % BTN_QUEUE_SIZE);
    }
    if (!prev_disabled) {
        IntMasterEnable();
    }
    return btn;
}

int8_t ScopeInput_PopEncoderDelta(void)
{
    bool prev_disabled = IntMasterDisable();
    int8_t d = g_enc_delta;
    g_enc_delta = 0;
    if (!prev_disabled) {
        IntMasterEnable();
    }
    return d;
}

void ScopeInput_GetRaw(uint8_t *a, uint8_t *b, uint32_t *edges)
{
    uint32_t ab = GPIOPinRead(ENC_GPIO_BASE, ENC_AB_PINS);
    if (a)     *a = (ab & ENC_PIN_A) ? 1U : 0U;
    if (b)     *b = (ab & ENC_PIN_B) ? 1U : 0U;
    if (edges) *edges = g_enc_edges;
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
