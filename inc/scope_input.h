#ifndef SCOPE_INPUT_H
#define SCOPE_INPUT_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    BTN_NONE = 0,
    BTN_SW1_SHORT,      /* SW1(PF4) 短按: SCOPE=RUN/HOLD, PWM=切 Freq/Duty */
    BTN_SW1_LONG,       /* SW1(PF4) 长按(0.7s): SCOPE=切旋钮项(Tm/Vd/Tg) */
    BTN_SW2_SHORT,      /* SW2(PF0) 短按: 全局切换 SCOPE <-> PWM 模式 */
    BTN_SW2_LONG        /* SW2(PF0) 长按(0.7s): SCOPE=AUTO, PWM=复位 1kHz/50% */
} ScopeButton_t;

/* 初始化板载按键 SW1/SW2 (自动解锁 PF0)、旋钮 (PB0/PB1 硬件中断) 与 RGB LED */
void ScopeInput_Init(void);

/* 1ms SysTick 中断中调用，完成按键消抖与长短按识别 */
void ScopeInput_Tick1ms(void);

/* 从环形事件队列中取出一次按键事件 (无事件返回 BTN_NONE) */
ScopeButton_t ScopeInput_PopButton(void);

/* 取出自上次调用以来旋钮转动的格数 (+顺时针, -逆时针) */
int8_t ScopeInput_PopEncoderDelta(void);

/* 读取旋钮 A/B 实时电平与累计边沿数 (诊断用) */
void ScopeInput_GetRaw(uint8_t *a, uint8_t *b, uint32_t *edges);

/* 更新板载 RGB 状态灯 (绿灯=RUN, 红灯=HOLD, 蓝灯=触发/PWM 指示) */
void ScopeInput_SetStatusLED(bool is_running, bool triggered);

#endif /* SCOPE_INPUT_H */
