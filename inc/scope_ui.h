#ifndef SCOPE_UI_H
#define SCOPE_UI_H

#include <stdint.h>
#include <stdbool.h>
#include "scope_dsp.h"

/* 旋钮当前调节的参数项 (按 MENU 键循环切换) */
typedef enum {
    KNOB_MODE_TIMEBASE = 0,     /* 调节水平时基 (us/div, ms/div) */
    KNOB_MODE_VDIV,             /* 调节垂直刻度 (V/div) */
    KNOB_MODE_TRIG_LEVEL        /* 调节软件触发电平 (0.1 ~ 3.2V) */
} ScopeKnobMode_t;

/* 示波器当前运行时状态 (传给 UI 层渲染) */
typedef struct {
    bool            is_running;     /* true=RUN, false=HOLD */
    uint8_t         timebase_idx;   /* 当前时基档位索引 */
    uint8_t         vdiv_idx;       /* 垂直档位索引: 0=0.5V/div, 1=1.0V/div, 2=2.0V/div */
    float           trig_volts;     /* 触发电平 (V) */
    ScopeTrigEdge_t trig_edge;      /* 触发边沿 */
    ScopeKnobMode_t knob_mode;      /* 当前旋钮焦点 */
} ScopeState_t;

/* 初始化并绘制静态界面框架 */
void ScopeUI_Init(void);

/* 绘制顶部状态栏: CH1 | V/div | Timebase | RUN/HOLD */
void ScopeUI_DrawTopBar(const ScopeState_t *state);

/*
 * 零闪烁刷新中间波形区 (x: 0..159, y: 16..111, 8x4 网格)
 * 采用按列缓冲重绘: 仅占用 192 字节 RAM，彻底消除清屏闪烁
 */
void ScopeUI_DrawWaveform(const uint16_t *raw_buf,
                          uint16_t trig_index,
                          const ScopeState_t *state);

/* 绘制底部测量栏: Vpp | Freq (以及触发沿提示) */
void ScopeUI_DrawBottomBar(const ScopeMeasure_t *meas, const ScopeState_t *state);

/* 获取当前垂直档位对应的 V/div 数值 */
float ScopeUI_GetVdivVolts(uint8_t vdiv_idx);

#endif /* SCOPE_UI_H */
