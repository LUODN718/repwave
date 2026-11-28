#include "scope_input.h"
#include "board_config.h"

#include "inc/hw_memmap.h"
#include "driverlib/sysctl.h"
#include "driverlib/gpio.h"

#define DEBOUNCE_TICKS  20U     /* 20ms 按键消抖 */

static volatile ScopeButton_t g_pending_btn = BTN_NONE;
static volatile int8_t        g_enc_delta   = 0;

/* 按键状态机缓存: [0]=MENU, [1]=RUN, [2]=CH, [3]=AUTO, [4]=ENC_SW */
static uint8_t g_btn_cnt[5]    = {0};
static bool    g_btn_stable[5] = {false};

/* EC11 正交编码器灰码状态迁移表 */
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
    /* 1. 初始化 4 个面板按键 (PC4 ~ PC7, 内部上拉, 按下低电平) */
    SysCtlPeripheralEnable(KEY_GPIO_PERIPH);
    while (!SysCtlPeripheralReady(KEY_GPIO_PERIPH)) {}
    GPIOPinTypeGPIOInput(KEY_GPIO_BASE, KEY_ALL_PINS);
    GPIOPadConfigSet(KEY_GPIO_BASE, KEY_ALL_PINS,
                     GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);

    /* 2. 初始化 EC11 旋转编码器 (PD0=A, PD1=B, PD2=SW, 内部上拉) */
    SysCtlPeripheralEnable(ENC_GPIO_PERIPH);
    while (!SysCtlPeripheralReady(ENC_GPIO_PERIPH)) {}
    GPIOPinTypeGPIOInput(ENC_GPIO_BASE, ENC_ALL_PINS);
    GPIOPadConfigSet(ENC_GPIO_BASE, ENC_ALL_PINS,
                     GPIO_STRENGTH_2MA, GPIO_PIN_TYPE_STD_WPU);

    uint32_t enc_pins = GPIOPinRead(ENC_GPIO_BASE, ENC_PIN_A | ENC_PIN_B);
    g_enc_prev_ab = ((enc_pins & ENC_PIN_A) ? 2U : 0U) |
                    ((enc_pins & ENC_PIN_B) ? 1U : 0U);

    /* 3. 初始化板载/面板状态 LED (PF1 红, PF2 蓝, PF3 绿) */
    SysCtlPeripheralEnable(LED_GPIO_PERIPH);
    while (!SysCtlPeripheralReady(LED_GPIO_PERIPH)) {}
    GPIOPinTypeGPIOOutput(LED_GPIO_BASE, LED_PIN_RED | LED_PIN_BLUE | LED_PIN_GREEN);
    GPIOPinWrite(LED_GPIO_BASE, LED_PIN_RED | LED_PIN_BLUE | LED_PIN_GREEN, 0);
}

static void sample_single_button(uint8_t slot, bool pressed_now, ScopeButton_t evt)
{
    if (pressed_now != g_btn_stable[slot]) {
        if (++g_btn_cnt[slot] >= DEBOUNCE_TICKS) {
            g_btn_stable[slot] = pressed_now;
            g_btn_cnt[slot] = 0;
            if (pressed_now && g_pending_btn == BTN_NONE) {
                g_pending_btn = evt;
            }
        }
    } else {
        g_btn_cnt[slot] = 0;
    }
}

void ScopeInput_Tick1ms(void)
{
    /* 1. 扫描 4 个面板按键 + 旋钮按压键 */
    uint32_t k = GPIOPinRead(KEY_GPIO_BASE, KEY_ALL_PINS);
    uint32_t e = GPIOPinRead(ENC_GPIO_BASE, ENC_ALL_PINS);

    sample_single_button(0, (k & KEY_PIN_MENU) == 0, BTN_MENU);
    sample_single_button(1, (k & KEY_PIN_RUN)  == 0, BTN_RUN);
    sample_single_button(2, (k & KEY_PIN_CH)   == 0, BTN_CH);
    sample_single_button(3, (k & KEY_PIN_AUTO) == 0, BTN_AUTO);
    sample_single_button(4, (e & ENC_PIN_SW)   == 0, BTN_ENC_SW);

    /* 2. EC11 正交旋转解码 (常见 EC11 每卡位 4 个边沿脉冲) */
    uint8_t curr_ab = ((e & ENC_PIN_A) ? 2U : 0U) |
                      ((e & ENC_PIN_B) ? 1U : 0U);
    uint8_t idx = (uint8_t)((g_enc_prev_ab << 2) | curr_ab);
    g_enc_prev_ab = curr_ab;

    int8_t step = g_qem_table[idx];
    if (step != 0) {
        g_enc_accum += step;
        if (g_enc_accum >= 4) {
            g_enc_delta++;
            g_enc_accum = 0;
        } else if (g_enc_accum <= -4) {
            g_enc_delta--;
            g_enc_accum = 0;
        }
    }
}

ScopeButton_t ScopeInput_PopButton(void)
{
    ScopeButton_t btn = g_pending_btn;
    g_pending_btn = BTN_NONE;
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
