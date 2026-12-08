#include "scope_ui.h"
#include "scope_adc.h"
#include "st7735.h"
#include <stdio.h>

/* 屏幕分区坐标 (2.8寸 320 x 240 横屏) */
#define TOP_BAR_H       24
#define WAVE_Y_TOP      24
#define WAVE_HEIGHT     180     /* 6 格 * 30 px/格 = 180 px */
#define WAVE_Y_BOT      (WAVE_Y_TOP + WAVE_HEIGHT - 1)  /* 203 */
#define BOT_BAR_Y       204
#define BOT_BAR_H       (ST7735_HEIGHT - BOT_BAR_Y)     /* 36 px */

#define GRID_STEP_X     32      /* 10 格 * 32 px = 320 px */
#define GRID_STEP_Y     30      /* 6 格 * 30 px = 180 px */

/* 6 格满量程分别为: 3.00V / 3.60V(默认看3.3V最饱满) / 6.00V */
static const float g_vdiv_table[3] = { 0.50f, 0.60f, 1.00f };

/* 单列像素缓冲: 仅占用 180 * 2 = 360 字节 RAM，实现零闪烁刷波形与频谱 */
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

    ST7735_FillRect(0, 0, ST7735_WIDTH, TOP_BAR_H - 1, COLOR_BAR_BG);

    /* 1. CH1 标识 (2x 大字) */
    ST7735_DrawStringScaled(4, 4, "CH1", COLOR_WAVE_YEL, COLOR_BAR_BG, 2U);

    /* 2. 垂直刻度 (旋钮焦点为 V/div 时青色高亮) */
    snprintf(text, sizeof(text), "%.2fV", vdiv);
    ST7735_DrawStringScaled(46, 4, text,
                            (state->knob_mode == KNOB_MODE_VDIV) ? COLOR_BLACK : COLOR_WHITE,
                            (state->knob_mode == KNOB_MODE_VDIV) ? COLOR_CYAN  : COLOR_BAR_BG, 2U);

    /* 3. 水平时基 (旋钮焦点为时基时青色高亮) */
    snprintf(text, sizeof(text), "%s/d", tb->label);
    ST7735_DrawStringScaled(114, 4, text,
                            (state->knob_mode == KNOB_MODE_TIMEBASE) ? COLOR_BLACK : COLOR_WHITE,
                            (state->knob_mode == KNOB_MODE_TIMEBASE) ? COLOR_CYAN  : COLOR_BAR_BG, 2U);

    /* 4. 触发沿与触发电平焦点提示 */
    snprintf(text, sizeof(text), "%c", (state->trig_edge == TRIG_RISING) ? '^' : 'v');
    ST7735_DrawStringScaled(210, 4, text,
                            (state->knob_mode == KNOB_MODE_TRIG_LEVEL) ? COLOR_BLACK  : COLOR_ORANGE,
                            (state->knob_mode == KNOB_MODE_TRIG_LEVEL) ? COLOR_ORANGE : COLOR_BAR_BG, 2U);

    /* 5. 运行状态 RUN / HOLD */
    if (state->is_running) {
        ST7735_DrawStringScaled(266, 4, "RUN ", COLOR_GREEN, COLOR_BAR_BG, 2U);
    } else {
        ST7735_DrawStringScaled(266, 4, "HOLD", COLOR_RED, COLOR_BAR_BG, 2U);
    }
}

/* 将电压 (0~full_scale_v) 映射成波形区内部行号 [0..WAVE_HEIGHT-1] */
static uint16_t volts_to_wave_row(float volts, float full_scale_v)
{
    float norm = volts / full_scale_v;
    int32_t row;
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;
    row = (WAVE_HEIGHT - 1) - (int32_t)(norm * (float)(WAVE_HEIGHT - 1) + 0.5f);
    if (row < 0) row = 0;
    if (row >= WAVE_HEIGHT) row = WAVE_HEIGHT - 1;
    return (uint16_t)row;
}

void ScopeUI_DrawWaveform(const uint16_t *raw_buf,
                          uint16_t trig_index,
                          const ScopeState_t *state)
{
    uint16_t x, y;
    float full_scale_v = ScopeUI_GetVdivVolts(state->vdiv_idx) * 6.0f; /* 6 格满量程 */
    uint16_t trig_row  = volts_to_wave_row(state->trig_volts, full_scale_v);
    uint16_t prev_row  = WAVE_HEIGHT - 1;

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

        /* 触发电平参考线 (调节触发电平时全屏虚线提示，平时在最右侧 6 列画标尺) */
        if (x >= (ST7735_WIDTH - 6) ||
            (state->knob_mode == KNOB_MODE_TRIG_LEVEL && ((x & 3U) == 0))) {
            g_col_buf[trig_row] = COLOR_ORANGE;
        }

        /* 采样点折线竖直插值连接 */
        {
            float volts = (float)(raw_buf[trig_index + x] & 0x0FFFU) *
                          (ADC_VREF_VOLTS / ADC_MAX_COUNT);
            uint16_t curr_row = volts_to_wave_row(volts, full_scale_v);
            uint16_t y_min, y_max;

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
    char text[32];
    const char *knob_tag;
    uint16_t tag_bg;

    /* 第一行 (y=207, 2x大字): 测量数据 */
    if (meas->freq_hz < 1.0f && meas->v_pp < 0.15f) {
        snprintf(text, sizeof(text), "Vdc:%.2fV ", meas->v_avg);
        ST7735_DrawStringScaled(4, BOT_BAR_Y + 3, text, COLOR_WAVE_YEL, COLOR_BAR_BG, 2U);

        snprintf(text, sizeof(text), "Vpp:%.2fV ", meas->v_pp);
        ST7735_DrawStringScaled(124, BOT_BAR_Y + 3, text, COLOR_WHITE, COLOR_BAR_BG, 2U);
    } else {
        snprintf(text, sizeof(text), "Vpp:%.2fV ", meas->v_pp);
        ST7735_DrawStringScaled(4, BOT_BAR_Y + 3, text, COLOR_WHITE, COLOR_BAR_BG, 2U);

        if (meas->freq_hz >= 1000.0f) {
            snprintf(text, sizeof(text), "F:%5.2fkHz", meas->freq_hz / 1000.0f);
        } else if (meas->freq_hz >= 1.0f) {
            snprintf(text, sizeof(text), "F:%6.0fHz", meas->freq_hz);
        } else {
            snprintf(text, sizeof(text), "F:  ---   ");
        }
        ST7735_DrawStringScaled(124, BOT_BAR_Y + 3, text, COLOR_WHITE, COLOR_BAR_BG, 2U);
    }

    /* 第一行右侧: 明确标出当前旋钮转动调什么 */
    if (state->knob_mode == KNOB_MODE_TIMEBASE) {
        knob_tag = "KNOB:Time";
        tag_bg   = COLOR_CYAN;
    } else if (state->knob_mode == KNOB_MODE_VDIV) {
        knob_tag = "KNOB:Vdiv";
        tag_bg   = COLOR_CYAN;
    } else {
        knob_tag = "KNOB:Trig";
        tag_bg   = COLOR_ORANGE;
    }
    ST7735_DrawString(258, BOT_BAR_Y + 7, knob_tag, COLOR_BLACK, tag_bg);

    /* 最底行 (y=230, 1x提示字): 所有按键与旋钮操作图例 */
    ST7735_DrawString(2, BOT_BAR_Y + 25,
                      "SW1:RUN/HOLD SW2:AUTO(Hold:^v) Knob:Adj/Item/Hold:FFT",
                      COLOR_GRAY_TXT, COLOR_BAR_BG);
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

    ST7735_DrawStringScaled(4, 4, "FFT", COLOR_CYAN, COLOR_BAR_BG, 2U);

    if (span_hz >= 1000UL) {
        snprintf(text, sizeof(text), "0-%lukHz ", (unsigned long)(span_hz / 1000UL));
    } else {
        snprintf(text, sizeof(text), "0-%luHz ", (unsigned long)span_hz);
    }
    ST7735_DrawStringScaled(48, 4, text, COLOR_BLACK, COLOR_CYAN, 2U);

    ST7735_DrawStringScaled(174, 4, state->fft_db_scale ? " dB" : "LIN",
                            COLOR_WAVE_YEL, COLOR_BAR_BG, 2U);

    if (state->is_running) {
        ST7735_DrawStringScaled(266, 4, "RUN ", COLOR_GREEN, COLOR_BAR_BG, 2U);
    } else {
        ST7735_DrawStringScaled(266, 4, "HOLD", COLOR_RED, COLOR_BAR_BG, 2U);
    }
}

void ScopeUI_DrawFFTSpectrum(const ScopeFFTResult_t *fft)
{
    uint16_t x, y;
    uint16_t peak_x = 0xFFFF;

    if (!fft) return;

    if (fft->peak_bin >= 1U && fft->peak_bin < SCOPE_FFT_BINS) {
        peak_x = (uint16_t)(((uint32_t)(fft->peak_bin - 1U) * (ST7735_WIDTH - 1U)) / (SCOPE_FFT_BINS - 2U));
    }

    for (x = 0; x < ST7735_WIDTH; x++) {
        uint16_t bin = 1U + (uint16_t)(((uint32_t)x * (SCOPE_FFT_BINS - 2U)) / (ST7735_WIDTH - 1U));
        float mag = fft->mag_norm[bin];
        uint16_t bar_h = (uint16_t)(mag * (float)(WAVE_HEIGHT - 10) + 0.5f);
        uint16_t top_y = (bar_h < WAVE_HEIGHT) ? (uint16_t)(WAVE_HEIGHT - 1U - bar_h) : 0U;

        bool is_vgrid = ((x % GRID_STEP_X) == 0);
        bool is_peak_col = (peak_x != 0xFFFF && (x + 2 >= peak_x && x <= peak_x + 2));

        for (y = 0; y < WAVE_HEIGHT; y++) {
            bool is_hgrid = ((y % GRID_STEP_Y) == 0);

            if (y >= top_y && bar_h > 0U) {
                if (is_peak_col) {
                    g_col_buf[y] = (y <= top_y + 3U) ? COLOR_ORANGE : COLOR_WAVE_YEL;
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

void ScopeUI_DrawFFTBottomBar(const ScopeFFTResult_t *fft, const ScopeState_t *state)
{
    char text[32];

    if (!fft) return;

    if (fft->peak_freq_hz >= 1000.0f) {
        snprintf(text, sizeof(text), "Pk:%5.2fkHz ", fft->peak_freq_hz / 1000.0f);
    } else if (fft->peak_freq_hz >= 1.0f) {
        snprintf(text, sizeof(text), "Pk:%6.0fHz ", fft->peak_freq_hz);
    } else {
        snprintf(text, sizeof(text), "Pk: DC/---  ");
    }
    ST7735_DrawStringScaled(4, BOT_BAR_Y + 3, text, COLOR_WAVE_YEL, COLOR_BAR_BG, 2U);

    snprintf(text, sizeof(text), "A:%.2fV ", fft->peak_amp_v);
    ST7735_DrawStringScaled(156, BOT_BAR_Y + 3, text, COLOR_WHITE, COLOR_BAR_BG, 2U);

    ST7735_DrawString(258, BOT_BAR_Y + 7,
                      state->fft_db_scale ? "MODE: dB " : "KNOB:Span",
                      COLOR_BLACK, COLOR_CYAN);

    ST7735_DrawString(2, BOT_BAR_Y + 25,
                      "SW1:RUN/HOLD SW2:AUTO(Hold:dB) Knob:Span/dB/Hold:SCP ",
                      COLOR_GRAY_TXT, COLOR_BAR_BG);
}
