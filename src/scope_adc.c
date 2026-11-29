#include "scope_adc.h"

#include "inc/hw_memmap.h"
#include "inc/hw_types.h"
#include "inc/hw_adc.h"
#include "driverlib/sysctl.h"
#include "driverlib/gpio.h"
#include "driverlib/adc.h"
#include "driverlib/timer.h"
#include "driverlib/udma.h"

/* uDMA 控制表必须 1024 字节对齐 (Keil ARMCC / ARMCLANG / GCC 均支持) */
#if defined(__CC_ARM)
__align(1024) static uint8_t g_udma_ctrl_table[1024];
#else
static uint8_t g_udma_ctrl_table[1024] __attribute__((aligned(1024)));
#endif

/*
 * TM4C123G 的 ADC_O_SSFIFO3 是 32-bit 寄存器，uDMA 必须使用 UDMA_SIZE_32
 * 搬运完成后再复制到 16-bit 供 DSP/UI 使用，避免总线错位
 */
static uint32_t g_adc_dma_buf[SCOPE_BUF_LEN];
static uint16_t g_adc_buf[SCOPE_BUF_LEN];
static bool     g_capturing    = false;
static bool     g_capture_done = false;
static uint8_t  g_timebase_idx = 2; /* 默认索引 2: 200 us/div (100 kHz) */

/*
 * 横屏宽度 160 px = 8 格, 每格 20 像素点
 * Fs = 20 / T_div  (全部在 TM4C123G 1 MSPS 能力范围内)
 */
static const ScopeTimebase_t g_timebase_table[] = {
    { " 50us", 400000UL },  /* 0: 50 us/div  -> 400 kSPS */
    { "100us", 200000UL },  /* 1: 100 us/div -> 200 kSPS */
    { "200us", 100000UL },  /* 2: 200 us/div -> 100 kSPS (默认) */
    { "500us",  40000UL },  /* 3: 500 us/div ->  40 kSPS */
    { "  1ms",  20000UL },  /* 4: 1 ms/div   ->  20 kSPS */
    { "  2ms",  10000UL },  /* 5: 2 ms/div   ->  10 kSPS */
    { "  5ms",   4000UL },  /* 6: 5 ms/div   ->   4 kSPS */
    { " 10ms",   2000UL },  /* 7: 10 ms/div  ->   2 kSPS */
    { " 20ms",   1000UL },  /* 8: 20 ms/div  ->   1 kSPS */
};

#define TIMEBASE_COUNT  (sizeof(g_timebase_table) / sizeof(g_timebase_table[0]))

static void config_timer0_rate(uint32_t sample_hz)
{
    uint32_t period;
    if (sample_hz < 100UL) {
        sample_hz = 100UL;
    }
    period = (SYS_CLK_HZ / sample_hz) - 1UL;
    TimerDisable(TIMER0_BASE, TIMER_A);
    TimerLoadSet(TIMER0_BASE, TIMER_A, period);
}

void ScopeADC_Init(void)
{
    /* 1. 使能外设时钟: GPIOE, ADC0, TIMER0, uDMA */
    SysCtlPeripheralEnable(SCOPE_ADC_GPIO_PERIPH);
    SysCtlPeripheralEnable(SCOPE_ADC_PERIPH);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_TIMER0);
    SysCtlPeripheralEnable(SYSCTL_PERIPH_UDMA);

    while (!SysCtlPeripheralReady(SCOPE_ADC_GPIO_PERIPH)) {}
    while (!SysCtlPeripheralReady(SCOPE_ADC_PERIPH)) {}
    while (!SysCtlPeripheralReady(SYSCTL_PERIPH_TIMER0)) {}
    while (!SysCtlPeripheralReady(SYSCTL_PERIPH_UDMA)) {}

    /* 2. 配置 PE3 为模拟输入 (AIN0) */
    GPIOPinTypeADC(SCOPE_ADC_GPIO_BASE, SCOPE_ADC_GPIO_PIN);

    /* 3. 初始化 uDMA 控制器 */
    uDMAEnable();
    uDMAControlBaseSet(g_udma_ctrl_table);

    /*
     * 显式绑定通道 17 到 ADC0 SS3，并清除全部属性(禁用 USEBURST!)
     * ADC0 SS3 FIFO 深度仅 1，必须响应单次请求且按 32-bit 读取 SSFIFO3
     */
    uDMAChannelAssign(UDMA_CH17_ADC0_3);
    uDMAChannelAttributeDisable(UDMA_CHANNEL_ADC3, UDMA_ATTR_ALL);
    uDMAChannelControlSet(UDMA_CHANNEL_ADC3 | UDMA_PRI_SELECT,
                          UDMA_SIZE_32 |
                          UDMA_SRC_INC_NONE |
                          UDMA_DST_INC_32 |
                          UDMA_ARB_1);

    /* 4. 配置 ADC0 Sample Sequencer 3: Timer 定时触发, 单通道 AIN0 */
    ADCSequenceDisable(SCOPE_ADC_BASE, 3);
    ADCHardwareOversampleConfigure(SCOPE_ADC_BASE, 0);
    ADCSequenceConfigure(SCOPE_ADC_BASE, 3, ADC_TRIGGER_TIMER, 0);
    ADCSequenceStepConfigure(SCOPE_ADC_BASE, 3, 0,
                             SCOPE_ADC_CHANNEL | ADC_CTL_IE | ADC_CTL_END);
    ADCSequenceDMAEnable(SCOPE_ADC_BASE, 3);
    ADCSequenceEnable(SCOPE_ADC_BASE, 3);
    ADCIntClear(SCOPE_ADC_BASE, 3);

    /*
     * 不开启 NVIC INT_ADC0SS3 中断，避免 Keil 不同启动文件中断名不一致导致死机；
     * 直接通过 uDMAChannelModeGet() 轮询 Basic 传输结束标志 (UDMA_MODE_STOP)
     */

    /* 5. 配置 Timer0A 为周期定时器并输出 ADC 硬件触发信号 */
    TimerConfigure(TIMER0_BASE, TIMER_CFG_PERIODIC);
    TimerControlTrigger(TIMER0_BASE, TIMER_A, true);
    ScopeADC_SetTimebase(g_timebase_idx);
}

void ScopeADC_SetTimebase(uint8_t idx)
{
    if (idx >= TIMEBASE_COUNT) {
        idx = TIMEBASE_COUNT - 1;
    }
    g_timebase_idx = idx;
    config_timer0_rate(g_timebase_table[g_timebase_idx].sample_hz);
}

uint8_t ScopeADC_GetTimebaseIndex(void)
{
    return g_timebase_idx;
}

uint8_t ScopeADC_GetTimebaseCount(void)
{
    return (uint8_t)TIMEBASE_COUNT;
}

const ScopeTimebase_t *ScopeADC_GetTimebaseInfo(uint8_t idx)
{
    if (idx >= TIMEBASE_COUNT) {
        idx = TIMEBASE_COUNT - 1;
    }
    return &g_timebase_table[idx];
}

void ScopeADC_StartCapture(void)
{
    uint32_t dummy;
    g_capture_done = false;
    g_capturing    = true;

    /* 停止定时器并清空残留 FIFO 与溢出标志 */
    TimerDisable(TIMER0_BASE, TIMER_A);
    uDMAChannelDisable(UDMA_CHANNEL_ADC3);
    while (ADCSequenceDataGet(SCOPE_ADC_BASE, 3, &dummy) > 0) {}
    ADCIntClear(SCOPE_ADC_BASE, 3);

    /* 重新装载 uDMA Basic 传输: 32-bit 搬运 SCOPE_BUF_LEN 个采样点 */
    uDMAChannelTransferSet(UDMA_CHANNEL_ADC3 | UDMA_PRI_SELECT,
                           UDMA_MODE_BASIC,
                           (void *)(SCOPE_ADC_BASE + ADC_O_SSFIFO3),
                           (void *)g_adc_dma_buf,
                           SCOPE_BUF_LEN);
    uDMAChannelEnable(UDMA_CHANNEL_ADC3);

    /* 启动 Timer0A，开始硬件等间隔采样 */
    TimerEnable(TIMER0_BASE, TIMER_A);
}

bool ScopeADC_IsCaptureDone(void)
{
    uint16_t i;

    if (g_capture_done) {
        return true;
    }

    if (g_capturing) {
        uint32_t mode = uDMAChannelModeGet(UDMA_CHANNEL_ADC3 | UDMA_PRI_SELECT);
        if (mode == UDMA_MODE_STOP) {
            TimerDisable(TIMER0_BASE, TIMER_A);
            ADCIntClear(SCOPE_ADC_BASE, 3);

            for (i = 0; i < SCOPE_BUF_LEN; i++) {
                g_adc_buf[i] = (uint16_t)(g_adc_dma_buf[i] & 0x0FFFU);
            }
            g_capturing    = false;
            g_capture_done = true;
            return true;
        }
    }

    return false;
}

const uint16_t *ScopeADC_GetBuffer(void)
{
    return g_adc_buf;
}

/* 保留空中断入口兼容已有 startup_rvmdk.S 配置 */
void ADC0Seq3_Handler(void)
{
    ADCIntClear(SCOPE_ADC_BASE, 3);
}
