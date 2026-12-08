#include <stdint.h>

extern uint32_t _etext;
extern uint32_t _data;
extern uint32_t _edata;
extern uint32_t _bss;
extern uint32_t _ebss;
extern uint32_t _estack;

extern int main(void);
extern void SysTick_Handler(void);
extern void TIM1_UP_IRQHandler(void);

void Reset_Handler(void);
static void Default_Handler(void);

/* Cortex-M3 向量表 (覆盖到 IRQ 25 TIM1_UP) */
__attribute__((section(".isr_vector")))
void (*const g_pfnVectors[])(void) = {
    (void (*)(void))(&_estack), /* 0: MSP */
    Reset_Handler,              /* 1: Reset */
    Default_Handler,            /* 2: NMI */
    Default_Handler,            /* 3: HardFault */
    Default_Handler,            /* 4: MemManage */
    Default_Handler,            /* 5: BusFault */
    Default_Handler,            /* 6: UsageFault */
    0, 0, 0, 0,                 /* 7-10: Reserved */
    Default_Handler,            /* 11: SVCall */
    Default_Handler,            /* 12: DebugMon */
    0,                          /* 13: Reserved */
    Default_Handler,            /* 14: PendSV */
    SysTick_Handler,            /* 15: SysTick */

    /* External Interrupts IRQ 0 ~ 25 */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, /* 0..3 */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, /* 4..7 */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, /* 8..11 */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, /* 12..15 */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, /* 16..19 */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, /* 20..23 */
    Default_Handler,                                                    /* 24: TIM1_BRK */
    TIM1_UP_IRQHandler                                                  /* 25: TIM1_UP */
};

void Reset_Handler(void)
{
    uint32_t *src = &_etext;
    uint32_t *dst = &_data;
    while (dst < &_edata) {
        *dst++ = *src++;
    }
    dst = &_bss;
    while (dst < &_ebss) {
        *dst++ = 0;
    }
    main();
    while (1) {}
}

static void Default_Handler(void)
{
    while (1) {}
}
