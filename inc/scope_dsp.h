#ifndef SCOPE_DSP_H
#define SCOPE_DSP_H

#include <stdint.h>
#include <stdbool.h>
#include "board_config.h"

typedef enum {
    TRIG_RISING = 0,
    TRIG_FALLING
} ScopeTrigEdge_t;

typedef struct {
    float    v_max;         /* 最大电压 (V) */
    float    v_min;         /* 最小电压 (V) */
    float    v_pp;          /* 峰峰值 (V) */
    float    v_avg;         /* 直流均值 (V) */
    float    v_rms;         /* 均方根有效值 (V) */
    float    freq_hz;       /* 估算信号频率 (Hz), 无有效周期时为 0 */
    uint16_t trig_index;    /* 触发对齐起始索引 */
    bool     triggered;     /* 本帧是否成功找到触发点 */
} ScopeMeasure_t;

/*
 * 对原始 ADC 采样数组进行统计、软件触发对齐和频率估算
 * raw_buf      : ADC 采样数组 (长度为 len)
 * len          : 采样点数 (SCOPE_BUF_LEN)
 * sample_hz    : 当前采样率 (Hz)
 * trig_volts   : 触发电平 (0.0 ~ 3.3V)
 * edge         : 上升沿 / 下降沿触发
 * out          : 输出测量结果与触发起始点
 */
void ScopeDSP_Process(const uint16_t *raw_buf,
                      uint16_t len,
                      uint32_t sample_hz,
                      float trig_volts,
                      ScopeTrigEdge_t edge,
                      ScopeMeasure_t *out);

/*
 * 根据测得的信号频率自动推荐合适的时基档位索引 (对应 AUTO 键)
 * 目标: 屏幕横向 8 格内显示约 2 ~ 4 个完整周期
 */
uint8_t ScopeDSP_SuggestTimebase(float freq_hz);

#endif /* SCOPE_DSP_H */
