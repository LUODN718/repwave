#ifndef SCOPE_INPUT_H
#define SCOPE_INPUT_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    BTN_NONE = 0,
    BTN_MENU,       /* PC4: 切换旋钮控制项 */
    BTN_RUN,        /* PC5: RUN / HOLD */
    BTN_CH,         /* PC6: 触发沿切换 */
    BTN_AUTO,       /* PC7: 一键 AUTO */
    BTN_ENC_SW      /* PD2: 旋转编码器按压 */
} ScopeButton_t;

/* 初始化 4 个面板按键、EC11 旋转编码器与状态 LED */
void ScopeInput_Init(void);

/* 1ms 系统节拍中调用 (或在主循环定时调用)，完成消抖与编码器采样 */
void ScopeInput_Tick1ms(void);

/* 取出一次按键单击事件 (无事件返回 BTN_NONE) */
ScopeButton_t ScopeInput_PopButton(void);

/* 取出自上次调用以来旋钮转动的步数 (+顺时针, -逆时针) */
int8_t ScopeInput_PopEncoderDelta(void);

/* 更新面板与板载状态 LED (绿灯=RUN, 红灯=HOLD) */
void ScopeInput_SetStatusLED(bool is_running, bool triggered);

#endif /* SCOPE_INPUT_H */
