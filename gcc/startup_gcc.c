#include <stdint.h>

/* 链接脚本提供的段边界符号 */
extern uint32_t _etext;
extern uint32_t _data;
extern uint32_t _edata;
extern uint32_t _bss;
extern uint32_t _ebss;
extern uint32_t _estack;

/* 外部入口与中断服务函数 */
extern int  main(void);
extern void SysTick_Handler(void);
extern void ADC0Seq3_Handler(void);

void Reset_Handler(void);
static void NMI_Handler(void);
static void HardFault_Handler(void);
static void Default_Handler(void);

/* 中断向量表 (TM4C123GH6PM: 16 个内核异常 + 139 个外部中断) */
__attribute__((section(".isr_vector")))
void (*const g_pfnVectors[])(void) = {
    (void (*)(void))(&_estack), /* 0:  主栈顶地址 (MSP) */
    Reset_Handler,              /* 1:  复位向量 */
    NMI_Handler,                /* 2:  NMI */
    HardFault_Handler,          /* 3:  HardFault */
    Default_Handler,            /* 4:  MPU Fault */
    Default_Handler,            /* 5:  Bus Fault */
    Default_Handler,            /* 6:  Usage Fault */
    0, 0, 0, 0,                 /* 7-10: Reserved */
    Default_Handler,            /* 11: SVCall */
    Default_Handler,            /* 12: Debug Monitor */
    0,                          /* 13: Reserved */
    Default_Handler,            /* 14: PendSV */
    SysTick_Handler,            /* 15: SysTick (1ms 节拍) */

    /* 外部中断 IRQ 0 ~ 17 */
    Default_Handler,            /* IRQ 0:  GPIO Port A */
    Default_Handler,            /* IRQ 1:  GPIO Port B */
    Default_Handler,            /* IRQ 2:  GPIO Port C */
    Default_Handler,            /* IRQ 3:  GPIO Port D */
    Default_Handler,            /* IRQ 4:  GPIO Port E */
    Default_Handler,            /* IRQ 5:  UART0 */
    Default_Handler,            /* IRQ 6:  UART1 */
    Default_Handler,            /* IRQ 7:  SSI0 */
    Default_Handler,            /* IRQ 8:  I2C0 */
    Default_Handler,            /* IRQ 9:  PWM Fault */
    Default_Handler,            /* IRQ 10: PWM Generator 0 */
    Default_Handler,            /* IRQ 11: PWM Generator 1 */
    Default_Handler,            /* IRQ 12: PWM Generator 2 */
    Default_Handler,            /* IRQ 13: Quadrature Encoder 0 */
    Default_Handler,            /* IRQ 14: ADC0 Sequence 0 */
    Default_Handler,            /* IRQ 15: ADC0 Sequence 1 */
    Default_Handler,            /* IRQ 16: ADC0 Sequence 2 */
    ADC0Seq3_Handler,           /* IRQ 17: ADC0 Sequence 3 */

    /* 其余外部中断默认指向 Default_Handler (填充至常用外设覆盖范围) */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler
};

void Reset_Handler(void)
{
    uint32_t *src = &_etext;
    uint32_t *dst = &_data;

    /* 拷贝 .data 初始值从 Flash 到 SRAM */
    while (dst < &_edata) {
        *dst++ = *src++;
    }

    /* 清零 .bss 段 */
    dst = &_bss;
    while (dst < &_ebss) {
        *dst++ = 0;
    }

    /* 开启 Cortex-M4F FPU (CP10/CP11 Full Access)，防止进入 main 前浮点指令触发 Fault */
    (*(volatile uint32_t *)0xE000ED88UL) |= (0xFUL << 20);

    main();

    while (1) {}
}

static void NMI_Handler(void)       { while (1) {} }
static void HardFault_Handler(void) { while (1) {} }
static void Default_Handler(void)   { while (1) {} }
