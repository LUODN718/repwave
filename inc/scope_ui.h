#ifndef SCOPE_UI_H
#define SCOPE_UI_H

#include <stdint.h>
#include <stdbool.h>
#include "scope_dsp.h"

/* 两套主工作模式 (板载 SW2 短按一键切换) */
typedef enum {
    APP_MODE_SCOPE = 0,         /* 模式 1: 时域数字示波器 */
    APP_MODE_PWM                /* 模式 2: PB4 可调 PWM 信号发生器 */
} ScopeAppMode_t;

/* 示波器模式下旋钮当前调节的参数项 (SW1 长按循环切换) */
typedef enum {
    KNOB_MODE_TIMEBASE = 0,     /* 调节水平时基 (us/div, ms/div) */
    KNOB_MODE_VDIV,             /* 调节垂直刻度 (V/div) */
    KNOB_MODE_TRIG_LEVEL        /* 调节软件触发电平 (0.1 ~ 3.2V) */
} ScopeKnobMode_t;

/* 示波器与 PWM 发生器当前运行时状态 */
typedef struct {
    ScopeAppMode_t  app_mode;       /* 当前大模式: SCOPE / PWM */
    bool            is_running;     /* true=RUN, false=HOLD */
    uint8_t         timebase_idx;   /* 当前时基/采样率档位索引 */
    uint8_t         vdiv_idx;       /* 垂直档位索引 */
    float           trig_volts;     /* 触发电平 (V) */
    ScopeTrigEdge_t trig_edge;      /* 触发边沿 */
    ScopeKnobMode_t knob_mode;      /* 示波器模式下的旋钮焦点 */
    uint32_t        pwm_freq_hz;    /* PB4 PWM 输出频率 (Hz) */
    uint8_t         pwm_duty_pct;   /* PB4 PWM 占空比 (5 ~ 95%) */
    bool            pwm_edit_duty;  /* false=旋钮调频率, true=旋钮调占空比 */
} ScopeState_t;

/* 初始化并绘制静态界面框架 */
void ScopeUI_Init(void);

/* ======================== 模式 1: 时域示波器 UI ======================== */
void ScopeUI_DrawTopBar(const ScopeState_t *state);
void ScopeUI_DrawWaveform(const uint16_t *raw_buf,
                          uint16_t trig_index,
                          const ScopeState_t *state);
void ScopeUI_DrawBottomBar(const ScopeMeasure_t *meas, const ScopeState_t *state);
float ScopeUI_GetVdivVolts(uint8_t vdiv_idx);

/* ======================== 模式 2: 可调 PWM 信号源 UI ==================== */
void ScopeUI_DrawPWMScreen(const ScopeState_t *state);
void ScopeUI_DrawPWMEncStatus(uint8_t a, uint8_t b, uint32_t edges);

#endif /* SCOPE_UI_H */
