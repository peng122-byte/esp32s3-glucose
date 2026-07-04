r"""
train_glucose.py —— 单被试血糖模型：训练 + 评估 + 导出 C

流程：
  1. 读 dataset/cleaned/*.csv（6 维直采特征 + glucose_mgdl 真值）
  2. Ridge 线性基线  vs  XGBoost 主力
     （5/28 决策：XGBoost 部署 / Ridge 仅作答辩对比 / MLP 永久排除）
  3. LOOCV 留一交叉验证（小样本无偏评估）→ MAE / R² / Clarke A+B
  4. 全量重训 XGBoost → m2cgen 导出
        components/glucose_predict/glucose_model.{c,h}

用法（PowerShell）：
    python D:\Desktop\project\tools\train_glucose.py
"""
import sys
from pathlib import Path
import numpy as np
import pandas as pd
from sklearn.linear_model import Ridge
from sklearn.preprocessing import StandardScaler
from sklearn.pipeline import make_pipeline
from sklearn.model_selection import LeaveOneOut
from sklearn.metrics import mean_absolute_error, r2_score
import xgboost as xgb

# 特征顺序 —— 必须与端上 glucose_predict.c 组装 input[] 的顺序严格一致！
FEATURE_COLS = ["scene", "hr", "spo2", "to", "ta", "rh1", "rh2"]
# "随机"场景专用：不含 scene，用全部数据训练的场景无关模型（7/03 决策，见 glucose_predict_general）
FEATURE_COLS_NOSCENE = ["hr", "spo2", "to", "ta", "rh1", "rh2"]
TARGET = "glucose_mgdl"

PROJECT = Path(__file__).resolve().parent.parent
DATA_DIR = PROJECT / "dataset" / "cleaned"
COMP_DIR = PROJECT / "esp32_glucose" / "esp32s3-glucose" / "components" / "glucose_predict"


def clarke_zone(truth, pred):
    """与 glucose_predict.c 的 clarke_classify 同口径（简化版）"""
    if (truth < 70 and pred > 180) or (truth > 180 and pred < 70):
        return 'E'
    if truth < 70 and 70 <= pred <= 180:
        return 'D'
    if truth > 240 and 70 <= pred <= 180:
        return 'D'
    denom = max(truth, 70.0)
    err = abs(pred - truth) / denom
    if err <= 0.20:
        return 'A'
    if err > 0.40:
        return 'C'
    return 'B'


def clarke_ab_ratio(truths, preds):
    zones = [clarke_zone(t, p) for t, p in zip(truths, preds)]
    ab = sum(1 for z in zones if z in ('A', 'B'))
    return 100.0 * ab / len(zones), zones


def make_xgb(base_score=None):
    return xgb.XGBRegressor(
        n_estimators=40, max_depth=3, learning_rate=0.15,
        subsample=0.9, colsample_bytree=1.0, reg_lambda=1.0,
        objective="reg:squarederror", random_state=42,
        base_score=base_score,
    )


def make_ridge():
    return make_pipeline(StandardScaler(), Ridge(alpha=1.0))


def loocv(model_factory, X, y):
    loo = LeaveOneOut()
    preds = np.zeros(len(y))
    for tr, te in loo.split(X):
        m = model_factory()
        m.fit(X[tr], y[tr])
        preds[te] = m.predict(X[te])
    return preds


def load_data():
    csvs = sorted(DATA_DIR.glob("*.csv"))
    if not csvs:
        sys.exit(f"[ERR] {DATA_DIR} 下无 CSV。先跑 make_synthetic_data.py 或放入真实 CGM 数据。")
    df = pd.concat([pd.read_csv(c) for c in csvs], ignore_index=True)
    print(f"[DATA] {len(df)} 行，来自 {len(csvs)} 个文件: {[c.name for c in csvs]}")
    missing = [c for c in FEATURE_COLS + [TARGET] if c not in df.columns]
    if missing:
        sys.exit(f"[ERR] CSV 缺列: {missing}\n需要: {FEATURE_COLS + [TARGET]}")
    return df


def export_c(model, base_score, feature_cols, stem="glucose_model", func_name="score"):
    import re
    import m2cgen as m2c
    code = m2c.export_to_c(model)
    # 修复 m2cgen 0.10 + xgboost 3.x 兼容坑：base_score 被导成未声明标识符 nan，
    # 会让 ESP32 端编译报 'nan' undeclared。用显式 base_score 替换。
    n_nan = code.count("nan")
    if n_nan:
        code = code.replace("nan", f"({base_score:.8f})")
        print(f"[FIX] 替换 {n_nan} 处 nan -> base_score={base_score:.4f}")
    if func_name != "score":
        # 两个模型（scene / noscene）同编进一个组件，函数名不能都叫 score，会链接冲突
        code = re.sub(r"\bscore\b", func_name, code)
    COMP_DIR.mkdir(parents=True, exist_ok=True)
    c_path = COMP_DIR / f"{stem}.c"
    h_path = COMP_DIR / f"{stem}.h"
    banner = (
        "/* === 自动生成 by tools/train_glucose.py —— 请勿手改 === */\n"
        f"/* 输入特征顺序: {', '.join(feature_cols)} */\n\n"
    )
    c_path.write_text(banner + f'#include "{stem}.h"\n\n' + code, encoding="utf-8")
    h_path.write_text(
        "#pragma once\n"
        "/* 自动生成。XGBoost 导出推理函数。\n"
        f" * 输入数组顺序（{len(feature_cols)} 维）: {', '.join(feature_cols)}\n"
        f" * m2cgen 单输出回归签名: double {func_name}(double *input);\n"
        " */\n"
        f"double {func_name}(double *input);\n",
        encoding="utf-8",
    )
    print(f"[EXPORT] -> {c_path}")
    print(f"[EXPORT] -> {h_path}")
    # 打印生成代码的函数签名行，便于核对
    sig = [ln for ln in code.splitlines() if func_name in ln][:3]
    print("[EXPORT] 生成签名预览:", sig)


def main():
    df = load_data()
    X = df[FEATURE_COLS].values.astype(float)
    X_ns = df[FEATURE_COLS_NOSCENE].values.astype(float)
    y = df[TARGET].values.astype(float)

    ridge_preds = loocv(make_ridge, X, y)
    xgb_preds = loocv(make_xgb, X, y)
    xgb_ns_preds = loocv(make_xgb, X_ns, y)

    print("\n================= LOOCV 对比 =================")
    print(f"{'model':<16}{'MAE':>9}{'R2':>9}{'ClarkeA+B':>12}")
    for name, p in [("Ridge", ridge_preds), ("XGBoost", xgb_preds),
                    ("XGBoost(无scene)", xgb_ns_preds)]:
        mae = mean_absolute_error(y, p)
        r2 = r2_score(y, p)
        ab, _ = clarke_ab_ratio(y, p)
        print(f"{name:<16}{mae:>9.2f}{r2:>9.3f}{ab:>11.1f}%")
    print("=============================================")
    print("（Ridge=线性基线，XGBoost=场景条件部署模型，XGBoost(无scene)=\"随机\"栏专用、场景无关模型；A+B 越高越好）\n")

    # 全量重训 + 导出 C（显式 base_score，规避 m2cgen 导出 nan）
    base = float(np.mean(y))
    final = make_xgb(base_score=base)
    final.fit(X, y)

    final_ns = make_xgb(base_score=base)
    final_ns.fit(X_ns, y)

    # 特征重要性（答辩可视化素材）
    imp = sorted(zip(FEATURE_COLS, final.feature_importances_), key=lambda t: -t[1])
    print("[特征重要性 - 场景条件模型]")
    for name, v in imp:
        print(f"  {name:<6} {v:.3f}  {'#' * int(v * 50)}")
    print()

    export_c(final, base, FEATURE_COLS, stem="glucose_model", func_name="score")
    export_c(final_ns, base, FEATURE_COLS_NOSCENE, stem="glucose_model_noscene", func_name="score_noscene")
    print("[DONE] 训练 + 导出完成（场景模型 + 随机栏无scene模型）。下一步：编译 esp32 工程，端上对拍。")


if __name__ == "__main__":
    main()
