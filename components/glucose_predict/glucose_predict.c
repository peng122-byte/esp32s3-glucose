/**
 * glucose_predict.c —— M4 XGBoost 推理（6/17 起，替换 M3 stub）
 *
 * 血糖估值不再用经验公式，改由 tools/train_glucose.py 训练的 XGBoost
 * 模型推理（m2cgen 导出为 glucose_model.c 的 score() 纯 C 决策树）：
 *   - 输入 7 维特征：scene, hr, spo2, to, ta, rh1, rh2
 *   - score() 返回 mg/dL，本文件 clip 到 [60, 250]
 *   - 重训只需替换 dataset 后重跑脚本，本文件接口零改动
 */

#include "glucose_predict.h"
#include "glucose_model.h"
#include "glucose_model_noscene.h"
#include <math.h>
#include "esp_log.h"

static const char *TAG = "GLUCOSE_PREDICT";

// 场景偏置数组已移除：M4 起场景作为输入特征 feat[0] 直接进 XGBoost。

// 输出范围
#define GLUCOSE_MIN_MGDL   60.0f
#define GLUCOSE_MAX_MGDL  250.0f

// 单位转换：mg/dL → mmol/L
#define MGDL_TO_MMOL       0.0555f

// 简单 clip
static inline float clip_f(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void glucose_predict(const predict_input_t *in, predict_result_t *out)
{
    if (!in || !out) return;

    // 校验场景越界（防御性编程）
    uint8_t s = in->scene;
    if (s > GP_SCENE_RANDOM) s = GP_SCENE_RANDOM;

    // 组装特征向量 —— 顺序必须与 tools/train_glucose.py 的 FEATURE_COLS 严格一致：
    //   [0]scene [1]hr [2]spo2 [3]to [4]ta [5]rh1 [6]rh2
    double feat[7] = {
        (double)s,
        (double)in->hr,
        (double)in->spo2,
        (double)in->to,
        (double)in->ta,
        (double)in->rh1,
        (double)in->rh2,
    };

    // XGBoost 推理（m2cgen 导出的纯 C 决策树，无浮点矩阵、无外部依赖）
    float mgdl = (float)score(feat);
    mgdl = clip_f(mgdl, GLUCOSE_MIN_MGDL, GLUCOSE_MAX_MGDL);
    out->glucose_mgdl = mgdl;
    out->glucose_mmol = mgdl * MGDL_TO_MMOL;
    out->zone         = CLARKE_ZONE_NONE;   // 等 clarke_classify 单独算

    ESP_LOGI(TAG, "[PREDICT] scene=%u hr=%.0f spo2=%.0f to=%.1f ta=%.1f rh1=%.0f rh2=%.0f "
                  "=> %.1f mg/dL (%.2f mmol/L)",
             s, in->hr, in->spo2, in->to, in->ta, in->rh1, in->rh2,
             mgdl, out->glucose_mmol);
}

void glucose_predict_general(const predict_input_t *in, predict_result_t *out)
{
    if (!in || !out) return;

    // 特征顺序必须与 tools/train_glucose.py 的 FEATURE_COLS_NOSCENE 严格一致：
    //   [0]hr [1]spo2 [2]to [3]ta [4]rh1 [5]rh2 —— 不含 scene
    double feat[6] = {
        (double)in->hr,
        (double)in->spo2,
        (double)in->to,
        (double)in->ta,
        (double)in->rh1,
        (double)in->rh2,
    };

    float mgdl = (float)score_noscene(feat);
    mgdl = clip_f(mgdl, GLUCOSE_MIN_MGDL, GLUCOSE_MAX_MGDL);
    out->glucose_mgdl = mgdl;
    out->glucose_mmol = mgdl * MGDL_TO_MMOL;
    out->zone         = CLARKE_ZONE_NONE;

    ESP_LOGI(TAG, "[PREDICT-GENERAL] hr=%.0f spo2=%.0f to=%.1f ta=%.1f rh1=%.0f rh2=%.0f "
                  "=> %.1f mg/dL (%.2f mmol/L)",
             in->hr, in->spo2, in->to, in->ta, in->rh1, in->rh2,
             mgdl, out->glucose_mmol);
}

/**
 * Clarke Error Grid 分区（简化版）
 *
 * 完整 Clarke 图是复杂多边形，这里采用经典临床简化判据：
 *   误差 = |predict - truth| / max(truth, 70)
 *   A 区：误差 <= 20%             —— 临床准确
 *   E 区：(truth<70 且 predict>180) 或 (truth>180 且 predict<70) —— 方向相反，致命
 *   D 区：truth<70 但 predict 70~180 —— 漏检低血糖
 *        truth>240 但 predict 70~180 —— 漏检高血糖
 *   C 区：predict 严重偏离但不在 D/E 区 —— 过度修正
 *   B 区：其他（误差 > 20% 但临床可接受）
 *
 * 注：M3 简化版，M5 验收时按 ISO 15197:2013 重新审视
 */
clarke_zone_t clarke_classify(float truth_mgdl, float predict_mgdl)
{
    // E 区：方向相反致命
    if ((truth_mgdl <  70.0f && predict_mgdl > 180.0f) ||
        (truth_mgdl > 180.0f && predict_mgdl <  70.0f)) {
        return CLARKE_ZONE_E;
    }

    // D 区：漏检
    if (truth_mgdl < 70.0f && predict_mgdl >= 70.0f && predict_mgdl <= 180.0f) {
        return CLARKE_ZONE_D;
    }
    if (truth_mgdl > 240.0f && predict_mgdl >= 70.0f && predict_mgdl <= 180.0f) {
        return CLARKE_ZONE_D;
    }

    // A 区：临床准确（< 20% 误差）
    float denom = fmaxf(truth_mgdl, 70.0f);
    float err   = fabsf(predict_mgdl - truth_mgdl) / denom;
    if (err <= 0.20f) {
        return CLARKE_ZONE_A;
    }

    // C 区：误差 > 40% 但不在 D/E
    if (err > 0.40f) {
        return CLARKE_ZONE_C;
    }

    // B 区：剩下
    return CLARKE_ZONE_B;
}
