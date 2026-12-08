#ifndef SCOPE_ADC_H
#define SCOPE_ADC_H

#include <stdint.h>
#include <stdbool.h>
#include "board_config.h"

/* 时基档位定义 (320px 宽 = 10 格, 每格 32 像素点, Fs = 32 / T_div) */
typedef struct {
    const char *label;      /* 屏幕显示标签，例如 "200us" */
    uint32_t    sample_hz;  /* 对应采样率 Fs (Hz) */
} ScopeTimebase_t;

/* 初始化 Timer0A + ADC0 (SS3) + uDMA 采集通道 */
void ScopeADC_Init(void);

/* 设置时基档位索引 (若当前正在采集中会自动重启采集，防止定时器停转卡死) */
void ScopeADC_SetTimebase(uint8_t idx);
uint8_t ScopeADC_GetTimebaseIndex(void);
uint8_t ScopeADC_GetTimebaseCount(void);
const ScopeTimebase_t *ScopeADC_GetTimebaseInfo(uint8_t idx);

/* 启动 / 停止硬件等间隔 DMA 采集 */
void ScopeADC_StartCapture(void);
void ScopeADC_StopCapture(void);

/* 查询一次采集是否完成 */
bool ScopeADC_IsCaptureDone(void);

/* 获取采样缓冲区只读指针 */
const uint16_t *ScopeADC_GetBuffer(void);

/* 兼容旧启动文件的空中断入口 */
void ADC0Seq3_Handler(void);

#endif /* SCOPE_ADC_H */
