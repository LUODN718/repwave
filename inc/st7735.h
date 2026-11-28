#ifndef ST7735_H
#define ST7735_H

#include <stdint.h>
#include <stdbool.h>

/* 1.8寸 ST7735 横屏分辨率 */
#define ST7735_WIDTH    160
#define ST7735_HEIGHT   128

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

/* 初始化 SSI0 与 ST7735 屏幕 (默认 160x128 横屏) */
void ST7735_Init(void);

/* 设置绘图窗口 [x0..x1], [y0..y1] */
void ST7735_SetWindow(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1);

/* 批量写入 RGB565 像素缓冲 (用于零闪烁列刷新) */
void ST7735_PushPixels(const uint16_t *pixels, uint32_t count);

/* 基础图形绘制 */
void ST7735_FillScreen(uint16_t color);
void ST7735_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color);
void ST7735_DrawPixel(uint8_t x, uint8_t y, uint16_t color);
void ST7735_DrawHLine(uint8_t x, uint8_t y, uint8_t w, uint16_t color);

/* 5x7 紧凑 ASCII 字体绘制 (适合 160x128 状态栏显示) */
void ST7735_DrawChar(uint8_t x, uint8_t y, char ch, uint16_t fg, uint16_t bg);
void ST7735_DrawString(uint8_t x, uint8_t y, const char *str, uint16_t fg, uint16_t bg);

#endif /* ST7735_H */
