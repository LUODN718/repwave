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
    FPUEnable();
    FPULazyStackingEnable();

    SysCtlClockSet(SYSCTL_SYSDIV_2_5 | SYSCTL_USE_PLL |
                   SYSCTL_OSC_MAIN | SYSCTL_XTAL_16MHZ);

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
    ScopeButton_t btn;
    int8_t delta;

    /* 1. 把环形队列里累积的所有按键事件依次消费干净，防止刷屏期连按丢键 */
    while ((btn = ScopeInput_PopButton()) != BTN_NONE) {
        switch (btn) {
        case BTN_SW1_PRESS:
            /* SW1 按下即切 RUN / HOLD，停掉或重启采集，不误触 AUTO */
            state->is_running = !state->is_running;
            if (state->is_running) {
                ScopeADC_StartCapture();
            } else {
                ScopeADC_StopCapture();
            }
            *ui_top_dirty = true;
            break;

        case BTN_SW2_SHORT:
            /* SW2 短按: 一键 AUTO 自动匹配最佳参数 */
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
                state->vdiv_idx = (last_meas->v_max <= 2.8f) ? 0U : 1U;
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

        case BTN_SW2_LONG:
            /* SW2 长按: 示波器切触发沿 (^/v), FFT 切 LIN/dB */
            if (state->app_mode == APP_MODE_SCOPE) {
                state->trig_edge = (state->trig_edge == TRIG_RISING) ? TRIG_FALLING : TRIG_RISING;
                *ui_top_dirty = true;
            } else {
                state->fft_db_scale = !state->fft_db_scale;
                *ui_top_dirty = true;
                *ui_bot_dirty = true;
                *force_redraw = true;
            }
            break;

        case BTN_ENC_SHORT:
            /* 短按旋钮: 示波器切旋钮焦点 (Time -> Vdiv -> Trig), FFT 切 LIN/dB */
            if (state->app_mode == APP_MODE_SCOPE) {
                state->knob_mode = (ScopeKnobMode_t)((state->knob_mode + 1U) % 3U);
                *ui_top_dirty = true;
                *ui_bot_dirty = true;
                *force_redraw = true;
            } else {
                state->fft_db_scale = !state->fft_db_scale;
                *ui_top_dirty = true;
                *ui_bot_dirty = true;
                *force_redraw = true;
            }
            break;

        case BTN_ENC_LONG:
            /* 长按旋钮 (0.7s): 一键切换【时域示波器 SCOPE】<->【FFT 频谱仪】 */
            state->app_mode = (state->app_mode == APP_MODE_SCOPE) ? APP_MODE_FFT : APP_MODE_SCOPE;
            *ui_top_dirty = true;
            *ui_bot_dirty = true;
            *force_redraw = true;
            break;

        default:
            break;
        }
    }

    /* 2. 处理旋钮旋转增减 */
    delta = ScopeInput_PopEncoderDelta();
    if (delta != 0) {
        if (state->app_mode == APP_MODE_FFT || state->knob_mode == KNOB_MODE_TIMEBASE) {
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
        .app_mode     = APP_MODE_SCOPE,
        .is_running   = true,
        .timebase_idx = 2,                  /* 默认 200 us/div (160 kHz, FFT Span=80kHz) */
        .vdiv_idx     = 1,                  /* 默认 0.60 V/div (6格满量程 3.60V) */
        .trig_volts   = 1.65f,
        .trig_edge    = TRIG_RISING,
        .knob_mode    = KNOB_MODE_TIMEBASE,
        .fft_db_scale = false
    };

    ScopeMeasure_t   meas = {0};
    ScopeFFTResult_t fft  = {0};
    bool ui_top_dirty = true;
    bool ui_bot_dirty = true;
    bool force_redraw = false;
    bool has_data     = false;
    uint32_t last_uart_ms = 0;

    System_InitClockAndFPU();
    ScopeUART_Init();
    ScopeInput_Init();
    ScopeCalibPWM_Init(CALIB_DEFAULT_FREQ_HZ);
    ScopeUI_Init();
    ScopeADC_Init();
    ScopeADC_SetTimebase(state.timebase_idx);

    IntMasterEnable();

    ScopeUI_DrawTopBar(&state);
    ScopeUI_DrawBottomBar(&meas, &state);
    ScopeADC_StartCapture();

    while (1) {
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
                ScopeUI_DrawFFTBottomBar(&fft, &state);
            }
            ui_bot_dirty = false;
        }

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
                ScopeUI_DrawFFTBottomBar(&fft, &state);
            }
            force_redraw = false;
        }

        if (state.is_running && ScopeADC_IsCaptureDone()) {
            const uint16_t *buf = ScopeADC_GetBuffer();
            const ScopeTimebase_t *tb = ScopeADC_GetTimebaseInfo(state.timebase_idx);
            has_data     = true;
            force_redraw = false;

            ScopeDSP_Process(buf, SCOPE_BUF_LEN, tb->sample_hz,
                             state.trig_volts, state.trig_edge, &meas);

            if (state.app_mode == APP_MODE_SCOPE) {
                ScopeUI_DrawWaveform(buf, meas.trig_index, &state);
                ScopeUI_DrawBottomBar(&meas, &state);
                ScopeInput_SetStatusLED(true, meas.triggered);
            } else {
                ScopeFFT_Compute(buf, tb->sample_hz, state.fft_db_scale, &fft);
                ScopeUI_DrawFFTSpectrum(&fft);
                ScopeUI_DrawFFTBottomBar(&fft, &state);
                ScopeInput_SetStatusLED(true, fft.peak_freq_hz >= 1.0f);
            }

            if ((g_ms_ticks - last_uart_ms) >= 500UL) {
                last_uart_ms = g_ms_ticks;
                ScopeUART_PrintSummary(&meas, tb->sample_hz);
            }

            ScopeADC_StartCapture();
        } else if (!state.is_running) {
            ScopeInput_SetStatusLED(false, false);
        }
    }
}
