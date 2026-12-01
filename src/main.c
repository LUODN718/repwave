#include <stdint.h>
#include <stdbool.h>

#include "inc/hw_memmap.h"
#include "driverlib/sysctl.h"
#include "driverlib/fpu.h"
#include "driverlib/systick.h"
#include "driverlib/interrupt.h"

#include "board_config.h"
#include "scope_adc.h"
#include "scope_dsp.h"
#include "scope_fft.h"
#include "scope_ui.h"
#include "scope_input.h"
#include "scope_calib_pwm.h"

static volatile uint32_t g_ms_ticks = 0;

/* SysTick 1ms 节拍中断 */
void SysTick_Handler(void)
{
    g_ms_ticks++;
    ScopeInput_Tick1ms();
}

static void System_InitClockAndFPU(void)
{
    /* 开启 Cortex-M4F 硬件浮点单元并启用惰性压栈 */
    FPUEnable();
    FPULazyStackingEnable();

    /* 配置系统主频为 80 MHz (外部 16 MHz 晶振 -> PLL 400MHz / 5) */
    SysCtlClockSet(SYSCTL_SYSDIV_2_5 | SYSCTL_USE_PLL |
                   SYSCTL_OSC_MAIN | SYSCTL_XTAL_16MHZ);

    /* 配置 SysTick 为 1 ms 中断 */
    SysTickPeriodSet(SYS_CLK_HZ / 1000UL);
    SysTickIntEnable();
    SysTickEnable();
}

static void HandleUserInput(ScopeState_t *state,
                            const ScopeMeasure_t *last_meas,
                            const ScopeFFTResult_t *last_fft,
                            bool *ui_top_dirty,
                            bool *ui_bot_dirty,
                            bool *force_redraw)
{
    ScopeButton_t btn = ScopeInput_PopButton();
    int8_t delta = ScopeInput_PopEncoderDelta();

    /* 1. 旋钮按压 (C / PC6): 全局一键切换两套界面 (SCOPE <-> FFT) */
    if (btn == BTN_ENC_SW) {
        state->app_mode = (state->app_mode == APP_MODE_SCOPE) ? APP_MODE_FFT : APP_MODE_SCOPE;
        *ui_top_dirty = true;
        *ui_bot_dirty = true;
        *force_redraw = true;
        return;
    }

    /* 2. 板载按键 SW1(PF4) / SW2(PF0) 响应 */
    switch (btn) {
    case BTN_SW1_SHORT:
        /* 全局: RUN / HOLD 运行暂停切换 */
        state->is_running = !state->is_running;
        if (state->is_running) {
            ScopeADC_StartCapture();
        }
        *ui_top_dirty = true;
        break;

    case BTN_SW1_LONG:
        /* 全局: 一键 AUTO (自动匹配当前模式下的最佳采样率/时基) */
        if (state->app_mode == APP_MODE_SCOPE) {
            if (last_meas->v_pp > 0.2f) {
                state->trig_volts = 0.5f * (last_meas->v_max + last_meas->v_min);
            } else {
                state->trig_volts = 1.65f;
            }
            if (last_meas->freq_hz >= 1.0f) {
                state->timebase_idx = ScopeDSP_SuggestTimebase(last_meas->freq_hz);
                ScopeADC_SetTimebase(state->timebase_idx);
            }
            state->vdiv_idx = (last_meas->v_max <= 1.8f) ? 0U : 1U;
        } else {
            float ref_freq = (last_fft->peak_freq_hz >= 10.0f) ? last_fft->peak_freq_hz : last_meas->freq_hz;
            if (ref_freq >= 10.0f) {
                state->timebase_idx = ScopeFFT_SuggestTimebase(ref_freq);
                ScopeADC_SetTimebase(state->timebase_idx);
            }
        }
        state->is_running = true;
        ScopeADC_StartCapture();
        *ui_top_dirty = true;
        *ui_bot_dirty = true;
        break;

    case BTN_SW2_SHORT:
        if (state->app_mode == APP_MODE_SCOPE) {
            /* 示波器模式: 循环切换旋钮控制项 (时基 -> V/div -> 触发电平) */
            state->knob_mode = (ScopeKnobMode_t)((state->knob_mode + 1U) % 3U);
        } else {
            /* FFT 模式: 切换 LIN (线性幅值) <-> dB (对数分贝) 刻度 */
            state->fft_db_scale = !state->fft_db_scale;
            *force_redraw = true;
        }
        *ui_top_dirty = true;
        *ui_bot_dirty = true;
        break;

    case BTN_SW2_LONG:
        if (state->app_mode == APP_MODE_SCOPE) {
            /* 示波器模式: 切换上升沿 / 下降沿触发 */
            state->trig_edge = (state->trig_edge == TRIG_RISING) ? TRIG_FALLING : TRIG_RISING;
            *ui_bot_dirty = true;
        } else {
            /* FFT 模式下长按 SW2 也可作为备用模式切换 */
            state->app_mode = APP_MODE_SCOPE;
            *ui_top_dirty = true;
            *ui_bot_dirty = true;
            *force_redraw = true;
        }
        break;

    default:
        break;
    }

    /* 3. 处理旋钮 A/B 旋转增减 */
    if (delta != 0) {
        if (state->app_mode == APP_MODE_FFT || state->knob_mode == KNOB_MODE_TIMEBASE) {
            /* FFT 模式下旋钮直接缩放观测频宽 Span (即切换采样率档位) */
            int16_t next = (int16_t)state->timebase_idx + delta;
            int16_t max_tb = (int16_t)ScopeADC_GetTimebaseCount() - 1;
            if (next < 0) next = 0;
            if (next > max_tb) next = max_tb;
            state->timebase_idx = (uint8_t)next;
            ScopeADC_SetTimebase(state->timebase_idx);
            *ui_top_dirty = true;
        } else if (state->knob_mode == KNOB_MODE_VDIV) {
            int16_t next = (int16_t)state->vdiv_idx + delta;
            if (next < 0) next = 0;
            if (next > 2) next = 2;
            state->vdiv_idx = (uint8_t)next;
            *ui_top_dirty = true;
            *force_redraw = true;
        } else {
            state->trig_volts += (float)delta * 0.10f;
            if (state->trig_volts < 0.10f) state->trig_volts = 0.10f;
            if (state->trig_volts > 3.20f) state->trig_volts = 3.20f;
            *ui_bot_dirty = true;
            *force_redraw = true;
        }
    }
}

int main(void)
{
    ScopeState_t state = {
        .app_mode     = APP_MODE_SCOPE,     /* 开机默认进入时域示波器 */
        .is_running   = true,
        .timebase_idx = 2,                  /* 默认 200 us/div (100 kHz, FFT Span=50kHz) */
        .vdiv_idx     = 1,                  /* 默认 1.00 V/div */
        .trig_volts   = 1.65f,              /* 默认 1.65 V 中点触发 */
        .trig_edge    = TRIG_RISING,
        .knob_mode    = KNOB_MODE_TIMEBASE,
        .fft_db_scale = false               /* FFT 默认线性幅值刻度 */
    };

    ScopeMeasure_t   meas = {0};
    ScopeFFTResult_t fft  = {0};
    bool ui_top_dirty = true;
    bool ui_bot_dirty = true;
    bool force_redraw = false;
    bool has_data     = false;
    uint32_t last_uart_ms = 0;

    /* 1. 初始化时钟、FPU 与外设模块 */
    System_InitClockAndFPU();
    ScopeUART_Init();
    ScopeInput_Init();
    ScopeCalibPWM_Init(CALIB_DEFAULT_FREQ_HZ);  /* PB4 输出 1kHz 校准方波 */
    ScopeUI_Init();
    ScopeADC_Init();
    ScopeADC_SetTimebase(state.timebase_idx);

    IntMasterEnable();

    /* 绘制初始界面并启动第一帧 DMA 采集 */
    ScopeUI_DrawTopBar(&state);
    ScopeUI_DrawBottomBar(&meas, &state);
    ScopeADC_StartCapture();

    while (1) {
        /* 2. 响应旋钮按压(切模式)、板载按键 SW1/SW2 与旋钮旋转 */
        HandleUserInput(&state, &meas, &fft, &ui_top_dirty, &ui_bot_dirty, &force_redraw);

        if (ui_top_dirty) {
            if (state.app_mode == APP_MODE_SCOPE) {
                ScopeUI_DrawTopBar(&state);
            } else {
                ScopeUI_DrawFFTTopBar(&state);
            }
            ui_top_dirty = false;
        }

        if (ui_bot_dirty) {
            if (state.app_mode == APP_MODE_SCOPE) {
                ScopeUI_DrawBottomBar(&meas, &state);
            } else {
                ScopeUI_DrawFFTBottomBar(&fft);
            }
            ui_bot_dirty = false;
        }

        /* 暂停(HOLD)状态下切换模式或切 LIN/dB 时，用现有缓存立刻重绘画面 */
        if (force_redraw && has_data && !state.is_running) {
            const uint16_t *buf = ScopeADC_GetBuffer();
            const ScopeTimebase_t *tb = ScopeADC_GetTimebaseInfo(state.timebase_idx);
            if (state.app_mode == APP_MODE_SCOPE) {
                ScopeDSP_Process(buf, SCOPE_BUF_LEN, tb->sample_hz,
                                 state.trig_volts, state.trig_edge, &meas);
                ScopeUI_DrawWaveform(buf, meas.trig_index, &state);
                ScopeUI_DrawBottomBar(&meas, &state);
            } else {
                ScopeFFT_Compute(buf, tb->sample_hz, state.fft_db_scale, &fft);
                ScopeUI_DrawFFTSpectrum(&fft);
                ScopeUI_DrawFFTBottomBar(&fft);
            }
            force_redraw = false;
        }

        /* 3. 等待 DMA 一帧采样完成 */
        if (state.is_running && ScopeADC_IsCaptureDone()) {
            const uint16_t *buf = ScopeADC_GetBuffer();
            const ScopeTimebase_t *tb = ScopeADC_GetTimebaseInfo(state.timebase_idx);
            has_data     = true;
            force_redraw = false;

            /* 计算时域统计参数 */
            ScopeDSP_Process(buf, SCOPE_BUF_LEN, tb->sample_hz,
                             state.trig_volts, state.trig_edge, &meas);

            if (state.app_mode == APP_MODE_SCOPE) {
                ScopeUI_DrawWaveform(buf, meas.trig_index, &state);
                ScopeUI_DrawBottomBar(&meas, &state);
                ScopeInput_SetStatusLED(true, meas.triggered);
            } else {
                ScopeFFT_Compute(buf, tb->sample_hz, state.fft_db_scale, &fft);
                ScopeUI_DrawFFTSpectrum(&fft);
                ScopeUI_DrawFFTBottomBar(&fft);
                ScopeInput_SetStatusLED(true, fft.peak_freq_hz >= 1.0f);
            }

            /* 每 500ms 通过 UART0 打印测量摘要 */
            if ((g_ms_ticks - last_uart_ms) >= 500UL) {
                last_uart_ms = g_ms_ticks;
                ScopeUART_PrintSummary(&meas, tb->sample_hz);
            }

            /* 启动下一帧 DMA 采集 */
            ScopeADC_StartCapture();
        } else if (!state.is_running) {
            ScopeInput_SetStatusLED(false, false);
        }
    }
}
