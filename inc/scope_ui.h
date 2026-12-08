#ifndef SCOPE_UI_H
#define SCOPE_UI_H

#include <stdint.h>
#include <stdbool.h>
#include "scope_dsp.h"
#include "scope_fft.h"

/* 两套主工作模式 (长按旋钮 C/PC6 切换) */
typedef enum {
    APP_MODE_SCOPE = 0,         /* 模式 1: 时域数字示波器 */
    APP_MODE_FFT                /* 模式 2: 256 点 FFT 频谱分析仪 */
} ScopeAppMode_t;

/* 示波器模式下旋钮当前调节的参数项 (短按旋钮循环切换) */
typedef enum {
    KNOB_MODE_TIMEBASE = 0,     /* 调节水平时基 (us/div, ms/div) */
    KNOB_MODE_VDIV,             /* 调节垂直刻度 (V/div) */
    KNOB_MODE_TRIG_LEVEL        /* 调节软件触发电平 (0.1 ~ 3.2V) */
} ScopeKnobMode_t;

/* 示波器当前运行时状态 (传给 UI 层渲染) */
typedef struct {
    ScopeAppMode_t  app_mode;       /* 当前大模式: SCOPE / FFT */
    bool            is_running;     /* true=RUN, false=HOLD */
    uint8_t         timebase_idx;   /* 当前时基/采样率档位索引 */
    uint8_t         vdiv_idx;       /* 垂直档位: 0=0.50V/div, 1=0.60V/div, 2=1.00V/div */
    float           trig_volts;     /* 触发电平 (V) */
    ScopeTrigEdge_t trig_edge;      /* 触发边沿 */
    ScopeKnobMode_t knob_mode;      /* 示波器模式下的旋钮焦点 */
    bool            fft_db_scale;   /* FFT 刻度: false=LIN(线性), true=dB(对数) */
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

/* ======================== 模式 2: FFT 频谱仪 UI ======================== */
void ScopeUI_DrawFFTTopBar(const ScopeState_t *state);
void ScopeUI_DrawFFTSpectrum(const ScopeFFTResult_t *fft);
void ScopeUI_DrawFFTBottomBar(const ScopeFFTResult_t *fft, const ScopeState_t *state);

#endif /* SCOPE_UI_H */
