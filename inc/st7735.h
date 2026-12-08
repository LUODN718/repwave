#ifndef ST7735_H
#define ST7735_H

#include <stdint.h>
#include <stdbool.h>

#include "board_config.h"

/* 自动根据 board_config.h 中选择的屏幕型号设定分辨率 */
#ifdef LCD_MODEL_28_ST7789
#define ST7735_WIDTH    320
#define ST7735_HEIGHT   240
#else
#define ST7735_WIDTH    160
#define ST7735_HEIGHT   128
#endif

/* 常用 RGB565 颜色定义 */
#define COLOR_BLACK     0x0000
#define COLOR_WHITE     0xFFFF
#define COLOR_DARK_BG   0x0841  /* 深蓝灰示波器底色 */
#define COLOR_BAR_BG    0x10A2  /* 顶/底状态栏深灰背景 */
#define COLOR_GRID      0x3186  /* 暗灰网格线 */
#define COLOR_AXIS      0x528A  /* 中心坐标轴 */
#define COLOR_WAVE_YEL  0xFFE0  /* 经典黄色 CH1 波形 */
#define COLOR_CYAN      0x07FF  /* 高亮青色 */
#define COLOR_GREEN     0x07E0  /* RUN 绿字 */
#define COLOR_RED       0xF800  /* HOLD 红字 */
#define COLOR_ORANGE    0xFD20  /* 触发电平标记 */
#define COLOR_GRAY_TXT  0xBDF7  /* 底部提示浅灰字 */

/* 初始化 SSI0 与 ST7789 屏幕 (默认 320x240 横屏) */
void ST7735_Init(void);

/* 设置绘图窗口 [x0..x1], [y0..y1] */
void ST7735_SetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);

/* 批量写入 RGB565 像素缓冲 (用于零闪烁列刷新) */
void ST7735_PushPixels(const uint16_t *pixels, uint32_t count);

/* 基础图形绘制 */
void ST7735_FillScreen(uint16_t color);
void ST7735_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void ST7735_DrawPixel(uint16_t x, uint16_t y, uint16_t color);
void ST7735_DrawHLine(uint16_t x, uint16_t y, uint16_t w, uint16_t color);

/* ASCII 字体绘制: 1x (6x8) 与 2x (12x16 清晰大字) */
void ST7735_DrawChar(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg);
void ST7735_DrawString(uint16_t x, uint16_t y, const char *str, uint16_t fg, uint16_t bg);
void ST7735_DrawCharScaled(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg, uint8_t scale);
void ST7735_DrawStringScaled(uint16_t x, uint16_t y, const char *str, uint16_t fg, uint16_t bg, uint8_t scale);

#endif /* ST7735_H */
