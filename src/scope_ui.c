#include "scope_ui.h"
#include "scope_adc.h"
#include "st7735.h"
#include <stdio.h>

/* 屏幕分区坐标 (160 x 128 横屏) */
#define TOP_BAR_H       16
#define WAVE_Y_TOP      16
#define WAVE_HEIGHT     96      /* 4 格 * 24 px/格 */
#define WAVE_Y_BOT      (WAVE_Y_TOP + WAVE_HEIGHT - 1)  /* 111 */
#define BOT_BAR_Y       112
#define BOT_BAR_H       16

#define GRID_STEP_X     20      /* 8 格 * 20 px = 160 px */
#define GRID_STEP_Y     24      /* 4 格 * 24 px = 96 px */

static const float g_vdiv_table[3] = { 0.50f, 1.00f, 2.00f };

/* 单列像素缓冲: 仅占用 96 * 2 = 192 字节 RAM，实现零闪烁刷波形与频谱 */
static uint16_t g_col_buf[WAVE_HEIGHT];

float ScopeUI_GetVdivVolts(uint8_t vdiv_idx)
{
    if (vdiv_idx >= 3U) vdiv_idx = 1U;
    return g_vdiv_table[vdiv_idx];
}

void ScopeUI_Init(void)
{
    ST7735_Init();
    ST7735_FillRect(0, 0, ST7735_WIDTH, TOP_BAR_H, COLOR_BAR_BG);
    ST7735_FillRect(0, WAVE_Y_TOP, ST7735_WIDTH, WAVE_HEIGHT, COLOR_DARK_BG);
    ST7735_FillRect(0, BOT_BAR_Y, ST7735_WIDTH, BOT_BAR_H, COLOR_BAR_BG);

    /* 顶部与底部分隔线 */
    ST7735_DrawHLine(0, WAVE_Y_TOP - 1, ST7735_WIDTH, COLOR_AXIS);
    ST7735_DrawHLine(0, BOT_BAR_Y,      ST7735_WIDTH, COLOR_AXIS);
}

/* =========================================================================
 * 模式 1: 时域示波器 UI
 * ========================================================================= */
void ScopeUI_DrawTopBar(const ScopeState_t *state)
{
    char text[24];
    const ScopeTimebase_t *tb = ScopeADC_GetTimebaseInfo(state->timebase_idx);
    float vdiv = ScopeUI_GetVdivVolts(state->vdiv_idx);

    /* 先清顶栏背景避免切模式残留字符 */
    ST7735_FillRect(0, 0, ST7735_WIDTH, TOP_BAR_H - 1, COLOR_BAR_BG);

    /* 1. CH1 标识 */
    ST7735_DrawString(2, 4, "CH1", COLOR_WAVE_YEL, COLOR_BAR_BG);

    /* 2. 垂直刻度 (若旋钮当前焦点为 V/div，青色高亮) */
    snprintf(text, sizeof(text), "%.2fV", vdiv);
    ST7735_DrawString(26, 4, text,
                      (state->knob_mode == KNOB_MODE_VDIV) ? COLOR_BLACK : COLOR_WHITE,
                      (state->knob_mode == KNOB_MODE_VDIV) ? COLOR_CYAN  : COLOR_BAR_BG);

    /* 3. 水平时基 (若旋钮当前焦点为时基，青色高亮) */
    snprintf(text, sizeof(text), "%s/d", tb->label);
    ST7735_DrawString(64, 4, text,
                      (state->knob_mode == KNOB_MODE_TIMEBASE) ? COLOR_BLACK : COLOR_WHITE,
                      (state->knob_mode == KNOB_MODE_TIMEBASE) ? COLOR_CYAN  : COLOR_BAR_BG);

    /* 4. 运行状态 RUN / HOLD */
    if (state->is_running) {
        ST7735_DrawString(132, 4, "RUN ", COLOR_GREEN, COLOR_BAR_BG);
    } else {
        ST7735_DrawString(132, 4, "HOLD", COLOR_RED, COLOR_BAR_BG);
    }
}

/* 将电压 (0~3.3V) 映射为波形区内部行号 [0..WAVE_HEIGHT-1] (0在顶部, 95在底部0V) */
static uint8_t volts_to_wave_row(float volts, float full_scale_v)
{
    float norm = volts / full_scale_v;
    int32_t row;
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;
    row = (WAVE_HEIGHT - 1) - (int32_t)(norm * (float)(WAVE_HEIGHT - 1) + 0.5f);
    if (row < 0) row = 0;
    if (row >= WAVE_HEIGHT) row = WAVE_HEIGHT - 1;
    return (uint8_t)row;
}

void ScopeUI_DrawWaveform(const uint16_t *raw_buf,
                          uint16_t trig_index,
                          const ScopeState_t *state)
{
    uint8_t x, y;
    float full_scale_v = ScopeUI_GetVdivVolts(state->vdiv_idx) * 4.0f; /* 4 格满量程 */
    uint8_t trig_row   = volts_to_wave_row(state->trig_volts, full_scale_v);
    uint8_t prev_row   = WAVE_HEIGHT - 1;

    if (!raw_buf) return;
    if (trig_index + ST7735_WIDTH > SCOPE_BUF_LEN) {
        trig_index = 0;
    }

    for (x = 0; x < ST7735_WIDTH; x++) {
        bool is_vgrid = ((x % GRID_STEP_X) == 0);
        bool is_vaxis = (x == (ST7735_WIDTH / 2));

        for (y = 0; y < WAVE_HEIGHT; y++) {
            bool is_hgrid = ((y % GRID_STEP_Y) == 0);
            bool is_haxis = (y == (WAVE_HEIGHT / 2));

            if (is_vaxis && ((y & 1U) == 0)) {
                g_col_buf[y] = COLOR_AXIS;
            } else if (is_haxis && ((x & 1U) == 0)) {
                g_col_buf[y] = COLOR_AXIS;
            } else if ((is_vgrid && ((y & 3U) == 0)) || (is_hgrid && ((x & 3U) == 0))) {
                g_col_buf[y] = COLOR_GRID;
            } else {
                g_col_buf[y] = COLOR_DARK_BG;
            }
        }

        /* 触发电平参考标记 */
        if (x >= (ST7735_WIDTH - 4) ||
            (state->knob_mode == KNOB_MODE_TRIG_LEVEL && ((x & 3U) == 0))) {
            g_col_buf[trig_row] = COLOR_ORANGE;
        }

        /* 采样点折线竖直插值连接 */
        {
            float volts = (float)(raw_buf[trig_index + x] & 0x0FFFU) *
                          (ADC_VREF_VOLTS / ADC_MAX_COUNT);
            uint8_t curr_row = volts_to_wave_row(volts, full_scale_v);
            uint8_t y_min, y_max;

            if (x == 0) {
                prev_row = curr_row;
            }
            y_min = (curr_row < prev_row) ? curr_row : prev_row;
            y_max = (curr_row > prev_row) ? curr_row : prev_row;
            for (y = y_min; y <= y_max; y++) {
                g_col_buf[y] = COLOR_WAVE_YEL;
            }
            prev_row = curr_row;
        }

        ST7735_SetWindow(x, WAVE_Y_TOP, x, WAVE_Y_BOT);
        ST7735_PushPixels(g_col_buf, WAVE_HEIGHT);
    }
}

void ScopeUI_DrawBottomBar(const ScopeMeasure_t *meas, const ScopeState_t *state)
{
    char text[28];

    if (meas->freq_hz < 1.0f && meas->v_pp < 0.15f) {
        snprintf(text, sizeof(text), "Vdc %.2fV ", meas->v_avg);
        ST7735_DrawString(2, BOT_BAR_Y + 4, text, COLOR_WAVE_YEL, COLOR_BAR_BG);

        snprintf(text, sizeof(text), "Vpp %.2fV  ", meas->v_pp);
        ST7735_DrawString(66, BOT_BAR_Y + 4, text, COLOR_WHITE, COLOR_BAR_BG);
    } else {
        snprintf(text, sizeof(text), "Vpp %.2fV ", meas->v_pp);
        ST7735_DrawString(2, BOT_BAR_Y + 4, text, COLOR_WHITE, COLOR_BAR_BG);

        if (meas->freq_hz >= 1000.0f) {
            snprintf(text, sizeof(text), "F:%5.2fkHz", meas->freq_hz / 1000.0f);
        } else if (meas->freq_hz >= 1.0f) {
            snprintf(text, sizeof(text), "F:%6.0fHz", meas->freq_hz);
        } else {
            snprintf(text, sizeof(text), "F:  ---   ");
        }
        ST7735_DrawString(66, BOT_BAR_Y + 4, text, COLOR_WHITE, COLOR_BAR_BG);
    }

    snprintf(text, sizeof(text), "%c", (state->trig_edge == TRIG_RISING) ? '^' : 'v');
    ST7735_DrawString(150, BOT_BAR_Y + 4, text,
                      (state->knob_mode == KNOB_MODE_TRIG_LEVEL) ? COLOR_BLACK : COLOR_ORANGE,
                      (state->knob_mode == KNOB_MODE_TRIG_LEVEL) ? COLOR_ORANGE : COLOR_BAR_BG);
}

/* =========================================================================
 * 模式 2: 256 点 FFT 频谱分析仪 UI
 * ========================================================================= */
void ScopeUI_DrawFFTTopBar(const ScopeState_t *state)
{
    char text[24];
    const ScopeTimebase_t *tb = ScopeADC_GetTimebaseInfo(state->timebase_idx);
    uint32_t span_hz = tb->sample_hz / 2UL;

    ST7735_FillRect(0, 0, ST7735_WIDTH, TOP_BAR_H - 1, COLOR_BAR_BG);

    /* 1. FFT 模式标识 */
    ST7735_DrawString(2, 4, "FFT", COLOR_CYAN, COLOR_BAR_BG);

    /* 2. 当前频谱满量程 Span (旋钮直接调节，青色高亮) */
    if (span_hz >= 1000UL) {
        snprintf(text, sizeof(text), "0-%lukHz", (unsigned long)(span_hz / 1000UL));
    } else {
        snprintf(text, sizeof(text), "0-%luHz", (unsigned long)span_hz);
    }
    ST7735_DrawString(26, 4, text, COLOR_BLACK, COLOR_CYAN);

    /* 3. 刻度模式 LIN / dB (按 SW2 短按切换) */
    ST7735_DrawString(96, 4, state->fft_db_scale ? " dB" : "LIN", COLOR_WAVE_YEL, COLOR_BAR_BG);

    /* 4. 运行状态 RUN / HOLD */
    if (state->is_running) {
        ST7735_DrawString(132, 4, "RUN ", COLOR_GREEN, COLOR_BAR_BG);
    } else {
        ST7735_DrawString(132, 4, "HOLD", COLOR_RED, COLOR_BAR_BG);
    }
}

void ScopeUI_DrawFFTSpectrum(const ScopeFFTResult_t *fft)
{
    uint8_t x, y;
    uint8_t peak_x = 0xFF;

    if (!fft) return;

    if (fft->peak_bin >= 1U && fft->peak_bin < SCOPE_FFT_BINS) {
        peak_x = (uint8_t)(((uint32_t)(fft->peak_bin - 1U) * (ST7735_WIDTH - 1U)) / (SCOPE_FFT_BINS - 2U));
    }

    for (x = 0; x < ST7735_WIDTH; x++) {
        /* 将屏幕 160 列线性映射到 bin 1 .. 127 */
        uint16_t bin = 1U + (uint16_t)(((uint32_t)x * (SCOPE_FFT_BINS - 2U)) / (ST7735_WIDTH - 1U));
        float mag = fft->mag_norm[bin];
        uint8_t bar_h = (uint8_t)(mag * (float)(WAVE_HEIGHT - 6) + 0.5f);
        uint8_t top_y = (bar_h < WAVE_HEIGHT) ? (uint8_t)(WAVE_HEIGHT - 1U - bar_h) : 0U;

        bool is_vgrid = ((x % GRID_STEP_X) == 0);
        bool is_peak_col = (peak_x != 0xFF && (x == peak_x || x + 1 == peak_x || x == peak_x + 1));

        for (y = 0; y < WAVE_HEIGHT; y++) {
            bool is_hgrid = ((y % GRID_STEP_Y) == 0);

            if (y >= top_y && bar_h > 0U) {
                /* 主峰列用亮黄色/橙色高亮，其余频谱柱用经典青色 */
                if (is_peak_col) {
                    g_col_buf[y] = (y <= top_y + 2U) ? COLOR_ORANGE : COLOR_WAVE_YEL;
                } else {
                    g_col_buf[y] = (y == top_y) ? COLOR_WHITE : COLOR_CYAN;
                }
            } else if ((is_vgrid && ((y & 3U) == 0)) || (is_hgrid && ((x & 3U) == 0))) {
                g_col_buf[y] = COLOR_GRID;
            } else {
                g_col_buf[y] = COLOR_DARK_BG;
            }
        }

        ST7735_SetWindow(x, WAVE_Y_TOP, x, WAVE_Y_BOT);
        ST7735_PushPixels(g_col_buf, WAVE_HEIGHT);
    }
}

void ScopeUI_DrawFFTBottomBar(const ScopeFFTResult_t *fft)
{
    char text[28];

    if (!fft) return;

    /* 左侧: 主峰频率 Pk */
    if (fft->peak_freq_hz >= 1000.0f) {
        snprintf(text, sizeof(text), "Pk:%5.2fkHz ", fft->peak_freq_hz / 1000.0f);
    } else if (fft->peak_freq_hz >= 1.0f) {
        snprintf(text, sizeof(text), "Pk:%6.0fHz ", fft->peak_freq_hz);
    } else {
        snprintf(text, sizeof(text), "Pk:  DC/--- ");
    }
    ST7735_DrawString(2, BOT_BAR_Y + 4, text, COLOR_WAVE_YEL, COLOR_BAR_BG);

    /* 右侧: 主峰估算幅值 */
    snprintf(text, sizeof(text), "A:%.2fV   ", fft->peak_amp_v);
    ST7735_DrawString(86, BOT_BAR_Y + 4, text, COLOR_WHITE, COLOR_BAR_BG);
}
