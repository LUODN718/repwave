#ifndef SCOPE_INPUT_H
#define SCOPE_INPUT_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    BTN_NONE = 0,
    BTN_SW1_PRESS,      /* 板载 SW1 (PF4) 按下即触发: RUN / HOLD 运行暂停切换 */
    BTN_SW2_SHORT,      /* 板载 SW2 (PF0) 短按: 一键 AUTO 自动匹配 */
    BTN_SW2_LONG,       /* 板载 SW2 (PF0) 长按(0.7s): 切换触发沿(示波器) / 刻度(FFT) */
    BTN_ENC_SHORT,      /* 旋钮 C 脚 (PC6) 短按: 切换旋钮当前调节项 (Time/Vdiv/Trig) */
    BTN_ENC_LONG        /* 旋钮 C 脚 (PC6) 长按(0.7s): 切换 SCOPE <-> FFT 主模式 */
} ScopeButton_t;

/* 初始化板载按键 SW1/SW2 (自动解锁 PF0)、旋钮 (PC4/PC5/PC6) 与 RGB LED */
void ScopeInput_Init(void);

/* 1ms SysTick 中断中调用，完成消抖、长短按识别与编码器解码 */
void ScopeInput_Tick1ms(void);

/* 从环形事件队列中取出一次按键事件 (无事件返回 BTN_NONE) */
ScopeButton_t ScopeInput_PopButton(void);

/* 取出自上次调用以来旋钮转动的格数 (+顺时针, -逆时针) */
int8_t ScopeInput_PopEncoderDelta(void);

/* 更新板载 RGB 状态灯 (绿灯=RUN, 红灯=HOLD, 蓝灯=触发指示) */
void ScopeInput_SetStatusLED(bool is_running, bool triggered);

#endif /* SCOPE_INPUT_H */
