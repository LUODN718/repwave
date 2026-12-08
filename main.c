#include <stdint.h>
#include <stdbool.h>

/* =========================================================================
 * STM32F103C8T6 (Blue Pill) 多功能示波器测试信号源 (零库依赖纯寄存器版)
 *
 * 引脚定义:
 *   PA0 (TIM2_CH1) : 主 PWM 测试输出 (0~3.3V 方波, 支持 6 档频率/占空比)
 *   PA8 (TIM1_CH1) : 1.000 kHz 正弦调制 SPWM (32kHz 载波, 接 10kΩ+10nF 滤波即得标准正弦波)
 *   PB0            : 档位切换脚 (内部上拉, 用杜邦线或按键碰一下 GND 切换下一档)
 *   PC13           : 板载 LED 指示灯 (闪烁次数 = 当前档位号 1~6)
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

static uint32_t g_sysclk_hz = 72000000UL;
static volatile uint32_t g_ms_ticks = 0;

/* 32 点 0~1000 归一化正弦表 (用于 PA8 输出 1.000 kHz SPWM) */
static const uint16_t g_sine32[32] = {
    500, 598, 691, 778, 854, 916, 962, 990,
    1000, 990, 962, 916, 854, 778, 691, 598,
    500, 402, 309, 222, 146,  84,  38,  10,
      0,  10,  38,  84, 146, 222, 309, 402
};
static volatile uint8_t g_spwm_idx = 0;
static uint32_t g_spwm_arr = 2249;

typedef struct {
    uint32_t freq_hz;
    uint8_t  duty_pct;
    bool     sweep_duty;    /* true: 占空比 10%~90% 自动呼吸变化 */
} PwmPreset_t;

static const PwmPreset_t g_presets[6] = {
    {  1000UL, 50, false }, /* 档位 0 (默认): 1.00 kHz, 50% 方波 (测试标准奇次谐波) */
    {  2500UL, 25, false }, /* 档位 1: 2.50 kHz, 25% 窄脉冲 (测试占空比与偶次谐波) */
    { 10000UL, 50, false }, /* 档位 2: 10.0 kHz, 50% 高频方波 (测试 50us/div 与 AUTO) */
    { 25000UL, 50, false }, /* 档位 3: 25.0 kHz, 50% 极限高频测试 */
    {   200UL, 50, false }, /* 档位 4: 200  Hz, 50% 低频方波 (测试 2ms/div 慢时基) */
    {  1000UL, 50, true  }  /* 档位 5: 1.00 kHz 动态呼吸占空比 (10% <-> 90%) */
};

/* 初始化系统时钟: 优先外部 8MHz 晶振倍频到 72MHz, 失败自动切内部 HSI 64MHz */
static void SystemClock_Init(void)
{
    uint32_t timeout = 100000UL;

    /* 2 个 Flash 等待周期 + 预取缓冲 */
    FLASH_ACR = 0x12UL;

    /* 尝试启动外部 HSE 晶振 */
    RCC_CR |= (1UL << 16);
    while (!(RCC_CR & (1UL << 17)) && --timeout) {}

    if (timeout > 0) {
        /* APB1 = HCLK/2 (36MHz), PLLSRC = HSE, PLLMUL = x9 (8 * 9 = 72MHz) */
        RCC_CFGR = (4UL << 8) | (1UL << 16) | (7UL << 18);
        g_sysclk_hz = 72000000UL;
    } else {
        /* 无外部晶振时: HSI/2 (4MHz) * 16 = 64MHz, APB1 = /2 */
        RCC_CFGR = (4UL << 8) | (14UL << 18);
        g_sysclk_hz = 64000000UL;
    }

    RCC_CR |= (1UL << 24);              /* PLLON */
    while (!(RCC_CR & (1UL << 25))) {}  /* 等待 PLLRDY */

    RCC_CFGR = (RCC_CFGR & ~0x3UL) | 0x2UL; /* 切换系统时钟到 PLL */
    while ((RCC_CFGR & 0xCUL) != 0x8UL) {}

    /* SysTick 1ms 节拍 */
    SYST_RVR = (g_sysclk_hz / 1000UL) - 1UL;
    SYST_CVR = 0;
    SYST_CSR = 0x7UL; /* CLKSOURCE=HCLK, TICKINT=1, ENABLE=1 */
}

static void GPIO_Init(void)
{
    /* 使能 GPIOA, GPIOB, GPIOC, TIM1, TIM2 时钟 */
    RCC_APB2ENR |= (1UL << 2) | (1UL << 3) | (1UL << 4) | (1UL << 11);
    RCC_APB1ENR |= (1UL << 0);

    /* PA0: 复用推挽输出 50MHz (TIM2_CH1) */
    GPIOA_CRL = (GPIOA_CRL & ~0x0000000FUL) | 0x0000000BUL;

    /* PA8: 复用推挽输出 50MHz (TIM1_CH1) */
    GPIOA_CRH = (GPIOA_CRH & ~0x0000000FUL) | 0x0000000BUL;

    /* PB0: 上拉输入 (接 GND 切换档位) */
    GPIOB_CRL = (GPIOB_CRL & ~0x0000000FUL) | 0x00000008UL;
    GPIOB_ODR |= (1UL << 0);

    /* PC13: 推挽输出 2MHz (板载 LED, 灭) */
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
    TIM2_CCMR1 = 0x0068UL;  /* PWM Mode 1 + Preload Enable */
    TIM2_CCER  = 0x0001UL;  /* CC1E Enable */
    TIM2_EGR   = 0x0001UL;  /* 立即更新寄存器 */
    TIM2_CR1   = 0x0081UL;  /* ARPE + CEN */
}

/* 配置 PA8 (TIM1_CH1) 为 32kHz SPWM 载波，每周期更新中断换正弦表值 */
static void TIM1_InitSPWM(void)
{
    g_spwm_arr = (g_sysclk_hz / 32000UL) - 1UL;

    TIM1_CR1   = 0;
    TIM1_PSC   = 0;
    TIM1_ARR   = g_spwm_arr;
    TIM1_CCR1  = g_spwm_arr / 2UL;
    TIM1_CCMR1 = 0x0068UL;  /* PWM Mode 1 + Preload Enable */
    TIM1_CCER  = 0x0001UL;  /* CC1E Enable */
    TIM1_BDTR  = 0x8000UL;  /* MOE=1: 高级定时器必须开启主输出! */
    TIM1_DIER  = 0x0001UL;  /* UIE: 更新中断 */
    TIM1_EGR   = 0x0001UL;
    TIM1_CR1   = 0x0081UL;  /* ARPE + CEN */

    NVIC_ISER0 = (1UL << 25); /* 使能 TIM1_UP (IRQ 25) */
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
    g_ms_ticks++;
}

static void led_set(bool on)
{
    /* Blue Pill 板载 PC13 为低电平点亮 */
    GPIOC_BSRR = on ? (1UL << (13 + 16)) : (1UL << 13);
}

int main(void)
{
    uint8_t  preset_idx = 0;
    bool     pb0_prev_low = false;
    uint32_t pb0_debounce_ms = 0;
    uint32_t last_sweep_ms = 0;
    uint32_t last_blink_ms = 0;
    uint8_t  blink_step = 0;
    uint8_t  sweep_duty = 10;
    int8_t   sweep_dir  = 2;

    SystemClock_Init();
    GPIO_Init();
    TIM2_SetPWM(g_presets[preset_idx].freq_hz, g_presets[preset_idx].duty_pct);
    TIM1_InitSPWM();

    while (1) {
        uint32_t now = g_ms_ticks;

        /* 1. 检测 PB0 按键/杜邦线碰地 (20ms 消抖) 切换测试档位 */
        bool pb0_low = ((GPIOB_IDR & 0x01UL) == 0);
        if (pb0_low != pb0_prev_low && (now - pb0_debounce_ms) >= 30UL) {
            pb0_debounce_ms = now;
            pb0_prev_low = pb0_low;
            if (pb0_low) {
                preset_idx = (uint8_t)((preset_idx + 1U) % 6U);
                TIM2_SetPWM(g_presets[preset_idx].freq_hz, g_presets[preset_idx].duty_pct);
                blink_step = 0;
            }
        }

        /* 2. 档位 5: 每 25ms 动态改变占空比 (10% <-> 90% 呼吸伸缩) */
        if (g_presets[preset_idx].sweep_duty && (now - last_sweep_ms) >= 25UL) {
            last_sweep_ms = now;
            sweep_duty = (uint8_t)((int8_t)sweep_duty + sweep_dir);
            if (sweep_duty >= 90) { sweep_duty = 90; sweep_dir = -2; }
            if (sweep_duty <= 10) { sweep_duty = 10; sweep_dir =  2; }
            TIM2_CCR1 = ((TIM2_ARR + 1UL) * (uint32_t)sweep_duty) / 100UL;
        }

        /* 3. PC13 LED 闪烁报数: 闪 N 下停顿 = 当前处于第 N 档 (1~6) */
        if ((now - last_blink_ms) >= 160UL) {
            uint8_t total_steps = (uint8_t)((preset_idx + 1U) * 2U + 5U);
            last_blink_ms = now;
            if (blink_step < (uint8_t)((preset_idx + 1U) * 2U)) {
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
