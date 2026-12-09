#ifndef SCOPE_CALIB_PWM_H
#define SCOPE_CALIB_PWM_H

#include <stdint.h>
#include "scope_dsp.h"

/* 初始化 PB4 (M0PWM2) 输出标准 0~3.3V 自检方波 */
void ScopeCalibPWM_Init(uint32_t freq_hz);

/* 修改自检方波频率与占空比 (50Hz~50kHz, 5%~95%) */
void ScopeCalibPWM_SetFreqDuty(uint32_t freq_hz, uint8_t duty_pct);

/* 修改自检方波频率 (例如 500Hz / 1kHz / 5kHz / 10kHz) */
void ScopeCalibPWM_SetFreq(uint32_t freq_hz);

/* 初始化 UART0 (115200 bps) 用于上位机串口波形调试与参数打印 */
void ScopeUART_Init(void);

/* 打印当前测量摘要 (兼容串口助手查看) */
void ScopeUART_PrintSummary(const ScopeMeasure_t *meas, uint32_t sample_hz);

#endif /* SCOPE_CALIB_PWM_H */
