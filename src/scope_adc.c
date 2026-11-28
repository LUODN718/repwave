#include "scope_adc.h"

#include "inc/hw_memmap.h"
#include "inc/hw_types.h"
#include "inc/hw_ints.h"
#include "inc/hw_adc.h"
#include "driverlib/sysctl.h"
#include "driverlib/gpio.h"
#include "driverlib/adc.h"
#include "driverlib/timer.h"
#include "driverlib/udma.h"
#include "driverlib/interrupt.h"

/* uDMA 控制表必须 1024 字节对齐 (Keil ARMCC / ARMCLANG 均支持) */
#if defined(__CC_ARM)
__align(1024) static uint8_t g_udma_ctrl_table[1024];
#else
static uint8_t g_udma_ctrl_table[1024] __attribute__((aligned(1024)));
#endif

/* 采样数据缓冲 */
static uint16_t g_adc_buf[SCOPE_BUF_LEN];
static volatile bool g_capture_done = false;
static uint8_t g_timebase_idx = 2;  /* 默认索引 2: 200 us/div (100 kHz) */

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

    /* 配置 ADC0 SS3 对应的 uDMA 通道 (UDMA_CHANNEL_ADC3) */
    uDMAChannelAttributeDisable(UDMA_CHANNEL_ADC3,
                                UDMA_ATTR_ALTSELECT |
                                UDMA_ATTR_HIGH_PRIORITY |
                                UDMA_ATTR_REQMASK);
    uDMAChannelAttributeEnable(UDMA_CHANNEL_ADC3, UDMA_ATTR_USEBURST);

    uDMAChannelControlSet(UDMA_CHANNEL_ADC3 | UDMA_PRI_SELECT,
                          UDMA_SIZE_16 |
                          UDMA_SRC_INC_NONE |
                          UDMA_DST_INC_16 |
                          UDMA_ARB_1);

    /* 4. 配置 ADC0 Sample Sequencer 3: 定时器触发, 单通道 AIN0 */
    ADCSequenceDisable(SCOPE_ADC_BASE, 3);
    ADCHardwareOversampleConfigure(SCOPE_ADC_BASE, 0);  /* 关闭硬件平均以保留高频细节 */
    ADCSequenceConfigure(SCOPE_ADC_BASE, 3, ADC_TRIGGER_TIMER, 0);
    ADCSequenceStepConfigure(SCOPE_ADC_BASE, 3, 0,
                             SCOPE_ADC_CHANNEL | ADC_CTL_IE | ADC_CTL_END);
    ADCSequenceDMAEnable(SCOPE_ADC_BASE, 3);
    ADCSequenceEnable(SCOPE_ADC_BASE, 3);

    /* 仅开启 DMA 搬运完成中断 (避免每采样 1 个点进一次中断) */
    ADCIntClearEx(SCOPE_ADC_BASE, ADC_INT_DMA_SS3);
    ADCIntEnableEx(SCOPE_ADC_BASE, ADC_INT_DMA_SS3);
    IntEnable(INT_ADC0SS3);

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
    g_capture_done = false;

    /* 停止定时器并清空残留 FIFO，确保本帧数据连续干净 */
    TimerDisable(TIMER0_BASE, TIMER_A);
    ADCIntClearEx(SCOPE_ADC_BASE, ADC_INT_DMA_SS3);

    /* 重新装载 uDMA 传输任务: 从 ADC0 SSFIFO3 搬运 SCOPE_BUF_LEN 个 16-bit 数据 */
    uDMAChannelTransferSet(UDMA_CHANNEL_ADC3 | UDMA_PRI_SELECT,
                           UDMA_MODE_BASIC,
                           (void *)(SCOPE_ADC_BASE + ADC_O_SSFIFO3),
                           (void *)g_adc_buf,
                           SCOPE_BUF_LEN);
    uDMAChannelEnable(UDMA_CHANNEL_ADC3);

    /* 启动 Timer0A，开始硬件等间隔采样 */
    TimerEnable(TIMER0_BASE, TIMER_A);
}

bool ScopeADC_IsCaptureDone(void)
{
    return g_capture_done;
}

const uint16_t *ScopeADC_GetBuffer(void)
{
    return g_adc_buf;
}

/*
 * ADC0 SS3 中断服务函数
 * 请在 Keil 工程的 startup_rvmdk.S 中将 ADC Sequence 3 向量指向 ADC0Seq3_Handler
 */
void ADC0Seq3_Handler(void)
{
    uint32_t status = ADCIntStatusEx(SCOPE_ADC_BASE, true);
    if (status & ADC_INT_DMA_SS3) {
        ADCIntClearEx(SCOPE_ADC_BASE, ADC_INT_DMA_SS3);
        TimerDisable(TIMER0_BASE, TIMER_A);
        g_capture_done = true;
    }
}
