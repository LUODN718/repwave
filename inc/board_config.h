#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#include <stdint.h>
#include <stdbool.h>

/* =========================================================================
 * 系统主频与采样配置 (TM4C123GH6PM @ 80 MHz)
 * ========================================================================= */
#define SYS_CLK_HZ              80000000UL
#define ADC_VREF_VOLTS          3.30f       /* 参考电压 3.3V */
#define ADC_MAX_COUNT           4095.0f     /* 12-bit ADC 满量程 */
#define SCOPE_BUF_LEN           512         /* 单次 DMA 采样点数 (<= 1024) */
#define SCOPE_VIEW_WIDTH        160         /* 横屏宽度 (像素) */

/* =========================================================================
 * 1. 模拟输入 (CH1 INPUT BNC -> 0~3.3V 保护前端 -> PE3)
 * ========================================================================= */
#define SCOPE_ADC_PERIPH        SYSCTL_PERIPH_ADC0
#define SCOPE_ADC_BASE          ADC0_BASE
#define SCOPE_ADC_GPIO_PERIPH   SYSCTL_PERIPH_GPIOE
#define SCOPE_ADC_GPIO_BASE     GPIO_PORTE_BASE
#define SCOPE_ADC_GPIO_PIN      GPIO_PIN_3      /* PE3 = AIN0 */
#define SCOPE_ADC_CHANNEL       ADC_CTL_CH0

/* =========================================================================
 * 2. 1.8寸 ST7735 TFT LCD (160x128 横屏, 使用 SSI0 硬件 SPI)
 *    PA2 -> SCK (SCL)
 *    PA5 -> MOSI (SDA)
 *    PA3 -> CS  (软件控制)
 *    PA6 -> DC  (A0 / RS)
 *    PA7 -> RST (RES)
 *    BL  -> 接 3.3V (或经限流电阻接高电平)
 * ========================================================================= */
#define LCD_SSI_PERIPH          SYSCTL_PERIPH_SSI0
#define LCD_SSI_BASE            SSI0_BASE
#define LCD_SPI_BITRATE         16000000UL      /* 16 MHz 高速刷屏 */

#define LCD_GPIO_PERIPH         SYSCTL_PERIPH_GPIOA
#define LCD_GPIO_BASE           GPIO_PORTA_BASE
#define LCD_PIN_SCK             GPIO_PIN_2
#define LCD_PIN_CS              GPIO_PIN_3
#define LCD_PIN_MOSI            GPIO_PIN_5
#define LCD_PIN_DC              GPIO_PIN_6
#define LCD_PIN_RST             GPIO_PIN_7

/* =========================================================================
 * 3. 面板 4 个功能按键 (对应外壳右下角 MENU / RUN / CH / AUTO)
 *    使用 PC4 ~ PC7 (避开 PC0~PC3 JTAG 调试脚!)
 *    按下接地 (低电平有效，MCU 内部使能上拉)
 * ========================================================================= */
#define KEY_GPIO_PERIPH         SYSCTL_PERIPH_GPIOC
#define KEY_GPIO_BASE           GPIO_PORTC_BASE
#define KEY_PIN_MENU            GPIO_PIN_4      /* 切换旋钮模式: 时基 / 垂直档位 / 触发电平 */
#define KEY_PIN_RUN             GPIO_PIN_5      /* RUN / HOLD 运行暂停切换 */
#define KEY_PIN_CH              GPIO_PIN_6      /* 触发沿切换 / 扩展通道 */
#define KEY_PIN_AUTO            GPIO_PIN_7      /* 一键 AUTO 自动匹配时基与触发电平 */
#define KEY_ALL_PINS            (KEY_PIN_MENU | KEY_PIN_RUN | KEY_PIN_CH | KEY_PIN_AUTO)

/* =========================================================================
 * 4. 面板 EC11 旋转编码器 (对应外壳右上角旋钮)
 *    注意: LaunchPad 板上 R9/R10 将 PD0-PB6、PD1-PB7 短接，
 *          因此本工程明确禁用 PB6/PB7，使其保持默认高阻态！
 * ========================================================================= */
#define ENC_GPIO_PERIPH         SYSCTL_PERIPH_GPIOD
#define ENC_GPIO_BASE           GPIO_PORTD_BASE
#define ENC_PIN_A               GPIO_PIN_0
#define ENC_PIN_B               GPIO_PIN_1
#define ENC_PIN_SW              GPIO_PIN_2      /* 旋钮按压键 */
#define ENC_ALL_PINS            (ENC_PIN_A | ENC_PIN_B | ENC_PIN_SW)

/* =========================================================================
 * 5. 状态指示 LED (对应外壳右上角绿灯 + 板载 RGB LED)
 * ========================================================================= */
#define LED_GPIO_PERIPH         SYSCTL_PERIPH_GPIOF
#define LED_GPIO_BASE           GPIO_PORTF_BASE
#define LED_PIN_RED             GPIO_PIN_1      /* HOLD 状态指示 */
#define LED_PIN_BLUE            GPIO_PIN_2      /* 触发捕获闪烁 */
#define LED_PIN_GREEN           GPIO_PIN_3      /* RUN 状态绿灯 (可并联引出到面板) */

/* =========================================================================
 * 6. 内置自检校准方波 (PWM0 M0PWM2 -> PB4, 1.000 kHz / 50% 占空比 / 3.3V)
 *    可引出到外壳侧面 GPIO 扩展口，接回 CH1 BNC 即可自检
 * ========================================================================= */
#define CALIB_PWM_PERIPH        SYSCTL_PERIPH_PWM0
#define CALIB_PWM_BASE          PWM0_BASE
#define CALIB_GPIO_PERIPH       SYSCTL_PERIPH_GPIOB
#define CALIB_GPIO_BASE         GPIO_PORTB_BASE
#define CALIB_GPIO_PIN          GPIO_PIN_4      /* PB4 = M0PWM2 */
#define CALIB_DEFAULT_FREQ_HZ   1000UL

/* =========================================================================
 * 7. UART0 调试与上位机通信 (PA0=RX, PA1=TX, 板载 Debug USB + 侧面 UART 口)
 * ========================================================================= */
#define DBG_UART_PERIPH         SYSCTL_PERIPH_UART0
#define DBG_UART_BASE           UART0_BASE
#define DBG_UART_BAUD           115200UL

#endif /* BOARD_CONFIG_H */
