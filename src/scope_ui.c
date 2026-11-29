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

/* 单列像素缓冲: 仅占用 96 * 2 = 192 字节 RAM，实现零闪烁刷波形 */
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

void ScopeUI_DrawTopBar(const ScopeState_t *state)
{
    char text[24];
    const ScopeTimebase_t *tb = ScopeADC_GetTimebaseInfo(state->timebase_idx);
    float vdiv = ScopeUI_GetVdivVolts(state->vdiv_idx);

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
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;
    int32_t row = (WAVE_HEIGHT - 1) - (int32_t)(norm * (float)(WAVE_HEIGHT - 1) + 0.5f);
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
        /* 1. 用网格与底色填充本列 */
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

        /* 2. 在最右侧 4 列绘制触发电平橙色参考标记 (调节触发电平时画全屏虚线) */
        if (x >= (ST7735_WIDTH - 4) ||
            (state->knob_mode == KNOB_MODE_TRIG_LEVEL && ((x & 3U) == 0))) {
            g_col_buf[trig_row] = COLOR_ORANGE;
        }

        /* 3. 计算当前采样点高度，并与上一列竖直插值相连，避免陡峭边沿断线 */
        float volts = (float)(raw_buf[trig_index + x] & 0x0FFFU) *
                      (ADC_VREF_VOLTS / ADC_MAX_COUNT);
        uint8_t curr_row = volts_to_wave_row(volts, full_scale_v);

        if (x == 0) {
            prev_row = curr_row;
        }

        uint8_t y_min = (curr_row < prev_row) ? curr_row : prev_row;
        uint8_t y_max = (curr_row > prev_row) ? curr_row : prev_row;
        for (y = y_min; y <= y_max; y++) {
            g_col_buf[y] = COLOR_WAVE_YEL;
        }
        prev_row = curr_row;

        /* 4. 一次性把本列 96 像素推送到 ST7735 (覆盖旧图，零闪烁) */
        ST7735_SetWindow(x, WAVE_Y_TOP, x, WAVE_Y_BOT);
        ST7735_PushPixels(g_col_buf, WAVE_HEIGHT);
    }
}

void ScopeUI_DrawBottomBar(const ScopeMeasure_t *meas, const ScopeState_t *state)
{
    char text[28];

    /* 直流信号 (如干电池 / 稳压电源) 自动切为直观的 Vdc 显示，交流信号显示 Vpp + Freq */
    if (meas->freq_hz < 1.0f && meas->v_pp < 0.15f) {
        snprintf(text, sizeof(text), "Vdc %.2fV ", meas->v_avg);
        ST7735_DrawString(2, BOT_BAR_Y + 4, text, COLOR_WAVE_YEL, COLOR_BAR_BG);

        snprintf(text, sizeof(text), "Vpp %.2fV", meas->v_pp);
        ST7735_DrawString(66, BOT_BAR_Y + 4, text, COLOR_WHITE, COLOR_BAR_BG);
    } else {
        snprintf(text, sizeof(text), "Vpp %.2fV ", meas->v_pp);
        ST7735_DrawString(2, BOT_BAR_Y + 4, text, COLOR_WHITE, COLOR_BAR_BG);

        if (meas->freq_hz >= 1000.0f) {
            snprintf(text, sizeof(text), "F:%.2fkHz", meas->freq_hz / 1000.0f);
        } else if (meas->freq_hz >= 1.0f) {
            snprintf(text, sizeof(text), "F:%5.0fHz", meas->freq_hz);
        } else {
            snprintf(text, sizeof(text), "F:  ---  ");
        }
        ST7735_DrawString(66, BOT_BAR_Y + 4, text, COLOR_WHITE, COLOR_BAR_BG);
    }

    /* 最右: 触发沿 + 触发电平焦点提示 */
    snprintf(text, sizeof(text), "%c", (state->trig_edge == TRIG_RISING) ? '^' : 'v');
    ST7735_DrawString(150, BOT_BAR_Y + 4, text,
                      (state->knob_mode == KNOB_MODE_TRIG_LEVEL) ? COLOR_BLACK : COLOR_ORANGE,
                      (state->knob_mode == KNOB_MODE_TRIG_LEVEL) ? COLOR_ORANGE : COLOR_BAR_BG);
}
