# -*- coding: utf-8 -*-
"""诊断 rh2 重要性虚高：近重复泄漏 / 伪相关 / 真信号？ 用法: python tools/diag_rh2.py"""
import pandas as pd, numpy as np
from sklearn.model_selection import LeaveOneOut, GroupKFold
from sklearn.metrics import mean_absolute_error, r2_score
import xgboost as xgb

CSV = r"dataset/cleaned/glucose_real_20260703.csv"
FEATS = ["scene", "hr", "spo2", "to", "ta", "rh1", "rh2"]
df = pd.read_csv(CSV)
y = df["glucose_mgdl"].values.astype(float)
print(f"[DATA] {len(df)} 条, CSV={CSV}\n")

print("=== A. |相关| 与 glucose_mgdl (降序) ===")
corr = df[FEATS].corrwith(df["glucose_mgdl"]).abs().sort_values(ascending=False)
print(corr.round(3).to_string())
print(f"\nrh2 与 scene 的|相关|: {abs(df['rh2'].corr(df['scene'])):.3f}")
print("rh2 按 scene 分层:")
print(df.groupby("scene")["rh2"].agg(["count", "mean", "std"]).round(2).to_string())

groups = df["glucose_mgdl"].round(1).astype(str).values
ng = len(set(groups))
print(f"\n=== 近重复: 独立血糖读数 {ng} 组 / 样本 {len(df)} 条 => 冗余 {len(df)/ng:.1f}x ===")

params = dict(n_estimators=60, max_depth=3, learning_rate=0.15, subsample=0.9,
              colsample_bytree=0.9, reg_lambda=1.0, objective="reg:squarederror",
              verbosity=0, random_state=0)

def evl(feats, mode):
    X = df[feats].values.astype(float)
    pred = np.zeros(len(df))
    sp = LeaveOneOut().split(X) if mode == "loo" else GroupKFold(n_splits=min(5, ng)).split(X, y, groups)
    for tr, te in sp:
        m = xgb.XGBRegressor(**params); m.fit(X[tr], y[tr]); pred[te] = m.predict(X[te])
    return mean_absolute_error(y, pred), r2_score(y, pred)

print("\n=== B+C. CV方式 x 特征集 ===")
print(f"{'特征集':<10}{'LOOCV_R2':>10}{'LOOCV_MAE':>11}{'GroupKF_R2':>12}{'GroupKF_MAE':>13}")
for name, fs in [("全特征", FEATS), ("去rh2", [f for f in FEATS if f != "rh2"]),
                 ("去环境", [f for f in FEATS if f not in ("rh1", "rh2")])]:
    ml, rl = evl(fs, "loo"); mg, rg = evl(fs, "group")
    print(f"{name:<10}{rl:>10.3f}{ml:>11.1f}{rg:>12.3f}{mg:>13.1f}")

print("\n[读法] 全特征GroupKF_R2比LOOCV_R2暴跌=>近重复泄漏; 去rh2/去环境没怎么掉=>rh2伪相关。")
