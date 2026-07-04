r"""
make_synthetic_data.py —— 合成「单被试 CGM」血糖训练数据（占位）

用途：在真实 CGM 数据到位前，先用物理合理的合成数据跑通整条
      训练 → 导出 → 编译 管线。真实 CGM 数据到位后，把同 schema 的
      CSV 放到 dataset/cleaned/ 直接替换即可，脚本无需改动。

数据模型：模拟单个被试佩戴 CGM 一周、每天多次用设备采集。
  - 6 维直采特征（严格对齐 components/glucose_predict 的 predict_input_t）：
        scene, hr, spo2, to, ta, rh1, rh2
  - 真值 glucose_mgdl 设计成这些特征的【非线性 + 交互】函数 + 噪声，
    刻意让 XGBoost 能跑赢 Ridge —— 对应答辩「非线性必要性」论证。

输出：dataset/cleaned/glucose_synthetic_v1.csv

用法（PowerShell）：
    python D:\Desktop\project\tools\make_synthetic_data.py
"""
import numpy as np
import pandas as pd
from pathlib import Path

SEED = 42
N = 140  # 单被试一周 ~ 140 次采集
rng = np.random.default_rng(SEED)

# 场景：0=空腹 1=餐后30min 2=餐后1h 3=餐后2h
scene = rng.integers(0, 4, size=N)
scene_bias = np.array([0.0, 70.0, 45.0, 20.0])  # 餐后血糖抬升 mg/dL

# 6 维传感器特征（在生理合理范围内采样）
hr   = rng.normal(76, 8, N).clip(55, 110)    # 心率 bpm（MAX30102）
spo2 = rng.normal(98, 1.2, N).clip(94, 100)  # 血氧 %（弱相关，留作干扰特征）
to   = rng.normal(34, 1.5, N).clip(30, 38)   # 指端红外温 °C（GY906）
ta   = rng.normal(29, 2.0, N).clip(24, 34)   # 本体/环境温 °C（GY906）
rh1  = rng.normal(55, 8, N).clip(35, 80)     # 指端湿度 %（SHT30#1）
rh2  = rng.normal(50, 7, N).clip(30, 70)     # 环境湿度 %（SHT30#2，弱相关）

# 真值 = 非线性 + 交互函数（因果上做了简化，仅为让管线有可学关系）
glucose = (
    90.0
    + scene_bias[scene]
    + 0.45 * (hr - 76)                 # 线性：心率↑ → 血糖略↑
    + 8.0 * np.maximum(0, 34 - to)     # ReLU 折点：指温低于 34℃ 血糖估值↑（树擅长，线性难）
    + 0.06 * (hr - 76) * (34 - to)     # 交互项（树擅长）
    - 0.25 * (rh1 - 55)                # 指湿补偿
    + 3.0 * (98 - spo2)                # 弱相关
    + rng.normal(0, 7, N)              # 个体噪声 σ=7
)
glucose = glucose.clip(60, 220)

df = pd.DataFrame({
    "scene": scene,
    "hr": hr.round(1),
    "spo2": spo2.round(1),
    "to": to.round(2),
    "ta": ta.round(2),
    "rh1": rh1.round(1),
    "rh2": rh2.round(1),
    "glucose_mgdl": glucose.round(1),
})

out = Path(__file__).resolve().parent.parent / "dataset" / "cleaned" / "glucose_synthetic_v1.csv"
out.parent.mkdir(parents=True, exist_ok=True)
df.to_csv(out, index=False, encoding="utf-8")

print(f"[OK] wrote {len(df)} rows -> {out}")
print("\n--- 特征/真值统计 ---")
print(df.describe().round(1).to_string())
print(f"\nscene 分布: {dict(pd.Series(scene).value_counts().sort_index())}")
