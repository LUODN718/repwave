#ifndef SCOPE_ADC_H
#define SCOPE_ADC_H

#include <stdint.h>
#include <stdbool.h>
#include "board_config.h"

/* 时基档位定义 (横屏 160px = 8 格, 每格 20 像素点) */
typedef struct {
    const char *label;      /* 屏幕显示标签，例如 "200 us/div" */
    uint32_t    sample_hz;  /* 对应采样率 Fs = 20 / T_div */
} ScopeTimebase_t;

/* 初始化 Timer0A + ADC0 (SS3) + uDMA 采集通道 */
void ScopeADC_Init(void);

/* 设置时基档位索引 (0 ~ ScopeADC_GetTimebaseCount()-1) */
void ScopeADC_SetTimebase(uint8_t idx);
uint8_t ScopeADC_GetTimebaseIndex(void);
uint8_t ScopeADC_GetTimebaseCount(void);
const ScopeTimebase_t *ScopeADC_GetTimebaseInfo(uint8_t idx);

/* 启动一次 SCOPE_BUF_LEN 点数的等间隔 DMA 采集 */
void ScopeADC_StartCapture(void);

/* 查询一次采集是否完成 */
bool ScopeADC_IsCaptureDone(void);

/* 获取采样缓冲区只读指针 */
const uint16_t *ScopeADC_GetBuffer(void);

/* ADC0 SS3 中断服务函数 (需在 startup_rvmdk.S 中映射到 ADC0Seq3_Handler) */
void ADC0Seq3_Handler(void);

#endif /* SCOPE_ADC_H */
