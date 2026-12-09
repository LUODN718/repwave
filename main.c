#include <stdint.h>
#include <stdbool.h>

/* =========================================================================
 * STM32F103C8T6 (Blue Pill) 旋钮可调 PWM/SPWM 示波器测试信号源
 *
 * 引脚定义:
 *   PA0 (TIM2_CH1) : 主 PWM 测试输出 (0~3.3V 方波, 旋钮实时调频率/占空比)
 *   PA8 (TIM1_CH1) : 1.000 kHz 正弦调制 SPWM (32kHz 载波, 接 10kΩ+10nF 滤波即得正弦波)
 *   PB12           : 旋钮 A 相 (内部上拉)
 *   PB13           : 旋钮 B 相 (内部上拉)
 *   PB14           : 旋钮 C / SW 按压键 (内部上拉, 短按切换: 调频率 <-> 调占空比)
 *   PC13           : 板载 LED (闪1下=调频率模式, 闪2下=调占空比模式; 每次拧动/按下立即闪灯反馈)
 * ========================================================================= */

#define REG32(addr) (*(volatile uint32_t *)(addr))

/* Flash & RCC */
#define FLASH_ACR       REG32(0x40022000UL)
#define RCC_CR          REG32(0x40021000UL)
#define RCC_CFGR        REG32(0x40021004UL)
#define RCC_APB2ENR     REG32(0x40021018UL)
#define RCC_APB1ENR     REG32(0x4002101CUL)

/* GPIOA / GPIOB / GPIOC */
#define GPIOA_CRL       REG32(0x40010800UL)
#define GPIOA_CRH       REG32(0x40010804UL)
#define GPIOB_CRL       REG32(0x40010C00UL)
#define GPIOB_CRH       REG32(0x40010C04UL)
#define GPIOB_IDR       REG32(0x40010C08UL)
#define GPIOB_ODR       REG32(0x40010C0CUL)
#define GPIOC_CRH       REG32(0x40011004UL)
#define GPIOC_BSRR      REG32(0x40011010UL)

/* TIM1 (APB2) */
#define TIM1_CR1        REG32(0x40012C00UL)
#define TIM1_DIER       REG32(0x40012C0CUL)
#define TIM1_SR         REG32(0x40012C10UL)
#define TIM1_EGR        REG32(0x40012C14UL)
#define TIM1_CCMR1      REG32(0x40012C18UL)
#define TIM1_CCER       REG32(0x40012C20UL)
#define TIM1_PSC        REG32(0x40012C28UL)
#define TIM1_ARR        REG32(0x40012C2CUL)
#define TIM1_CCR1       REG32(0x40012C34UL)
#define TIM1_BDTR       REG32(0x40012C44UL)

/* TIM2 (APB1) */
#define TIM2_CR1        REG32(0x40000000UL)
#define TIM2_EGR        REG32(0x40000014UL)
#define TIM2_CCMR1      REG32(0x40000018UL)
#define TIM2_CCER       REG32(0x40000020UL)
#define TIM2_PSC        REG32(0x40000028UL)
#define TIM2_ARR        REG32(0x4000002CUL)
#define TIM2_CCR1       REG32(0x40000034UL)

/* SysTick & NVIC */
#define SYST_CSR        REG32(0xE000E010UL)
#define SYST_RVR        REG32(0xE000E014UL)
#define SYST_CVR        REG32(0xE000E018UL)
#define NVIC_ISER0      REG32(0xE000E100UL)

#define ENC_STEPS_PER_DETENT    4

static uint32_t g_sysclk_hz = 72000000UL;
static volatile uint32_t g_ms_ticks = 0;

/* 旋钮编码器与按键状态 (在 1ms SysTick 中断里更新) */
static const int8_t g_qem_table[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
};
static uint8_t         g_enc_prev_ab   = 0;
static int8_t          g_enc_accum     = 0;
static volatile int8_t g_enc_delta     = 0;
static uint8_t         g_sw_cnt        = 0;
static bool            g_sw_stable     = false;
static volatile bool   g_sw_pressed_ev = false;

/* 32 点 0~1000 归一化正弦表 (用于 PA8 输出 1.000 kHz SPWM) */
static const uint16_t g_sine32[32] = {
    500, 598, 691, 778, 854, 916, 962, 990,
    1000, 990, 962, 916, 854, 778, 691, 598,
    500, 402, 309, 222, 146,  84,  38,  10,
      0,  10,  38,  84, 146, 222, 309, 402
};
static volatile uint8_t g_spwm_idx = 0;
static uint32_t g_spwm_arr = 2249;

/* 11 档常用测试频率 */
static const uint32_t g_freq_table[] = {
    100UL, 200UL, 500UL, 1000UL, 2000UL, 2500UL,
    5000UL, 10000UL, 20000UL, 25000UL, 50000UL
};
#define FREQ_COUNT  ((uint8_t)(sizeof(g_freq_table) / sizeof(g_freq_table[0])))

/* 兼容 Keil startup_stm32f10x_md.s 启动文件调用 */
void SystemInit(void)
{
}

/* 初始化系统时钟: 优先外部 8MHz 晶振倍频到 72MHz, 失败自动切内部 HSI 64MHz */
static void SystemClock_Init(void)
{
    uint32_t timeout = 100000UL;

    FLASH_ACR = 0x12UL;

    RCC_CR |= (1UL << 16);
    while (!(RCC_CR & (1UL << 17)) && --timeout) {}

    if (timeout > 0) {
        RCC_CFGR = (4UL << 8) | (1UL << 16) | (7UL << 18);
        g_sysclk_hz = 72000000UL;
    } else {
        RCC_CFGR = (4UL << 8) | (14UL << 18);
        g_sysclk_hz = 64000000UL;
    }

    RCC_CR |= (1UL << 24);
    while (!(RCC_CR & (1UL << 25))) {}

    RCC_CFGR = (RCC_CFGR & ~0x3UL) | 0x2UL;
    while ((RCC_CFGR & 0xCUL) != 0x8UL) {}

    SYST_RVR = (g_sysclk_hz / 1000UL) - 1UL;
    SYST_CVR = 0;
    SYST_CSR = 0x7UL;
}

static void GPIO_Init(void)
{
    uint32_t idr;

    /* 使能 GPIOA, GPIOB, GPIOC, TIM1, TIM2 时钟 */
    RCC_APB2ENR |= (1UL << 2) | (1UL << 3) | (1UL << 4) | (1UL << 11);
    RCC_APB1ENR |= (1UL << 0);

    /* PA0: 复用推挽输出 50MHz (TIM2_CH1) */
    GPIOA_CRL = (GPIOA_CRL & ~0x0000000FUL) | 0x0000000BUL;

    /* PA8: 复用推挽输出 50MHz (TIM1_CH1) */
    GPIOA_CRH = (GPIOA_CRH & ~0x0000000FUL) | 0x0000000BUL;

    /* PB12 (A), PB13 (B), PB14 (C/SW): 内部上拉输入 (避开 PB0) */
    GPIOB_CRH = (GPIOB_CRH & ~0x0FFF0000UL) | 0x08880000UL;
    GPIOB_ODR |= (1UL << 12) | (1UL << 13) | (1UL << 14);

    /* 记录初始 A/B 相电平 */
    idr = GPIOB_IDR;
    g_enc_prev_ab = (uint8_t)(((idr & (1UL << 12)) ? 2U : 0U) |
                              ((idr & (1UL << 13)) ? 1U : 0U));

    /* PC13: 推挽输出 2MHz (板载 LED, 默认灭) */
    GPIOC_CRH = (GPIOC_CRH & ~0x00F00000UL) | 0x00200000UL;
    GPIOC_BSRR = (1UL << 13);
}

/* 配置 PA0 (TIM2_CH1) 输出指定频率和占空比 */
static void TIM2_SetPWM(uint32_t freq_hz, uint8_t duty_pct)
{
    uint32_t total_ticks = g_sysclk_hz / freq_hz;
    uint32_t psc = 1UL;
    uint32_t arr;

    if (total_ticks > 65535UL) {
        psc = (total_ticks / 65536UL) + 1UL;
    }
    arr = (total_ticks / psc) - 1UL;
    if (arr < 9UL) arr = 9UL;

    TIM2_CR1   = 0;
    TIM2_PSC   = psc - 1UL;
    TIM2_ARR   = arr;
    TIM2_CCR1  = ((arr + 1UL) * (uint32_t)duty_pct) / 100UL;
    TIM2_CCMR1 = 0x0068UL;
    TIM2_CCER  = 0x0001UL;
    TIM2_EGR   = 0x0001UL;
    TIM2_CR1   = 0x0081UL;
}

/* 配置 PA8 (TIM1_CH1) 为 32kHz SPWM 载波，每周期更新中断换正弦表值 */
static void TIM1_InitSPWM(void)
{
    g_spwm_arr = (g_sysclk_hz / 32000UL) - 1UL;

    TIM1_CR1   = 0;
    TIM1_PSC   = 0;
    TIM1_ARR   = g_spwm_arr;
    TIM1_CCR1  = g_spwm_arr / 2UL;
    TIM1_CCMR1 = 0x0068UL;
    TIM1_CCER  = 0x0001UL;
    TIM1_BDTR  = 0x8000UL;
    TIM1_DIER  = 0x0001UL;
    TIM1_EGR   = 0x0001UL;
    TIM1_CR1   = 0x0081UL;

    NVIC_ISER0 = (1UL << 25);
}

void TIM1_UP_IRQHandler(void)
{
    if (TIM1_SR & 0x01UL) {
        TIM1_SR = ~0x01UL;
        g_spwm_idx = (uint8_t)((g_spwm_idx + 1U) & 31U);
        TIM1_CCR1 = ((g_spwm_arr + 1UL) * (uint32_t)g_sine32[g_spwm_idx]) / 1000UL;
    }
}

void SysTick_Handler(void)
{
    uint32_t idr = GPIOB_IDR;
    uint8_t curr_ab = (uint8_t)(((idr & (1UL << 12)) ? 2U : 0U) |
                                ((idr & (1UL << 13)) ? 1U : 0U));
    uint8_t idx = (uint8_t)((g_enc_prev_ab << 2) | curr_ab);
    int8_t step = g_qem_table[idx];
    bool sw_now = ((idr & (1UL << 14)) == 0);

    g_ms_ticks++;
    g_enc_prev_ab = curr_ab;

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

    if (sw_now != g_sw_stable) {
        if (++g_sw_cnt >= 20U) {
            g_sw_stable = sw_now;
            g_sw_cnt = 0;
            if (sw_now) {
                g_sw_pressed_ev = true;
            }
        }
    } else {
        g_sw_cnt = 0;
    }
}

static void led_set(bool on)
{
    GPIOC_BSRR = on ? (1UL << (13 + 16)) : (1UL << 13);
}

int main(void)
{
    uint8_t  freq_idx = 3;      /* 默认 1000 Hz */
    uint8_t  duty_pct = 50;     /* 默认 50% 占空比 */
    bool     duty_mode = false; /* false=旋钮调频率, true=旋钮调占空比 */
    uint32_t last_blink_ms = 0;
    uint32_t flash_until_ms = 0;
    uint8_t  blink_step = 0;

    GPIO_Init();
    SystemClock_Init();
    TIM2_SetPWM(g_freq_table[freq_idx], duty_pct);
    TIM1_InitSPWM();

    while (1) {
        uint32_t now = g_ms_ticks;
        int8_t delta;
        bool sw_pressed;

        __disable_irq();
        delta = g_enc_delta;
        g_enc_delta = 0;
        sw_pressed = g_sw_pressed_ev;
        g_sw_pressed_ev = false;
        __enable_irq();

        /* 1. 短按 C (PB14): 切换 [调频率模式] <-> [调占空比模式] */
        if (sw_pressed) {
            duty_mode = !duty_mode;
            blink_step = 0;
            flash_until_ms = now + 120UL;
        }

        /* 2. 拧动旋钮 A/B (PB12/PB13): 实时调节 PWM 频率或占空比 */
        if (delta != 0) {
            if (!duty_mode) {
                int16_t next = (int16_t)freq_idx + delta;
                if (next < 0) next = 0;
                if (next >= (int16_t)FREQ_COUNT) next = (int16_t)FREQ_COUNT - 1;
                freq_idx = (uint8_t)next;
            } else {
                int16_t next = (int16_t)duty_pct + (int16_t)delta * 5;
                if (next < 5)  next = 5;
                if (next > 95) next = 95;
                duty_pct = (uint8_t)next;
            }
            TIM2_SetPWM(g_freq_table[freq_idx], duty_pct);
            flash_until_ms = now + 80UL; /* 每次有效拧动立即亮灯 80ms 反馈 */
        }

        /* 3. PC13 LED 指示: 有效操作时立即闪亮；平时闪1下=调频率, 闪2下=调占空比 */
        if ((int32_t)(flash_until_ms - now) > 0) {
            led_set(true);
        } else if ((now - last_blink_ms) >= 160UL) {
            uint8_t blinks = duty_mode ? 2U : 1U;
            uint8_t total_steps = (uint8_t)(blinks * 2U + 5U);
            last_blink_ms = now;
            if (blink_step < (uint8_t)(blinks * 2U)) {
                led_set((blink_step & 1U) == 0U);
            } else {
                led_set(false);
            }
            if (++blink_step >= total_steps) {
                blink_step = 0;
            }
        }
    }
}
