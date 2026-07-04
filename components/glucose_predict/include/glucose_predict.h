/**
 * glucose_predict —— 血糖预测算法组件
 *
 * 设计哲学：
 *   - 与驱动型组件（sht30/gy906/max30102/nextion）不同，本组件是 **算法型**：
 *     纯函数 + 无硬件依赖 + 无 task + 无 handle。
 *   - M3 stub（5/26~5/30）：经验公式线性组合，仅打通管线
 *   - M4 升级（5/30~6/5）：替换为 XGBoost 推理（接口不变，调用方零修改）
 *
 * 输出范围约定：60~250 mg/dL（覆盖低血糖到糖尿病高峰）
 * 转换：mmol/L = mg/dL * 0.0555
 */

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================
 * 数据类型
 * ============================================================ */

// 场景编码（与 main.c scene_t 同值，但 component 内部独立定义避免循环依赖）
#define GP_SCENE_FASTING  0
#define GP_SCENE_PP1H     1
#define GP_SCENE_PP2H     2
#define GP_SCENE_RANDOM   3

// 预测输入（6 传感器 + 场景）
typedef struct {
    uint8_t scene;     // GP_SCENE_*
    float   hr;        // bpm（30~200 合理）
    float   spo2;      // %（70~100）
    float   to;        // 指端温 °C（30~40）
    float   ta;        // 环温 °C（10~40）
    float   rh1;       // 指端 RH %（0~100）
    float   rh2;       // 环境 RH %（0~100）
} predict_input_t;

// Clarke Error Grid 区域（A 最准，E 最危险）
typedef enum {
    CLARKE_ZONE_A    = 'A',   // 临床准确：误差 < 20%
    CLARKE_ZONE_B    = 'B',   // 良性误差：不影响决策
    CLARKE_ZONE_C    = 'C',   // 过度修正：可能加重病情
    CLARKE_ZONE_D    = 'D',   // 漏诊危险：未检出真异常
    CLARKE_ZONE_E    = 'E',   // 致命误差：方向相反
    CLARKE_ZONE_NONE = '-',   // 无真值，无法分类
} clarke_zone_t;

// 预测输出
typedef struct {
    float         glucose_mgdl;   // 60~250
    float         glucose_mmol;   // mg/dL × 0.0555 ≈ 3.3~13.9
    clarke_zone_t zone;           // 仅当配套 clarke_classify 调用后有效
} predict_result_t;

/* ============================================================
 * API
 * ============================================================ */

/**
 * 主入口：6 传感器 + 场景 → 血糖预测
 *
 * M3 stub 实现（线性组合 + 场景偏置 + 范围 clip），精度不保证。
 * M4 会替换为 XGBoost，接口不变。
 *
 * @param in  输入特征向量
 * @param out 输出预测结果（zone 会被填 CLARKE_ZONE_NONE，需配套 clarke_classify 才有意义）
 */
void glucose_predict(const predict_input_t *in, predict_result_t *out);

/**
 * "随机"场景专用：场景无关模型（不含 scene 特征，用全部数据训练）
 *
 * 7/03 决策：page2 的"随机"栏不该是 glucose_predict() 里 scene=GP_SCENE_RANDOM
 * 这一个类别分支（训练时样本量小、且语义上仍是"某个具体场景"），而应该代表
 * "不知道具体场景时"的预测 —— 用一个从不看 scene 的独立模型给出。
 *
 * @param in  只用 hr/spo2/to/ta/rh1/rh2，in->scene 被忽略
 * @param out 输出预测结果（zone 同样需配套 clarke_classify）
 */
void glucose_predict_general(const predict_input_t *in, predict_result_t *out);

/**
 * Clarke Error Grid 分区
 *
 * 比对真值与预测值，判定属于 A~E 哪个区。
 * 用于评估算法精度（A+B 占比越高越好）。
 *
 * @param truth_mgdl   用户输入的血糖真值（来自 page1 nTruth）
 * @param predict_mgdl 算法预测的血糖值
 * @return Clarke 区字符（'A'~'E'）
 */
clarke_zone_t clarke_classify(float truth_mgdl, float predict_mgdl);

#ifdef __cplusplus
}
#endif
