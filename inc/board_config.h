#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#include <stdint.h>
#include <stdbool.h>

/* =========================================================================
 * 屏幕型号一键切换 (取消需要的那一行注释即可):
 *   LCD_MODEL_18_ST7735 : 1.8寸 ST7735 (160x128 横屏) <-- 当前测试版默认
 *   LCD_MODEL_28_ST7789 : 2.8寸 ST7789 (320x240 横屏)
 * ========================================================================= */
/* #define LCD_MODEL_18_ST7735 */
#define LCD_MODEL_28_ST7789

/* =========================================================================
 * 系统主频与采样配置 (TM4C123GH6PM @ 80 MHz)
 * ========================================================================= */
#define SYS_CLK_HZ              80000000UL
#define ADC_VREF_VOLTS          3.30f       /* 参考电压 3.3V */
#define ADC_MAX_COUNT           4095.0f     /* 12-bit ADC 满量程 */
#define SCOPE_BUF_LEN           1024        /* 单次 DMA 采样点数 (<= 1024，适配 320px 宽屏) */
#ifdef LCD_MODEL_28_ST7789
#define SCOPE_VIEW_WIDTH        320         /* 2.8寸横屏宽度 */
#else
#define SCOPE_VIEW_WIDTH        160         /* 1.8寸横屏宽度 */
#endif

/* =========================================================================
 * 1. 模拟输入 (待测电压 0~3.3V -> PE3)
 * ========================================================================= */
#define SCOPE_ADC_PERIPH        SYSCTL_PERIPH_ADC0
#define SCOPE_ADC_BASE          ADC0_BASE
#define SCOPE_ADC_GPIO_PERIPH   SYSCTL_PERIPH_GPIOE
#define SCOPE_ADC_GPIO_BASE     GPIO_PORTE_BASE
#define SCOPE_ADC_GPIO_PIN      GPIO_PIN_3      /* PE3 = AIN0 */
#define SCOPE_ADC_CHANNEL       ADC_CTL_CH0

/* =========================================================================
 * 2. 2.8寸 ST7789 TFT LCD (320x240 横屏, 使用 SSI0 硬件 SPI)
 *    PA2 -> SCK (SCL)
 *    PA5 -> MOSI (SDA)
 *    PA3 -> CS  (软件控制)
 *    PA6 -> DC  (A0 / RS)
 *    PA7 -> RST (RES)
 *    BL  -> 接 +3.3V
 * ========================================================================= */
#define LCD_SSI_PERIPH          SYSCTL_PERIPH_SSI0
#define LCD_SSI_BASE            SSI0_BASE
#ifdef LCD_MODEL_28_ST7789
#define LCD_SPI_BITRATE         12000000UL      /* 2.8寸 ST7789 12 MHz */
#else
#define LCD_SPI_BITRATE         8000000UL       /* 1.8寸 ST7735 8 MHz 稳健刷屏 */
#endif

#define LCD_GPIO_PERIPH         SYSCTL_PERIPH_GPIOA
#define LCD_GPIO_BASE           GPIO_PORTA_BASE
#define LCD_PIN_SCK             GPIO_PIN_2
#define LCD_PIN_CS              GPIO_PIN_3
#define LCD_PIN_MOSI            GPIO_PIN_5
#define LCD_PIN_DC              GPIO_PIN_6
#define LCD_PIN_RST             GPIO_PIN_7

/* =========================================================================
 * 3. 板载双按键 (LaunchPad 自带 SW1 / SW2, 低电平有效, 内部上拉)
 *    SW1 (PF4): 按下即切换 RUN / HOLD (无长按，反应极快且不误触)
 *    SW2 (PF0): 短按 = 一键 AUTO; 长按(0.7s) = 切换触发沿(示波器) / 刻度(FFT)
 *    注意: PF0 默认被 NMI 锁定，初始化代码中已自动解锁
 * ========================================================================= */
#define KEY_GPIO_PERIPH         SYSCTL_PERIPH_GPIOF
#define KEY_GPIO_BASE           GPIO_PORTF_BASE
#define KEY_PIN_SW1             GPIO_PIN_4      /* 板载 SW1 (左键) */
#define KEY_PIN_SW2             GPIO_PIN_0      /* 板载 SW2 (右键, 需解锁) */
#define KEY_ALL_PINS            (KEY_PIN_SW1 | KEY_PIN_SW2)

/* =========================================================================
 * 4. EC11 旋钮编码器模块 (3P: A / C(GND) / B; 2P: VCC / GND; 20脉冲/圈)
 *    VCC -> +3.3V (建议与 1.8 寸屏共用面包板 3.3V 排)
 *    GND -> GND   (建议与 1.8 寸屏共用面包板 GND 排)
 *    A   -> PE1 (纯 GPIO，避开 PB0/PB1 USB 引脚，硬件双边沿中断解码)
 *    B   -> PE2 (纯 GPIO，硬件双边沿中断解码)
 *    C   -> PE4 (若仍插在 PE4，自动推挽输出低电平 0V 当公共端 GND)
 * ========================================================================= */
#define ENC_GPIO_PERIPH         SYSCTL_PERIPH_GPIOE
#define ENC_GPIO_BASE           GPIO_PORTE_BASE
#define ENC_GPIO_INT            INT_GPIOE
#define ENC_PIN_A               GPIO_PIN_1      /* PE1 -> 旋钮 A */
#define ENC_PIN_B               GPIO_PIN_2      /* PE2 -> 旋钮 B */
#define ENC_AB_PINS             (ENC_PIN_A | ENC_PIN_B)

#define ENC_SW_GPIO_PERIPH      SYSCTL_PERIPH_GPIOE
#define ENC_SW_GPIO_BASE        GPIO_PORTE_BASE
#define ENC_PIN_C               GPIO_PIN_4      /* PE4 -> 旋钮 C/COM 公共端，输出低 */
#define ENC_STEPS_PER_DETENT    4               /* 20 脉冲/圈 (图3): 每卡位 4 边沿 */

/* =========================================================================
 * 5. 状态指示 LED (板载 RGB LED, PF3 绿灯可并联引出至外壳)
 * ========================================================================= */
#define LED_GPIO_PERIPH         SYSCTL_PERIPH_GPIOF
#define LED_GPIO_BASE           GPIO_PORTF_BASE
#define LED_PIN_RED             GPIO_PIN_1      /* HOLD 状态红灯 */
#define LED_PIN_BLUE            GPIO_PIN_2      /* 触发捕获蓝灯 */
#define LED_PIN_GREEN           GPIO_PIN_3      /* RUN 状态绿灯 */

/* =========================================================================
 * 6. 内置自检校准方波 (PWM0 M0PWM2 -> PB4, 1.000 kHz / 50% 占空比 / 3.3V)
 * ========================================================================= */
#define CALIB_PWM_PERIPH        SYSCTL_PERIPH_PWM0
#define CALIB_PWM_BASE          PWM0_BASE
#define CALIB_GPIO_PERIPH       SYSCTL_PERIPH_GPIOB
#define CALIB_GPIO_BASE         GPIO_PORTB_BASE
#define CALIB_GPIO_PIN          GPIO_PIN_4      /* PB4 = M0PWM2 */
#define CALIB_DEFAULT_FREQ_HZ   1000UL

/* =========================================================================
 * 7. UART0 调试与上位机通信 (PA0=RX, PA1=TX, 板载 Debug USB 虚拟串口)
 * ========================================================================= */
#define DBG_UART_PERIPH         SYSCTL_PERIPH_UART0
#define DBG_UART_BASE           UART0_BASE
#define DBG_UART_BAUD           115200UL

#endif /* BOARD_CONFIG_H */
