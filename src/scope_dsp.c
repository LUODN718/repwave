#include "scope_dsp.h"
#include "scope_adc.h"
#include <math.h>

/* 滞回带宽 (约 40mV)，用于防止微小毛刺引起错误触发或测频翻倍 */
#define TRIG_HYST_COUNTS    50

static inline float adc_to_volts(uint16_t code)
{
    return ((float)code) * (ADC_VREF_VOLTS / ADC_MAX_COUNT);
}

void ScopeDSP_Process(const uint16_t *raw_buf,
                      uint16_t len,
                      uint32_t sample_hz,
                      float trig_volts,
                      ScopeTrigEdge_t edge,
                      ScopeMeasure_t *out)
{
    uint16_t i;
    uint16_t min_code = 4095;
    uint16_t max_code = 0;
    uint32_t sum_code = 0;
    double   sum_sq   = 0.0;

    if (!raw_buf || !out || len < SCOPE_VIEW_WIDTH) {
        return;
    }

    /* 1. 遍历一次缓冲区计算 Vmin, Vmax, Vavg, Vrms */
    for (i = 0; i < len; i++) {
        uint16_t c = raw_buf[i] & 0x0FFFU;
        if (c < min_code) min_code = c;
        if (c > max_code) max_code = c;
        sum_code += c;
        sum_sq   += (double)c * (double)c;
    }

    out->v_min = adc_to_volts(min_code);
    out->v_max = adc_to_volts(max_code);
    out->v_pp  = out->v_max - out->v_min;
    out->v_avg = adc_to_volts((uint16_t)(sum_code / len));
    out->v_rms = (float)(sqrt(sum_sq / (double)len) * (ADC_VREF_VOLTS / ADC_MAX_COUNT));

    /* 2. 带滞回的软件边沿触发搜索 (确保从 trig_index 起至少剩余一屏像素点) */
    int32_t trig_code = (int32_t)(trig_volts * (ADC_MAX_COUNT / ADC_VREF_VOLTS));
    if (trig_code < TRIG_HYST_COUNTS) {
        trig_code = TRIG_HYST_COUNTS;
    }
    if (trig_code > (4095 - TRIG_HYST_COUNTS)) {
        trig_code = 4095 - TRIG_HYST_COUNTS;
    }

    uint16_t search_end = len - SCOPE_VIEW_WIDTH;
    bool armed = false;
    out->trig_index = 0;
    out->triggered  = false;

    for (i = 1; i < search_end; i++) {
        int32_t curr = (int32_t)(raw_buf[i] & 0x0FFFU);
        if (edge == TRIG_RISING) {
            if (curr < (trig_code - TRIG_HYST_COUNTS)) {
                armed = true;
            } else if (armed && curr >= trig_code) {
                out->trig_index = i;
                out->triggered  = true;
                break;
            }
        } else {
            if (curr > (trig_code + TRIG_HYST_COUNTS)) {
                armed = true;
            } else if (armed && curr <= trig_code) {
                out->trig_index = i;
                out->triggered  = true;
                break;
            }
        }
    }

    /* 3. 多周期中值过零测频 (峰峰值过小如纯直流时直接返回 0 Hz) */
    out->freq_hz = 0.0f;
    if ((int32_t)(max_code - min_code) > 150) {
        int32_t mid_code = (int32_t)((max_code + min_code) >> 1);
        int32_t hyst     = (int32_t)((max_code - min_code) / 8U);
        if (hyst < 20) hyst = 20;

        bool     low_seen   = false;
        int32_t  first_edge = -1;
        int32_t  last_edge  = -1;
        uint16_t edges      = 0;

        for (i = 0; i < len; i++) {
            int32_t c = (int32_t)(raw_buf[i] & 0x0FFFU);
            if (!low_seen) {
                if (c < (mid_code - hyst)) {
                    low_seen = true;
                }
            } else {
                if (c >= (mid_code + hyst)) {
                    if (first_edge < 0) {
                        first_edge = (int32_t)i;
                    }
                    last_edge = (int32_t)i;
                    edges++;
                    low_seen = false;
                }
            }
        }

        if (edges >= 2 && last_edge > first_edge) {
            float avg_period_samples = (float)(last_edge - first_edge) / (float)(edges - 1U);
            if (avg_period_samples > 1.0f) {
                out->freq_hz = (float)sample_hz / avg_period_samples;
            }
        }
    }
}

uint8_t ScopeDSP_SuggestTimebase(float freq_hz)
{
    uint8_t count = ScopeADC_GetTimebaseCount();
    uint8_t best_idx = 2; /* 默认 200 us/div */
    uint8_t i;

    if (freq_hz < 1.0f) {
        return best_idx;
    }

    /*
     * 屏幕共 SCOPE_VIEW_WIDTH 像素，希望屏幕内显示约 3 个完整周期:
     * 理想采样率 Fs_ideal ≈ freq_hz * (SCOPE_VIEW_WIDTH / 3.0f)
     */
    float ideal_fs = freq_hz * ((float)SCOPE_VIEW_WIDTH / 3.0f);
    float best_err = 1e9f;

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
