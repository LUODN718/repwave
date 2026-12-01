#ifndef SCOPE_INPUT_H
#define SCOPE_INPUT_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    BTN_NONE = 0,
    BTN_SW1_SHORT,      /* 板载 SW1 (PF4) 短按: RUN / HOLD */
    BTN_SW1_LONG,       /* 板载 SW1 (PF4) 长按: 一键 AUTO */
    BTN_SW2_SHORT,      /* 板载 SW2 (PF0) 短按: MENU 切换旋钮调节项 */
    BTN_SW2_LONG,       /* 板载 SW2 (PF0) 长按: 切换触发沿 (^/v) */
    BTN_ENC_SW          /* 旋钮 C 脚 (PC6) 短按: 同 MENU 切换调节项 */
} ScopeButton_t;

/* 初始化板载按键 SW1/SW2 (自动解锁 PF0)、旋钮 (PC4/PC5/PC6) 与 RGB LED */
void ScopeInput_Init(void);

/* 1ms SysTick 中断中调用，完成消抖、长短按识别与编码器解码 */
void ScopeInput_Tick1ms(void);

/* 取出一次按键事件 (无事件返回 BTN_NONE) */
ScopeButton_t ScopeInput_PopButton(void);

/* 取出自上次调用以来旋钮转动的格数 (+顺时针, -逆时针) */
int8_t ScopeInput_PopEncoderDelta(void);

/* 更新板载 RGB 状态灯 (绿灯=RUN, 红灯=HOLD, 蓝灯=触发指示) */
void ScopeInput_SetStatusLED(bool is_running, bool triggered);

#endif /* SCOPE_INPUT_H */
