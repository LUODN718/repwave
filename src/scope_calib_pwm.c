#include "scope_calib_pwm.h"
#include "board_config.h"
#include <stdio.h>

#include "inc/hw_memmap.h"
#include "driverlib/sysctl.h"
#include "driverlib/gpio.h"
#include "driverlib/pin_map.h"
#include "driverlib/pwm.h"
#include "driverlib/uart.h"

/* PWM 时钟分频: 80MHz / 64 = 1.25 MHz，轻松覆盖 50Hz ~ 50kHz */
#define PWM_CLK_HZ      (SYS_CLK_HZ / 64UL)

void ScopeCalibPWM_Init(uint32_t freq_hz)
{
    SysCtlPWMClockSet(SYSCTL_PWMDIV_64);
    SysCtlPeripheralEnable(CALIB_PWM_PERIPH);
    SysCtlPeripheralEnable(CALIB_GPIO_PERIPH);
    while (!SysCtlPeripheralReady(CALIB_PWM_PERIPH)) {}
    while (!SysCtlPeripheralReady(CALIB_GPIO_PERIPH)) {}

    /* PB4 复用为 M0PWM2 (PWM0 Generator 1, Output A) */
    GPIOPinConfigure(GPIO_PB4_M0PWM2);
    GPIOPinTypePWM(CALIB_GPIO_BASE, CALIB_GPIO_PIN);

    PWMGenConfigure(CALIB_PWM_BASE, PWM_GEN_1, PWM_GEN_MODE_DOWN | PWM_GEN_MODE_NO_SYNC);
    ScopeCalibPWM_SetFreq(freq_hz);

    PWMOutputState(CALIB_PWM_BASE, PWM_OUT_2_BIT, true);
    PWMGenEnable(CALIB_PWM_BASE, PWM_GEN_1);
}

void ScopeCalibPWM_SetFreqDuty(uint32_t freq_hz, uint8_t duty_pct)
{
    uint32_t period;
    uint32_t pulse;
    if (freq_hz < 50UL)    freq_hz = 50UL;
    if (freq_hz > 50000UL) freq_hz = 50000UL;
    if (duty_pct < 5U)     duty_pct = 5U;
    if (duty_pct > 95U)    duty_pct = 95U;

    period = (PWM_CLK_HZ / freq_hz) - 1UL;
    pulse  = ((period + 1UL) * (uint32_t)duty_pct) / 100UL;
    if (pulse < 1UL)       pulse = 1UL;
    if (pulse >= period)   pulse = period - 1UL;

    PWMGenPeriodSet(CALIB_PWM_BASE, PWM_GEN_1, period);
    PWMPulseWidthSet(CALIB_PWM_BASE, PWM_OUT_2, pulse);
}

void ScopeCalibPWM_SetFreq(uint32_t freq_hz)
{
    ScopeCalibPWM_SetFreqDuty(freq_hz, 50U);
}

void ScopeUART_Init(void)
{
    SysCtlPeripheralEnable(SYSCTL_PERIPH_GPIOA);
    SysCtlPeripheralEnable(DBG_UART_PERIPH);
    while (!SysCtlPeripheralReady(SYSCTL_PERIPH_GPIOA)) {}
    while (!SysCtlPeripheralReady(DBG_UART_PERIPH)) {}

    GPIOPinConfigure(GPIO_PA0_U0RX);
    GPIOPinConfigure(GPIO_PA1_U0TX);
    GPIOPinTypeUART(GPIO_PORTA_BASE, GPIO_PIN_0 | GPIO_PIN_1);

    UARTConfigSetExpClk(DBG_UART_BASE, SYS_CLK_HZ, DBG_UART_BAUD,
                        UART_CONFIG_WLEN_8 | UART_CONFIG_STOP_ONE | UART_CONFIG_PAR_NONE);

    /* 上电先打一行提示，便于串口确认 MCU 正常运行 */
    {
        const char *banner = "\r\n=== TM4C123G MiniScope Ready ===\r\n";
        while (*banner) {
            UARTCharPut(DBG_UART_BASE, (unsigned char)(*banner++));
        }
    }
}

static void uart_puts(const char *s)
{
    while (*s) {
        UARTCharPut(DBG_UART_BASE, (unsigned char)(*s++));
    }
}

void ScopeUART_PrintSummary(const ScopeMeasure_t *meas, uint32_t sample_hz)
{
    char line[128];
    if (!meas) return;

    snprintf(line, sizeof(line),
             "Fs=%luHz | Vdc=%.2fV | Vpp=%.2fV | Vmax=%.2fV | Vmin=%.2fV | Freq=%.1fHz | Trig=%d\r\n",
             (unsigned long)sample_hz,
             meas->v_avg, meas->v_pp, meas->v_max, meas->v_min,
             meas->freq_hz, meas->triggered ? 1 : 0);
    uart_puts(line);
}
