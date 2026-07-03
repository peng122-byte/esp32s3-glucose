/**
 * spo2_algorithm.c
 *
 * Maxim 心率 + SpO2 算法 C 移植版（自 SparkFun MAX3010x 库）。
 * 算法逻辑 100% 保留原样，仅做语言层适配（去 Arduino.h / min 宏 / 静态变量位置）。
 *
 * 版权（与上游一致）：
 * Copyright (C) 2016 Maxim Integrated Products, Inc., All Rights Reserved.
 * Licensed under the MIT-like terms in the original spo2_algorithm.h.
 */
#include "spo2_algorithm.h"
#include <stdint.h>

// Arduino 的 min() 是宏，C 标准库没有，自定义一个
#define MIN(x, y) ((x) < (y) ? (x) : (y))

// SpO2 查表（datasheet/MAXREFDES117 预计算）：
// uch_spo2_table[i] ≈ -45.060 * (i/100)^2 + 30.354 * (i/100) + 94.845
// i 是 AC_ir/DC_ir 除以 AC_red/DC_red 的归一化比 × 100
static const uint8_t uch_spo2_table[184] = {
    95, 95, 95, 96, 96, 96, 97, 97, 97, 97, 97, 98, 98, 98, 98, 98, 99, 99, 99, 99,
    99, 99, 99, 99, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
    100, 100, 100, 100, 99, 99, 99, 99, 99, 99, 99, 99, 98, 98, 98, 98, 98, 98, 97, 97,
    97, 97, 96, 96, 96, 96, 95, 95, 95, 94, 94, 94, 93, 93, 93, 92, 92, 92, 91, 91,
    90, 90, 89, 89, 89, 88, 88, 87, 87, 86, 86, 85, 85, 84, 84, 83, 82, 82, 81, 81,
    80, 80, 79, 78, 78, 77, 76, 76, 75, 74, 74, 73, 72, 72, 71, 70, 69, 69, 68, 67,
    66, 66, 65, 64, 63, 62, 62, 61, 60, 59, 58, 57, 56, 56, 55, 54, 53, 52, 51, 50,
    49, 48, 47, 46, 45, 44, 43, 42, 41, 40, 39, 38, 37, 36, 35, 34, 33, 31, 30, 29,
    28, 27, 26, 25, 23, 22, 21, 20, 19, 17, 16, 15, 14, 12, 11, 10, 9, 7, 6, 5,
    3, 2, 1
};

// 工作缓冲：100 sample × 2 通道 × 4 字节 = 800 字节 static
// 原 SparkFun 版本就是这样放 static，多次调用复用
static int32_t an_x[BUFFER_SIZE];  // IR working buffer
static int32_t an_y[BUFFER_SIZE];  // Red working buffer

void maxim_heart_rate_and_oxygen_saturation(uint32_t *pun_ir_buffer,
                                            int32_t   n_ir_buffer_length,
                                            uint32_t *pun_red_buffer,
                                            int32_t  *pn_spo2,
                                            int8_t   *pch_spo2_valid,
                                            int32_t  *pn_heart_rate,
                                            int8_t   *pch_hr_valid)
{
    uint32_t un_ir_mean;
    int32_t  k, n_i_ratio_count;
    int32_t  i, n_exact_ir_valley_locs_count, n_middle_idx;
    int32_t  n_th1, n_npks;
    int32_t  an_ir_valley_locs[15];
    int32_t  n_peak_interval_sum;

    int32_t  n_y_ac, n_x_ac;
    int32_t  n_spo2_calc;
    int32_t  n_y_dc_max, n_x_dc_max;
    int32_t  n_y_dc_max_idx = 0;
    int32_t  n_x_dc_max_idx = 0;
    int32_t  an_ratio[5], n_ratio_average;
    int32_t  n_nume, n_denom;

    // === Step 1: 计算 IR 的 DC 均值并减去（保留 AC 分量） ===
    un_ir_mean = 0;
    for (k = 0; k < n_ir_buffer_length; k++) {
        un_ir_mean += pun_ir_buffer[k];
    }
    un_ir_mean = un_ir_mean / n_ir_buffer_length;

    // 取反：因为算法的 find_peaks 是找波峰，但 PPG 心跳谷是负的"反向波峰"
    for (k = 0; k < n_ir_buffer_length; k++) {
        an_x[k] = -1 * ((int32_t)pun_ir_buffer[k] - (int32_t)un_ir_mean);
    }

    // === Step 2: 4 点滑动平均（抑制高频噪声） ===
    for (k = 0; k < BUFFER_SIZE - MA4_SIZE; k++) {
        an_x[k] = (an_x[k] + an_x[k + 1] + an_x[k + 2] + an_x[k + 3]) / 4;
    }

    // === Step 3: 动态阈值（限制在 [30, 60]） ===
    n_th1 = 0;
    for (k = 0; k < BUFFER_SIZE; k++) {
        n_th1 += an_x[k];
    }
    n_th1 = n_th1 / BUFFER_SIZE;
    if (n_th1 < 30) n_th1 = 30;
    if (n_th1 > 60) n_th1 = 60;

    // === Step 4: 找谷值位置（IR 谷 = 心跳起点） ===
    for (k = 0; k < 15; k++) {
        an_ir_valley_locs[k] = 0;
    }
    // 已偏离上游 SparkFun（原 min_distance = 4 = 160ms = 375 BPM 极限）
    // 5/15 实测：信号偏弱时 4 太宽松，重搏波（dicrotic notch）被误识别为独立心跳 → HR×2
    // 改 8 = 320ms = 187 BPM 极限，物理上覆盖运动员极限心率（< 200 BPM），强制抑制重搏波误判
    maxim_find_peaks(an_ir_valley_locs, &n_npks, an_x,
                     BUFFER_SIZE, n_th1, 8, 15);

    // === Step 5: 谷间距 → 心率 ===
    n_peak_interval_sum = 0;
    if (n_npks >= 2) {
        for (k = 1; k < n_npks; k++) {
            n_peak_interval_sum += (an_ir_valley_locs[k] - an_ir_valley_locs[k - 1]);
        }
        n_peak_interval_sum = n_peak_interval_sum / (n_npks - 1);
        *pn_heart_rate = (int32_t)((FreqS * 60) / n_peak_interval_sum);
        *pch_hr_valid  = 1;
    } else {
        *pn_heart_rate = -999;     // 谷数太少，无法计算
        *pch_hr_valid  = 0;
    }

    // === Step 6: 重新载入 raw 数据计算 SpO2（之前 an_x 被减直流污染了） ===
    for (k = 0; k < n_ir_buffer_length; k++) {
        an_x[k] = (int32_t)pun_ir_buffer[k];
        an_y[k] = (int32_t)pun_red_buffer[k];
    }

    n_exact_ir_valley_locs_count = n_npks;

    // === Step 7: 计算每个心跳周期的 IR/Red AC、DC，算 ratio ===
    n_ratio_average = 0;
    n_i_ratio_count = 0;
    for (k = 0; k < 5; k++) {
        an_ratio[k] = 0;
    }

    for (k = 0; k < n_exact_ir_valley_locs_count; k++) {
        if (an_ir_valley_locs[k] > BUFFER_SIZE) {
            *pn_spo2        = -999;
            *pch_spo2_valid = 0;
            return;
        }
    }

    // 在每两个相邻谷之间找峰（DC max），并通过线性插值得到"基线"作为 DC
    // AC = peak - 基线
    for (k = 0; k < n_exact_ir_valley_locs_count - 1; k++) {
        n_y_dc_max = -16777216;  // 2^24，足够小
        n_x_dc_max = -16777216;
        if (an_ir_valley_locs[k + 1] - an_ir_valley_locs[k] > 3) {
            for (i = an_ir_valley_locs[k]; i < an_ir_valley_locs[k + 1]; i++) {
                if (an_x[i] > n_x_dc_max) { n_x_dc_max = an_x[i]; n_x_dc_max_idx = i; }
                if (an_y[i] > n_y_dc_max) { n_y_dc_max = an_y[i]; n_y_dc_max_idx = i; }
            }
            // Red AC：peak 处相对于两谷连线的偏移
            n_y_ac = (an_y[an_ir_valley_locs[k + 1]] - an_y[an_ir_valley_locs[k]])
                     * (n_y_dc_max_idx - an_ir_valley_locs[k]);
            n_y_ac = an_y[an_ir_valley_locs[k]] + n_y_ac
                     / (an_ir_valley_locs[k + 1] - an_ir_valley_locs[k]);
            n_y_ac = an_y[n_y_dc_max_idx] - n_y_ac;

            // IR AC（同样方式但取 Red peak 的 x 位置 —— 这是原算法的细节）
            n_x_ac = (an_x[an_ir_valley_locs[k + 1]] - an_x[an_ir_valley_locs[k]])
                     * (n_x_dc_max_idx - an_ir_valley_locs[k]);
            n_x_ac = an_x[an_ir_valley_locs[k]] + n_x_ac
                     / (an_ir_valley_locs[k + 1] - an_ir_valley_locs[k]);
            n_x_ac = an_x[n_y_dc_max_idx] - n_x_ac;

            // Ratio = (AC_red * DC_ir) / (AC_ir * DC_red)
            // >>7 防溢出，结果保留 *100 用于查表
            n_nume  = (n_y_ac * n_x_dc_max) >> 7;
            n_denom = (n_x_ac * n_y_dc_max) >> 7;
            if (n_denom > 0 && n_i_ratio_count < 5 && n_nume != 0) {
                an_ratio[n_i_ratio_count] = (n_nume * 100) / n_denom;
                n_i_ratio_count++;
            }
        }
    }

    // === Step 8: 多个心跳的 ratio 取中位数 ===
    maxim_sort_ascend(an_ratio, n_i_ratio_count);
    n_middle_idx = n_i_ratio_count / 2;

    if (n_middle_idx > 1) {
        n_ratio_average = (an_ratio[n_middle_idx - 1] + an_ratio[n_middle_idx]) / 2;
    } else {
        n_ratio_average = an_ratio[n_middle_idx];
    }

    // === Step 9: ratio → SpO2 (查 184 项预计算表) ===
    if (n_ratio_average > 2 && n_ratio_average < 184) {
        n_spo2_calc     = uch_spo2_table[n_ratio_average];
        *pn_spo2        = n_spo2_calc;
        *pch_spo2_valid = 1;
    } else {
        *pn_spo2        = -999;
        *pch_spo2_valid = 0;
    }
}

// ============================================================
// 辅助函数（与上游 SparkFun 完全一致）
// ============================================================

void maxim_find_peaks(int32_t *pn_locs, int32_t *n_npks, int32_t *pn_x,
                      int32_t n_size, int32_t n_min_height,
                      int32_t n_min_distance, int32_t n_max_num)
{
    maxim_peaks_above_min_height(pn_locs, n_npks, pn_x, n_size, n_min_height);
    maxim_remove_close_peaks(pn_locs, n_npks, pn_x, n_min_distance);
    *n_npks = MIN(*n_npks, n_max_num);
}

void maxim_peaks_above_min_height(int32_t *pn_locs, int32_t *n_npks,
                                  int32_t *pn_x, int32_t n_size,
                                  int32_t n_min_height)
{
    int32_t i = 1, n_width;
    *n_npks = 0;

    while (i < n_size - 1) {
        if (pn_x[i] > n_min_height && pn_x[i] > pn_x[i - 1]) {
            n_width = 1;
            while (i + n_width < n_size && pn_x[i] == pn_x[i + n_width]) {
                n_width++;
            }
            if (pn_x[i] > pn_x[i + n_width] && (*n_npks) < 15) {
                pn_locs[(*n_npks)++] = i;
                i += n_width + 1;
            } else {
                i += n_width;
            }
        } else {
            i++;
        }
    }
}

void maxim_remove_close_peaks(int32_t *pn_locs, int32_t *pn_npks,
                              int32_t *pn_x, int32_t n_min_distance)
{
    int32_t i, j, n_old_npks, n_dist;

    maxim_sort_indices_descend(pn_x, pn_locs, *pn_npks);

    for (i = -1; i < *pn_npks; i++) {
        n_old_npks = *pn_npks;
        *pn_npks = i + 1;
        for (j = i + 1; j < n_old_npks; j++) {
            n_dist = pn_locs[j] - (i == -1 ? -1 : pn_locs[i]);
            if (n_dist > n_min_distance || n_dist < -n_min_distance) {
                pn_locs[(*pn_npks)++] = pn_locs[j];
            }
        }
    }

    maxim_sort_ascend(pn_locs, *pn_npks);
}

void maxim_sort_ascend(int32_t *pn_x, int32_t n_size)
{
    int32_t i, j, n_temp;
    for (i = 1; i < n_size; i++) {
        n_temp = pn_x[i];
        for (j = i; j > 0 && n_temp < pn_x[j - 1]; j--) {
            pn_x[j] = pn_x[j - 1];
        }
        pn_x[j] = n_temp;
    }
}

void maxim_sort_indices_descend(int32_t *pn_x, int32_t *pn_indx, int32_t n_size)
{
    int32_t i, j, n_temp;
    for (i = 1; i < n_size; i++) {
        n_temp = pn_indx[i];
        for (j = i; j > 0 && pn_x[n_temp] > pn_x[pn_indx[j - 1]]; j--) {
            pn_indx[j] = pn_indx[j - 1];
        }
        pn_indx[j] = n_temp;
    }
}
