#ifndef SCOPE_FFT_H
#define SCOPE_FFT_H

#include <stdint.h>
#include <stdbool.h>

#define SCOPE_FFT_SIZE      256     /* 256 点实数 FFT (2的幂次) */
#define SCOPE_FFT_BINS      128     /* 有效单边频点数 (DC ~ Fs/2) */

typedef struct {
    float    mag_norm[SCOPE_FFT_BINS];  /* 归一化柱高 [0.0 ~ 1.0], 供屏幕直接绘制 */
    uint16_t peak_bin;                  /* 主峰所在 bin 索引 (1 ~ 126) */
    float    peak_freq_hz;              /* 经抛物线插值精估后的主峰频率 (Hz) */
    float    peak_amp_v;                /* 主峰单边幅值估算 (V) */
    float    span_hz;                   /* 当前频谱显示满量程 Fs / 2 (Hz) */
} ScopeFFTResult_t;

/*
 * 对原始 ADC 采样数组前 256 点执行去直流 + 汉宁窗 + 256 点 FFT
 * raw_buf   : ADC 原始 12-bit 数组 (长度 >= 256)
 * sample_hz : 当前采样率 Fs (Hz)
 * db_scale  : false = 线性幅值刻度 (LIN), true = 对数分贝刻度 (dB, 动态范围 50dB)
 * out       : 输出归一化频谱与主峰信息
 */
void ScopeFFT_Compute(const uint16_t *raw_buf,
                      uint32_t sample_hz,
                      bool db_scale,
                      ScopeFFTResult_t *out);

/*
 * FFT 模式下的 AUTO 推荐时基:
 * 目标让主峰落在屏幕左侧 ~1/8 处 (Span ≈ 8 * f0)，以便完整观测基波至 7 次谐波
 */
uint8_t ScopeFFT_SuggestTimebase(float peak_freq_hz);

#endif /* SCOPE_FFT_H */
