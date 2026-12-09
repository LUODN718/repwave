#include <stdint.h>
#include <stdbool.h>

#include "inc/hw_memmap.h"
#include "driverlib/sysctl.h"
#include "driverlib/fpu.h"
#include "driverlib/systick.h"
#include "driverlib/interrupt.h"

#include "board_config.h"
#include "st7735.h"
#include "scope_adc.h"
#include "scope_dsp.h"
#include "scope_ui.h"
#include "scope_input.h"
#include "scope_calib_pwm.h"

static volatile uint32_t g_ms_ticks = 0;

/* PB4 可调 PWM 信号源 11 档常用频率 */
static const uint32_t g_pwm_freqs[] = {
    100UL, 200UL, 500UL, 1000UL, 2000UL, 2500UL,
    5000UL, 10000UL, 20000UL, 25000UL, 50000UL
};
#define PWM_FREQ_COUNT ((uint8_t)(sizeof(g_pwm_freqs) / sizeof(g_pwm_freqs[0])))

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
                            uint8_t *pwm_freq_idx,
                            const ScopeMeasure_t *last_meas,
                            bool *ui_top_dirty,
                            bool *ui_bot_dirty,
                            bool *pwm_ui_dirty,
                            bool *force_redraw)
{
    ScopeButton_t btn;
    int8_t delta;

    /*
     * 清晰按键规划:
     *   SW2 短按       : 一键切换主模式 [SCOPE 示波器] <-> [PWM 可调信号源]
     *   SW2 长按(0.7s) : SCOPE = 一键 AUTO; PWM = 复位 1000Hz / 50%
     *   SW1 短按       : SCOPE = RUN / HOLD; PWM = 切换调节项 (Freq <-> Duty)
     *   SW1 长按(0.7s) : SCOPE = 切换旋钮项 (Tm -> Vd -> Tg)
     *   旋钮 (PB0/PB1) : 调节当前青色高亮参数
     */
    while ((btn = ScopeInput_PopButton()) != BTN_NONE) {
        switch (btn) {
        case BTN_SW2_SHORT:
            if (state->app_mode == APP_MODE_SCOPE) {
                state->app_mode = APP_MODE_PWM;
                ScopeADC_StopCapture();
                *pwm_ui_dirty = true;
            } else {
                state->app_mode = APP_MODE_SCOPE;
                /* 切回示波器时清底栏背景避免残留 PWM 提示字 */
                ST7735_FillRect(0, ST7735_HEIGHT - 16, ST7735_WIDTH, 16, COLOR_BAR_BG);
                *ui_top_dirty = true;
                *ui_bot_dirty = true;
                *force_redraw = true;
                if (state->is_running) {
                    ScopeADC_StartCapture();
                }
            }
            break;

        case BTN_SW2_LONG:
            if (state->app_mode == APP_MODE_SCOPE) {
                /* 一键 AUTO */
                if (last_meas->v_pp > 0.2f) {
                    state->trig_volts = 0.5f * (last_meas->v_max + last_meas->v_min);
                } else {
                    state->trig_volts = 1.65f;
                }
                if (last_meas->freq_hz >= 1.0f) {
                    state->timebase_idx = ScopeDSP_SuggestTimebase(last_meas->freq_hz);
                    ScopeADC_SetTimebase(state->timebase_idx);
                }
#ifdef LCD_MODEL_28_ST7789
                state->vdiv_idx = (last_meas->v_max <= 2.8f) ? 0U : 1U;
#else
                state->vdiv_idx = (last_meas->v_max <= 1.8f) ? 0U : 1U;
#endif
                state->is_running = true;
                ScopeADC_StartCapture();
                *ui_top_dirty = true;
                *ui_bot_dirty = true;
            } else {
                /* PWM 模式复位回 1000 Hz / 50% */
                *pwm_freq_idx       = 3U;
                state->pwm_freq_hz  = g_pwm_freqs[*pwm_freq_idx];
                state->pwm_duty_pct = 50U;
                ScopeCalibPWM_SetFreqDuty(state->pwm_freq_hz, state->pwm_duty_pct);
                *pwm_ui_dirty = true;
            }
            break;

        case BTN_SW1_SHORT:
            if (state->app_mode == APP_MODE_SCOPE) {
                state->is_running = !state->is_running;
                if (state->is_running) {
                    ScopeADC_StartCapture();
                } else {
                    ScopeADC_StopCapture();
                }
                *ui_top_dirty = true;
            } else {
                state->pwm_edit_duty = !state->pwm_edit_duty;
                *pwm_ui_dirty = true;
            }
            break;

        case BTN_SW1_LONG:
            if (state->app_mode == APP_MODE_SCOPE) {
                state->knob_mode = (ScopeKnobMode_t)((state->knob_mode + 1U) % 3U);
                *ui_top_dirty = true;
                *ui_bot_dirty = true;
                *force_redraw = true;
            }
            break;

        default:
            break;
        }
    }

    /* 2. 处理旋钮旋转 (PB0/PB1 硬件双边沿中断解码) */
    delta = ScopeInput_PopEncoderDelta();
    if (delta != 0) {
        if (state->app_mode == APP_MODE_PWM) {
            if (!state->pwm_edit_duty) {
                int16_t next = (int16_t)(*pwm_freq_idx) + delta;
                if (next < 0) next = 0;
                if (next >= (int16_t)PWM_FREQ_COUNT) next = (int16_t)PWM_FREQ_COUNT - 1;
                *pwm_freq_idx = (uint8_t)next;
                state->pwm_freq_hz = g_pwm_freqs[*pwm_freq_idx];
            } else {
                int16_t next = (int16_t)state->pwm_duty_pct + (int16_t)delta * 5;
                if (next < 5)  next = 5;
                if (next > 95) next = 95;
                state->pwm_duty_pct = (uint8_t)next;
            }
            ScopeCalibPWM_SetFreqDuty(state->pwm_freq_hz, state->pwm_duty_pct);
            *pwm_ui_dirty = true;
        } else {
            if (state->knob_mode == KNOB_MODE_TIMEBASE) {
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
}

int main(void)
{
    uint8_t pwm_freq_idx = 3U; /* 默认 1000 Hz */
    ScopeState_t state = {
        .app_mode      = APP_MODE_SCOPE, /* 开机默认进入 1.8 寸示波器，按 SW2 切换 PWM 信号源 */
        .is_running    = true,
        .timebase_idx  = 2,          /* 默认 200 us/div */
        .vdiv_idx      = 1,          /* 默认 1.00 V/div (1.8寸) */
        .trig_volts    = 1.65f,
        .trig_edge     = TRIG_RISING,
        .knob_mode     = KNOB_MODE_TIMEBASE,
        .pwm_freq_hz   = 1000UL,
        .pwm_duty_pct  = 50U,
        .pwm_edit_duty = false
    };

    ScopeMeasure_t meas = {0};
    bool ui_top_dirty = true;
    bool ui_bot_dirty = true;
    bool pwm_ui_dirty = false;
    bool force_redraw = false;
    bool has_data     = false;
    uint32_t last_uart_ms = 0;
    uint32_t last_enc_ui_ms = 0;

    IntMasterDisable();
    System_InitClockAndFPU();
    ScopeUART_Init();
    ScopeInput_Init();
    ScopeCalibPWM_Init(state.pwm_freq_hz);
    ScopeUI_Init();
    ScopeADC_Init();
    ScopeADC_SetTimebase(state.timebase_idx);
    IntMasterEnable();

    ScopeUI_DrawTopBar(&state);
    ScopeUI_DrawBottomBar(&meas, &state);
    ScopeADC_StartCapture();

    while (1) {
        HandleUserInput(&state, &pwm_freq_idx, &meas,
                        &ui_top_dirty, &ui_bot_dirty, &pwm_ui_dirty, &force_redraw);

        if (state.app_mode == APP_MODE_PWM) {
            if (pwm_ui_dirty) {
                ScopeUI_DrawTopBar(&state);
    ScopeUI_DrawBottomBar(&meas, &state);
    ScopeADC_StartCapture();
                pwm_ui_dirty = false;
                last_enc_ui_ms = 0;
            }
            if ((g_ms_ticks - last_enc_ui_ms) >= 100UL) {
                uint8_t a = 0, b = 0;
                uint32_t edges = 0;
                last_enc_ui_ms = g_ms_ticks;
                ScopeInput_GetRaw(&a, &b, &edges);
                ScopeUI_DrawPWMEncStatus(a, b, edges);
            }
            /* PWM 模式下蓝绿灯常亮指示信号输出中 */
            ScopeInput_SetStatusLED(true, true);
            continue;
        }

        if (ui_top_dirty) {
            ScopeUI_DrawTopBar(&state);
            ui_top_dirty = false;
        }
        if (ui_bot_dirty) {
            ScopeUI_DrawBottomBar(&meas, &state);
            ui_bot_dirty = false;
        }

        if (force_redraw && has_data && !state.is_running) {
            const uint16_t *buf = ScopeADC_GetBuffer();
            const ScopeTimebase_t *tb = ScopeADC_GetTimebaseInfo(state.timebase_idx);
            ScopeDSP_Process(buf, SCOPE_BUF_LEN, tb->sample_hz,
                             state.trig_volts, state.trig_edge, &meas);
            ScopeUI_DrawWaveform(buf, meas.trig_index, &state);
            ScopeUI_DrawBottomBar(&meas, &state);
            force_redraw = false;
        }

        if (state.is_running && ScopeADC_IsCaptureDone()) {
            const uint16_t *buf = ScopeADC_GetBuffer();
            const ScopeTimebase_t *tb = ScopeADC_GetTimebaseInfo(state.timebase_idx);
            has_data     = true;
            force_redraw = false;

            ScopeDSP_Process(buf, SCOPE_BUF_LEN, tb->sample_hz,
                             state.trig_volts, state.trig_edge, &meas);
            ScopeUI_DrawWaveform(buf, meas.trig_index, &state);
            ScopeUI_DrawBottomBar(&meas, &state);
            ScopeInput_SetStatusLED(true, meas.triggered);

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
