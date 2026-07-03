/**
 * spo2_algorithm.h
 *
 * Maxim 官方心率 + SpO2 算法（MAXREFDES117# 配套），来自 SparkFun MAX3010x 库
 * https://github.com/sparkfun/SparkFun_MAX3010x_Sensor_Library/blob/master/src/spo2_algorithm.h
 *
 * 移植自原 C++ 版本，主要改动：
 *   1. 去掉 #include <Arduino.h>，改用 <stdint.h>
 *   2. 把原本放在 h 里的 const uch_spo2_table / static an_x / static an_y
 *      移到 .c 文件，避免多文件 include 时 ODR 问题
 *   3. 去掉 AVR 分支（ESP32-S3 是 32-bit，走 uint32_t 接口）
 *   4. min() 宏改为本地 MIN()
 *
 * 算法工作原理：
 *   - 输入 100 sample（4 秒）的 IR + Red ADC count
 *   - 减直流分量 + 4 点滑动平均
 *   - 用动态阈值找谷值（peak detector 当 valley detector，所以输入取反）
 *   - 谷间距 × FreqS × 60 = 心率 (BPM)
 *   - AC/DC ratio 查 184 项预计算表得到 SpO2 (%)
 *
 * 调用前置条件：
 *   - 采样率必须是 25Hz（与 FreqS 配置一致）
 *   - 缓冲区长度必须 100（BUFFER_SIZE = FreqS * 4 = 25 * 4）
 *   - IR / Red ADC raw count（无需物理单位转换）
 *
 * 限制：
 *   - 谷数 < 2 → HR 返回 -999，pch_hr_valid = 0
 *   - SpO2 ratio 越界 → 返回 -999，pch_spo2_valid = 0
 *   - 每 1 秒（25 新 sample）调一次即可，不必每 sample 调
 */
#ifndef SPO2_ALGORITHM_H_
#define SPO2_ALGORITHM_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FreqS       25                       // sampling frequency (Hz)
#define BUFFER_SIZE (FreqS * 4)              // 100 samples = 4 秒窗口
#define MA4_SIZE    4                        // DO NOT CHANGE，算法内部用 4 点滑动平均

/**
 * 计算心率 + 血氧。
 *
 * 输入：
 *   pun_ir_buffer        长度 = n_ir_buffer_length 的 IR ADC raw count 数组
 *   n_ir_buffer_length   通常传 BUFFER_SIZE (100)
 *   pun_red_buffer       同长度的 Red ADC raw count
 *
 * 输出：
 *   *pn_heart_rate       BPM，-999 表示无效
 *   *pch_hr_valid        1 = 有效，0 = 无效
 *   *pn_spo2             SpO2 百分比 0~100，-999 表示无效
 *   *pch_spo2_valid      1 = 有效，0 = 无效
 */
void maxim_heart_rate_and_oxygen_saturation(uint32_t *pun_ir_buffer,
                                            int32_t   n_ir_buffer_length,
                                            uint32_t *pun_red_buffer,
                                            int32_t  *pn_spo2,
                                            int8_t   *pch_spo2_valid,
                                            int32_t  *pn_heart_rate,
                                            int8_t   *pch_hr_valid);

// 以下是内部辅助函数，公开仅为单元测试方便（正常调用方不应直接用）
void maxim_find_peaks(int32_t *pn_locs, int32_t *n_npks, int32_t *pn_x,
                      int32_t n_size, int32_t n_min_height,
                      int32_t n_min_distance, int32_t n_max_num);
void maxim_peaks_above_min_height(int32_t *pn_locs, int32_t *n_npks,
                                  int32_t *pn_x, int32_t n_size,
                                  int32_t n_min_height);
void maxim_remove_close_peaks(int32_t *pn_locs, int32_t *pn_npks,
                              int32_t *pn_x, int32_t n_min_distance);
void maxim_sort_ascend(int32_t *pn_x, int32_t n_size);
void maxim_sort_indices_descend(int32_t *pn_x, int32_t *pn_indx, int32_t n_size);

#ifdef __cplusplus
}
#endif

#endif /* SPO2_ALGORITHM_H_ */
