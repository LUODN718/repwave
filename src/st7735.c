#include "st7735.h"
#include "board_config.h"

#include "inc/hw_memmap.h"
#include "driverlib/sysctl.h"
#include "driverlib/gpio.h"
#include "driverlib/pin_map.h"
#include "driverlib/ssi.h"

/*
 * 不同批次 1.8 寸 ST7735 模组 (绿标/红标/黑标) 可能存在 1~2 像素边框偏移
 * 若点亮后屏幕边缘有花边，微调下面两个偏移值 (常见为 0/0 或 1/2)
 */
#define ST7735_XSTART   1
#define ST7735_YSTART   2

#define CS_LOW()        GPIOPinWrite(LCD_GPIO_BASE, LCD_PIN_CS,  0)
#define CS_HIGH()       GPIOPinWrite(LCD_GPIO_BASE, LCD_PIN_CS,  LCD_PIN_CS)
#define DC_CMD()        GPIOPinWrite(LCD_GPIO_BASE, LCD_PIN_DC,  0)
#define DC_DATA()       GPIOPinWrite(LCD_GPIO_BASE, LCD_PIN_DC,  LCD_PIN_DC)
#define RST_LOW()       GPIOPinWrite(LCD_GPIO_BASE, LCD_PIN_RST, 0)
#define RST_HIGH()      GPIOPinWrite(LCD_GPIO_BASE, LCD_PIN_RST, LCD_PIN_RST)

/* 约 1ms 阻塞延时 (仅初始化用) */
static void delay_ms(uint32_t ms)
{
    SysCtlDelay((SYS_CLK_HZ / 3000UL) * ms);
}

static inline void spi_wait_idle(void)
{
    while (SSIBusy(LCD_SSI_BASE)) {}
}

static inline void spi_write_byte(uint8_t data)
{
    SSIDataPut(LCD_SSI_BASE, data);
}

static void lcd_write_cmd(uint8_t cmd)
{
    spi_wait_idle();
    DC_CMD();
    CS_LOW();
    spi_write_byte(cmd);
    spi_wait_idle();
    CS_HIGH();
}

static void lcd_write_data(uint8_t data)
{
    spi_wait_idle();
    DC_DATA();
    CS_LOW();
    spi_write_byte(data);
    spi_wait_idle();
    CS_HIGH();
}

static void lcd_write_data_buf(const uint8_t *buf, uint32_t len)
{
    uint32_t i;
    spi_wait_idle();
    DC_DATA();
    CS_LOW();
    for (i = 0; i < len; i++) {
        spi_write_byte(buf[i]);
    }
    spi_wait_idle();
    CS_HIGH();
}

void ST7735_Init(void)
{
    /* 1. 开启 GPIOA 和 SSI0 时钟 */
    SysCtlPeripheralEnable(LCD_GPIO_PERIPH);
    SysCtlPeripheralEnable(LCD_SSI_PERIPH);
    while (!SysCtlPeripheralReady(LCD_GPIO_PERIPH)) {}
    while (!SysCtlPeripheralReady(LCD_SSI_PERIPH)) {}

    /* 2. 配置 PA2(SCK), PA5(MOSI) 为 SSI0 功能 */
    GPIOPinConfigure(GPIO_PA2_SSI0CLK);
    GPIOPinConfigure(GPIO_PA5_SSI0TX);
    GPIOPinTypeSSI(LCD_GPIO_BASE, LCD_PIN_SCK | LCD_PIN_MOSI);

    /* 3. 配置 CS(PA3), DC(PA6), RST(PA7) 为普通推挽输出 */
    GPIOPinTypeGPIOOutput(LCD_GPIO_BASE, LCD_PIN_CS | LCD_PIN_DC | LCD_PIN_RST);
    CS_HIGH();
    DC_DATA();
    RST_HIGH();

    /* 4. 配置 SSI0: Motorola SPI Mode 0, 主机模式, 16MHz, 8-bit 数据 */
    SSIDisable(LCD_SSI_BASE);
    SSIConfigSetExpClk(LCD_SSI_BASE, SYS_CLK_HZ, SSI_FRF_MOTO_MODE_0,
                       SSI_MODE_MASTER, LCD_SPI_BITRATE, 8);
    SSIEnable(LCD_SSI_BASE);

    /* 5. 硬件复位 + 软件复位 ST7735 */
    RST_LOW();
    delay_ms(50);
    RST_HIGH();
    delay_ms(120);

    lcd_write_cmd(0x01);    /* SWRESET: 软件复位 */
    delay_ms(150);

    /* 6. ST7735R/S 标准初始化序列 */
    lcd_write_cmd(0x11);    /* SLPOUT: 退出休眠 */
    delay_ms(150);

    /* 帧率控制 (正常模式) */
    {
        static const uint8_t frmctr1[] = { 0x01, 0x2C, 0x2D };
        lcd_write_cmd(0xB1);
        lcd_write_data_buf(frmctr1, sizeof(frmctr1));
    }
    {
        static const uint8_t frmctr2[] = { 0x01, 0x2C, 0x2D };
        lcd_write_cmd(0xB2);
        lcd_write_data_buf(frmctr2, sizeof(frmctr2));
    }
    {
        static const uint8_t frmctr3[] = { 0x01, 0x2C, 0x2D, 0x01, 0x2C, 0x2D };
        lcd_write_cmd(0xB3);
        lcd_write_data_buf(frmctr3, sizeof(frmctr3));
    }

    lcd_write_cmd(0xB4);    /* 反显控制 */
    lcd_write_data(0x07);

    /* 电源控制 */
    {
        static const uint8_t pwctr1[] = { 0xA2, 0x02, 0x84 };
        lcd_write_cmd(0xC0);
        lcd_write_data_buf(pwctr1, sizeof(pwctr1));
    }
    lcd_write_cmd(0xC1);
    lcd_write_data(0xC5);
    {
        static const uint8_t pwctr3[] = { 0x0A, 0x00 };
        lcd_write_cmd(0xC2);
        lcd_write_data_buf(pwctr3, sizeof(pwctr3));
    }
    {
        static const uint8_t pwctr4[] = { 0x8A, 0x2A };
        lcd_write_cmd(0xC3);
        lcd_write_data_buf(pwctr4, sizeof(pwctr4));
    }
    {
        static const uint8_t pwctr5[] = { 0x8A, 0xEE };
        lcd_write_cmd(0xC4);
        lcd_write_data_buf(pwctr5, sizeof(pwctr5));
    }
    lcd_write_cmd(0xC5);    /* VCOM */
    lcd_write_data(0x0E);

    lcd_write_cmd(0x20);    /* INVOFF: 关闭颜色反相 */

    /*
     * MADCTL 扫描方向控制 (横屏 160x128):
     * 0xA0 = MY=1, MX=0, MV=1, RGB顺序
     * 若发现红蓝通道互换 (黄色变青色)，改为 0xA8 (BGR 顺序)；
     * 若画面上下颠倒 180°，改为 0x60 或 0x68。
     */
    lcd_write_cmd(0x36);
    lcd_write_data(0xA0);

    lcd_write_cmd(0x3A);    /* COLMOD: 16-bit RGB565 */
    lcd_write_data(0x05);

    lcd_write_cmd(0x13);    /* NORON: 正常显示模式 */
    delay_ms(10);
    lcd_write_cmd(0x29);    /* DISPON: 开启显示 */
    delay_ms(50);

    ST7735_FillScreen(COLOR_BLACK);
}

void ST7735_SetWindow(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1)
{
    uint8_t col_data[4];
    uint8_t row_data[4];

    col_data[0] = 0x00;
    col_data[1] = (uint8_t)(x0 + ST7735_XSTART);
    col_data[2] = 0x00;
    col_data[3] = (uint8_t)(x1 + ST7735_XSTART);

    row_data[0] = 0x00;
    row_data[1] = (uint8_t)(y0 + ST7735_YSTART);
    row_data[2] = 0x00;
    row_data[3] = (uint8_t)(y1 + ST7735_YSTART);

    lcd_write_cmd(0x2A);    /* CASET */
    lcd_write_data_buf(col_data, 4);

    lcd_write_cmd(0x2B);    /* RASET */
    lcd_write_data_buf(row_data, 4);

    lcd_write_cmd(0x2C);    /* RAMWR */
}

void ST7735_PushPixels(const uint16_t *pixels, uint32_t count)
{
    uint32_t i;
    spi_wait_idle();
    DC_DATA();
    CS_LOW();
    for (i = 0; i < count; i++) {
        uint16_t c = pixels[i];
        spi_write_byte((uint8_t)(c >> 8));
        spi_write_byte((uint8_t)(c & 0xFFU));
    }
    spi_wait_idle();
    CS_HIGH();
}

void ST7735_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color)
{
    uint32_t total;
    uint8_t hi = (uint8_t)(color >> 8);
    uint8_t lo = (uint8_t)(color & 0xFFU);

    if (x >= ST7735_WIDTH || y >= ST7735_HEIGHT || w == 0 || h == 0) {
        return;
    }
    if ((uint16_t)x + w > ST7735_WIDTH)  w = (uint8_t)(ST7735_WIDTH - x);
    if ((uint16_t)y + h > ST7735_HEIGHT) h = (uint8_t)(ST7735_HEIGHT - y);

    ST7735_SetWindow(x, y, (uint8_t)(x + w - 1), (uint8_t)(y + h - 1));
    total = (uint32_t)w * (uint32_t)h;

    spi_wait_idle();
    DC_DATA();
    CS_LOW();
    while (total--) {
        spi_write_byte(hi);
        spi_write_byte(lo);
    }
    spi_wait_idle();
    CS_HIGH();
}

void ST7735_FillScreen(uint16_t color)
{
    ST7735_FillRect(0, 0, ST7735_WIDTH, ST7735_HEIGHT, color);
}

void ST7735_DrawPixel(uint8_t x, uint8_t y, uint16_t color)
{
    if (x >= ST7735_WIDTH || y >= ST7735_HEIGHT) return;
    ST7735_SetWindow(x, y, x, y);
    ST7735_PushPixels(&color, 1);
}

void ST7735_DrawHLine(uint8_t x, uint8_t y, uint8_t w, uint16_t color)
{
    ST7735_FillRect(x, y, w, 1, color);
}

/* =========================================================================
 * 标准 5x7 ASCII 字库 (0x20 ' ' ~ 0x7E '~', 每字符 5 列, LSB 在顶部)
 * ========================================================================= */
static const uint8_t g_font5x7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /*   */ {0x00,0x00,0x5F,0x00,0x00}, /* ! */
    {0x00,0x07,0x00,0x07,0x00}, /* " */ {0x14,0x7F,0x14,0x7F,0x14}, /* # */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* $ */ {0x23,0x13,0x08,0x64,0x62}, /* % */
    {0x36,0x49,0x55,0x22,0x50}, /* & */ {0x00,0x05,0x03,0x00,0x00}, /* ' */
    {0x00,0x1C,0x22,0x41,0x00}, /* ( */ {0x00,0x41,0x22,0x1C,0x00}, /* ) */
    {0x14,0x08,0x3E,0x08,0x14}, /* * */ {0x08,0x08,0x3E,0x08,0x08}, /* + */
    {0x00,0x50,0x30,0x00,0x00}, /* , */ {0x08,0x08,0x08,0x08,0x08}, /* - */
    {0x00,0x60,0x60,0x00,0x00}, /* . */ {0x20,0x10,0x08,0x04,0x02}, /* / */
    {0x3E,0x51,0x49,0x45,0x3E}, /* 0 */ {0x00,0x42,0x7F,0x40,0x00}, /* 1 */
    {0x42,0x61,0x51,0x49,0x46}, /* 2 */ {0x21,0x41,0x45,0x4B,0x31}, /* 3 */
    {0x18,0x14,0x12,0x7F,0x10}, /* 4 */ {0x27,0x45,0x45,0x45,0x39}, /* 5 */
    {0x3C,0x4A,0x49,0x49,0x30}, /* 6 */ {0x01,0x71,0x09,0x05,0x03}, /* 7 */
    {0x36,0x49,0x49,0x49,0x36}, /* 8 */ {0x06,0x49,0x49,0x29,0x1E}, /* 9 */
    {0x00,0x36,0x36,0x00,0x00}, /* : */ {0x00,0x56,0x36,0x00,0x00}, /* ; */
    {0x08,0x14,0x22,0x41,0x00}, /* < */ {0x14,0x14,0x14,0x14,0x14}, /* = */
    {0x00,0x41,0x22,0x14,0x08}, /* > */ {0x02,0x01,0x51,0x09,0x06}, /* ? */
    {0x32,0x49,0x79,0x41,0x3E}, /* @ */ {0x7E,0x11,0x11,0x11,0x7E}, /* A */
    {0x7F,0x49,0x49,0x49,0x36}, /* B */ {0x3E,0x41,0x41,0x41,0x22}, /* C */
    {0x7F,0x41,0x41,0x22,0x1C}, /* D */ {0x7F,0x49,0x49,0x49,0x41}, /* E */
    {0x7F,0x09,0x09,0x09,0x01}, /* F */ {0x3E,0x41,0x49,0x49,0x7A}, /* G */
    {0x7F,0x08,0x08,0x08,0x7F}, /* H */ {0x00,0x41,0x7F,0x41,0x00}, /* I */
    {0x20,0x40,0x41,0x3F,0x01}, /* J */ {0x7F,0x08,0x14,0x22,0x41}, /* K */
    {0x7F,0x40,0x40,0x40,0x40}, /* L */ {0x7F,0x02,0x0C,0x02,0x7F}, /* M */
    {0x7F,0x04,0x08,0x10,0x7F}, /* N */ {0x3E,0x41,0x41,0x41,0x3E}, /* O */
    {0x7F,0x09,0x09,0x09,0x06}, /* P */ {0x3E,0x41,0x51,0x21,0x5E}, /* Q */
    {0x7F,0x09,0x19,0x29,0x46}, /* R */ {0x46,0x49,0x49,0x49,0x31}, /* S */
    {0x01,0x01,0x7F,0x01,0x01}, /* T */ {0x3F,0x40,0x40,0x40,0x3F}, /* U */
    {0x1F,0x20,0x40,0x20,0x1F}, /* V */ {0x3F,0x40,0x38,0x40,0x3F}, /* W */
    {0x63,0x14,0x08,0x14,0x63}, /* X */ {0x07,0x08,0x70,0x08,0x07}, /* Y */
    {0x61,0x51,0x49,0x45,0x43}, /* Z */ {0x00,0x7F,0x41,0x41,0x00}, /* [ */
    {0x02,0x04,0x08,0x10,0x20}, /* \ */ {0x00,0x41,0x41,0x7F,0x00}, /* ] */
    {0x04,0x02,0x01,0x02,0x04}, /* ^ */ {0x40,0x40,0x40,0x40,0x40}, /* _ */
    {0x00,0x01,0x02,0x04,0x00}, /* ` */ {0x20,0x54,0x54,0x54,0x78}, /* a */
    {0x7F,0x48,0x44,0x44,0x38}, /* b */ {0x38,0x44,0x44,0x44,0x20}, /* c */
    {0x38,0x44,0x44,0x48,0x7F}, /* d */ {0x38,0x54,0x54,0x54,0x18}, /* e */
    {0x08,0x7E,0x09,0x01,0x02}, /* f */ {0x0C,0x52,0x52,0x52,0x3E}, /* g */
    {0x7F,0x08,0x04,0x04,0x78}, /* h */ {0x00,0x44,0x7D,0x40,0x00}, /* i */
    {0x20,0x40,0x44,0x3D,0x00}, /* j */ {0x7F,0x10,0x28,0x44,0x00}, /* k */
    {0x00,0x41,0x7F,0x40,0x00}, /* l */ {0x7C,0x04,0x18,0x04,0x78}, /* m */
    {0x7C,0x08,0x04,0x04,0x78}, /* n */ {0x38,0x44,0x44,0x44,0x38}, /* o */
    {0x7C,0x14,0x14,0x14,0x08}, /* p */ {0x08,0x14,0x14,0x18,0x7C}, /* q */
    {0x7C,0x08,0x04,0x04,0x08}, /* r */ {0x48,0x54,0x54,0x54,0x20}, /* s */
    {0x04,0x3F,0x44,0x40,0x20}, /* t */ {0x3C,0x40,0x40,0x20,0x7C}, /* u */
    {0x1C,0x20,0x40,0x20,0x1C}, /* v */ {0x3C,0x40,0x30,0x40,0x3C}, /* w */
    {0x44,0x28,0x10,0x28,0x44}, /* x */ {0x0C,0x50,0x50,0x50,0x3C}, /* y */
    {0x44,0x64,0x54,0x4C,0x44}, /* z */ {0x00,0x08,0x36,0x41,0x00}, /* { */
    {0x00,0x00,0x7F,0x00,0x00}, /* | */ {0x00,0x41,0x36,0x08,0x00}, /* } */
    {0x10,0x08,0x08,0x10,0x08}  /* ~ */
};

void ST7735_DrawChar(uint8_t x, uint8_t y, char ch, uint16_t fg, uint16_t bg)
{
    uint16_t buf[6 * 8];
    uint8_t row, col;

    if (x + 6 > ST7735_WIDTH || y + 8 > ST7735_HEIGHT) return;
    if (ch < 0x20 || ch > 0x7E) ch = '?';

    const uint8_t *glyph = g_font5x7[(uint8_t)(ch - 0x20)];

    for (row = 0; row < 8; row++) {
        for (col = 0; col < 6; col++) {
            bool on = (col < 5 && row < 7) && ((glyph[col] >> row) & 0x01U);
            buf[row * 6 + col] = on ? fg : bg;
        }
    }

    ST7735_SetWindow(x, y, (uint8_t)(x + 5), (uint8_t)(y + 7));
    ST7735_PushPixels(buf, 6 * 8);
}

void ST7735_DrawString(uint8_t x, uint8_t y, const char *str, uint16_t fg, uint16_t bg)
{
    while (*str && (uint16_t)x + 6 <= ST7735_WIDTH) {
        ST7735_DrawChar(x, y, *str++, fg, bg);
        x = (uint8_t)(x + 6);
    }
}
