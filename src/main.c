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
#include "scope_ui.h"
#include "scope_input.h"
#include "scope_calib_pwm.h"

static volatile uint32_t g_ms_ticks = 0;

/* SysTick 1ms 节拍中断 (需在 startup_rvmdk.S 中映射到 SysTick_Handler) */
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
                            bool *ui_top_dirty,
                            bool *ui_bot_dirty)
{
    ScopeButton_t btn = ScopeInput_PopButton();
    int8_t delta = ScopeInput_PopEncoderDelta();

    /* 1. 处理板载按键 SW1(PF4) / SW2(PF0) 与旋钮 C(PC6) 按压 */
    switch (btn) {
    case BTN_SW2_SHORT:
    case BTN_ENC_SW:
        /* SW2 短按 或 旋钮按压: 循环切换旋钮调节项 (时基 -> 垂直档位 -> 触发电平) */
        state->knob_mode = (ScopeKnobMode_t)((state->knob_mode + 1U) % 3U);
        *ui_top_dirty = true;
        *ui_bot_dirty = true;
        break;

    case BTN_SW1_SHORT:
        /* SW1 短按: 运行 / 暂停 (HOLD) 切换 */
        state->is_running = !state->is_running;
        if (state->is_running) {
            ScopeADC_StartCapture();
        }
        *ui_top_dirty = true;
        break;

    case BTN_SW2_LONG:
        /* SW2 长按: 切换上升沿 / 下降沿触发 */
        state->trig_edge = (state->trig_edge == TRIG_RISING) ? TRIG_FALLING : TRIG_RISING;
        *ui_bot_dirty = true;
        break;

    case BTN_SW1_LONG:
        /* SW1 长按: 一键 AUTO 自动匹配触发电平、时基和垂直档位 */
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
        state->is_running = true;
        ScopeADC_StartCapture();
        *ui_top_dirty = true;
        *ui_bot_dirty = true;
        break;

    default:
        break;
    }

    /* 2. 处理 EC11 旋钮增减 */
    if (delta != 0) {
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
        } else {
            state->trig_volts += (float)delta * 0.10f;
            if (state->trig_volts < 0.10f) state->trig_volts = 0.10f;
            if (state->trig_volts > 3.20f) state->trig_volts = 3.20f;
            *ui_bot_dirty = true;
        }
    }
}

int main(void)
{
    ScopeState_t state = {
        .is_running   = true,
        .timebase_idx = 2,                  /* 默认 200 us/div (100 kHz) */
        .vdiv_idx     = 1,                  /* 默认 1.00 V/div */
        .trig_volts   = 1.65f,              /* 默认 1.65 V 中点触发 */
        .trig_edge    = TRIG_RISING,
        .knob_mode    = KNOB_MODE_TIMEBASE
    };

    ScopeMeasure_t meas = {0};
    bool ui_top_dirty = true;
    bool ui_bot_dirty = true;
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

    /* 绘制初始顶栏并启动第一帧 DMA 采集 */
    ScopeUI_DrawTopBar(&state);
    ScopeUI_DrawBottomBar(&meas, &state);
    ScopeADC_StartCapture();

    while (1) {
        /* 2. 响应面板按键与 EC11 旋钮 */
        HandleUserInput(&state, &meas, &ui_top_dirty, &ui_bot_dirty);

        if (ui_top_dirty) {
            ScopeUI_DrawTopBar(&state);
            ui_top_dirty = false;
        }
        if (ui_bot_dirty) {
            ScopeUI_DrawBottomBar(&meas, &state);
            ui_bot_dirty = false;
        }

        /* 3. 等待 DMA 一帧采样完成 (HOLD 模式下保持当前画面) */
        if (state.is_running && ScopeADC_IsCaptureDone()) {
            const uint16_t *buf = ScopeADC_GetBuffer();
            const ScopeTimebase_t *tb = ScopeADC_GetTimebaseInfo(state.timebase_idx);

            /* 计算 Vpp/Vrms/频率 与 软件触发起点 */
            ScopeDSP_Process(buf, SCOPE_BUF_LEN, tb->sample_hz,
                             state.trig_volts, state.trig_edge, &meas);

            /* 零闪烁刷新中间波形区 + 底部测量值 */
            ScopeUI_DrawWaveform(buf, meas.trig_index, &state);
            ScopeUI_DrawBottomBar(&meas, &state);
            ScopeInput_SetStatusLED(state.is_running, meas.triggered);

            /* 每 500ms 通过 UART0 打印一次测量值，方便上位机核对 */
            if ((g_ms_ticks - last_uart_ms) >= 500UL) {
                last_uart_ms = g_ms_ticks;
                ScopeUART_PrintSummary(&meas, tb->sample_hz);
            }

            /* 开启下一帧 DMA 采集 */
            ScopeADC_StartCapture();
        } else if (!state.is_running) {
            ScopeInput_SetStatusLED(false, false);
        }
    }
}
