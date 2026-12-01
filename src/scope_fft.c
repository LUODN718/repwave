#include "scope_fft.h"
#include "scope_adc.h"
#include "board_config.h"
#include <math.h>

#ifndef FFT_PI
#define FFT_PI  3.14159265358979323846f
#endif

/* FFT 工作缓冲 (共 2.5 KB SRAM，完全适配 TM4C123G 32KB RAM) */
static float g_fft_re[SCOPE_FFT_SIZE];
static float g_fft_im[SCOPE_FFT_SIZE];
static float g_fft_amp[SCOPE_FFT_BINS];

/* 预计算汉宁窗系数表，首次调用时初始化一次，加快后续每帧速度 */
static float g_hann_win[SCOPE_FFT_SIZE];
static bool  g_win_ready = false;

static void init_hann_window(void)
{
    uint16_t n;
    for (n = 0; n < SCOPE_FFT_SIZE; n++) {
        g_hann_win[n] = 0.5f * (1.0f - cosf((2.0f * FFT_PI * (float)n) / (float)(SCOPE_FFT_SIZE - 1U)));
    }
    g_win_ready = true;
}

/* 原地基-2 Cooley-Tukey 迭代 FFT (N = SCOPE_FFT_SIZE = 256) */
static void fft_radix2_inplace(float *re, float *im, uint16_t n)
{
    uint16_t i, j, k, len, half;

    /* 1. 位反转重排 */
    j = 0;
    for (i = 0; i < n; i++) {
        if (i < j) {
            float tr = re[i]; re[i] = re[j]; re[j] = tr;
            float ti = im[i]; im[i] = im[j]; im[j] = ti;
        }
        k = n >> 1;
        while (k > 0U && j >= k) {
            j -= k;
            k >>= 1;
        }
        j += k;
    }

    /* 2. 蝶形运算 */
    for (len = 2U; len <= n; len <<= 1) {
        float ang   = -2.0f * FFT_PI / (float)len;
        float wlen_r = cosf(ang);
        float wlen_i = sinf(ang);
        half = len >> 1;

        for (i = 0; i < n; i += len) {
            float wr = 1.0f;
            float wi = 0.0f;
            for (j = 0; j < half; j++) {
                uint16_t u = i + j;
                uint16_t v = u + half;

                float vr = re[v] * wr - im[v] * wi;
                float vi = re[v] * wi + im[v] * wr;

                re[v] = re[u] - vr;
                im[v] = im[u] - vi;
                re[u] = re[u] + vr;
                im[u] = im[u] + vi;

                /* 旋转因子递推 */
                float next_wr = wr * wlen_r - wi * wlen_i;
                wi = wr * wlen_i + wi * wlen_r;
                wr = next_wr;
            }
        }
    }
}

void ScopeFFT_Compute(const uint16_t *raw_buf,
                      uint32_t sample_hz,
                      bool db_scale,
                      ScopeFFTResult_t *out)
{
    uint16_t i;
    float mean_v = 0.0f;
    float max_amp = 0.0f;
    uint16_t peak_bin = 0;

    if (!raw_buf || !out) {
        return;
    }
    if (!g_win_ready) {
        init_hann_window();
    }

    /* 1. 转换为电压并计算直流均值 (用于去直流，防止 0Hz 直流分量淹没交流谐波) */
    for (i = 0; i < SCOPE_FFT_SIZE; i++) {
        float v = (float)(raw_buf[i] & 0x0FFFU) * (ADC_VREF_VOLTS / ADC_MAX_COUNT);
        g_fft_re[i] = v;
        mean_v += v;
    }
    mean_v /= (float)SCOPE_FFT_SIZE;

    /* 2. 去直流 + 加汉宁窗 + 虚部清零 */
    for (i = 0; i < SCOPE_FFT_SIZE; i++) {
        g_fft_re[i] = (g_fft_re[i] - mean_v) * g_hann_win[i];
        g_fft_im[i] = 0.0f;
    }

    /* 3. 执行 256 点复数 FFT */
    fft_radix2_inplace(g_fft_re, g_fft_im, SCOPE_FFT_SIZE);

    /*
     * 4. 计算单边幅度谱 (bin 0 ~ 127)
     * 汉宁窗相干增益为 0.5，单边幅值换算系数为 2 / (N * 0.5) = 4 / N
     */
    {
        float scale = 4.0f / (float)SCOPE_FFT_SIZE;
        g_fft_amp[0] = 0.0f; /* DC 已被滤除 */

        for (i = 1; i < SCOPE_FFT_BINS; i++) {
            float mag = sqrtf(g_fft_re[i] * g_fft_re[i] + g_fft_im[i] * g_fft_im[i]) * scale;
            g_fft_amp[i] = mag;
            if (i >= 2U && mag > max_amp) {
                max_amp  = mag;
                peak_bin = i;
            }
        }
    }

    /* 5. 输出主峰信息 (幅值过小视为纯直流/无交流信号) */
    out->span_hz = (float)sample_hz * 0.5f;
    if (max_amp < 0.03f || peak_bin < 2U) {
        out->peak_bin     = 0;
        out->peak_freq_hz = 0.0f;
        out->peak_amp_v   = 0.0f;
    } else {
        /* 对主峰及左右邻点做抛物线插值，提升频率分辨率 */
        float delta = 0.0f;
        if (peak_bin > 1U && peak_bin < (SCOPE_FFT_BINS - 1U)) {
            float y_l = g_fft_amp[peak_bin - 1U];
            float y_c = g_fft_amp[peak_bin];
            float y_r = g_fft_amp[peak_bin + 1U];
            float denom = (y_l - 2.0f * y_c + y_r);
            if (fabsf(denom) > 1e-6f) {
                delta = 0.5f * (y_l - y_r) / denom;
                if (delta > 0.5f)  delta = 0.5f;
                if (delta < -0.5f) delta = -0.5f;
            }
        }
        out->peak_bin     = peak_bin;
        out->peak_freq_hz = ((float)peak_bin + delta) * ((float)sample_hz / (float)SCOPE_FFT_SIZE);
        out->peak_amp_v   = max_amp;
    }

    /* 6. 归一化柱高 [0.0 ~ 1.0] (LIN 线性或 dB 50dB 动态范围) */
    {
        float ref = (max_amp > 0.05f) ? max_amp : 1.0f;
        out->mag_norm[0] = 0.0f;

        for (i = 1; i < SCOPE_FFT_BINS; i++) {
            float norm;
            if (!db_scale) {
                norm = g_fft_amp[i] / ref;
            } else {
                float ratio = g_fft_amp[i] / ref;
                if (ratio < 0.00316f) { /* -50 dB 下限 */
                    norm = 0.0f;
                } else {
                    float db = 20.0f * log10f(ratio);   /* [-50 .. 0] */
                    norm = (db + 50.0f) / 50.0f;
                }
            }
            if (norm < 0.0f) norm = 0.0f;
            if (norm > 1.0f) norm = 1.0f;
            out->mag_norm[i] = norm;
        }
    }
}

uint8_t ScopeFFT_SuggestTimebase(float peak_freq_hz)
{
    uint8_t count = ScopeADC_GetTimebaseCount();
    uint8_t best_idx = 4; /* 默认 1 ms/div (Fs=20kHz, Span=10kHz) */
    uint8_t i;
    float ideal_fs;
    float best_err = 1e9f;

    if (peak_freq_hz < 10.0f) {
        return best_idx;
    }

    /* 期望满频宽 Span = Fs/2 ≈ 8 * f0 => Fs ≈ 16 * f0 (一屏完整展示 1~7 次谐波) */
    ideal_fs = peak_freq_hz * 16.0f;

    for (i = 0; i < count; i++) {
        const ScopeTimebase_t *tb = ScopeADC_GetTimebaseInfo(i);
        float ratio = (float)tb->sample_hz / ideal_fs;
        float err = (ratio >= 1.0f) ? (ratio - 1.0f) : (1.0f / ratio - 1.0f);
        if (err < best_err) {
            best_err = err;
            best_idx = i;
        }
    }
    return best_idx;
}
