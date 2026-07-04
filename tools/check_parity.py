r"""
check_parity.py —— PC 侧数值对拍：Python 模型 vs 导出的 C score()

原理：端上 ESP32 跑的就是 glucose_model.c 里这同一个 score()。
      在 PC 用 gcc 编译它，喂相同样本，和 Python 的 model.predict 比对。
      最大误差极小 → 证明 m2cgen 导出正确，端上推理 = 训练模型。

依赖：gcc（MinGW）在 PATH。
用法（PowerShell）：
    python D:\Desktop\project\tools\check_parity.py
"""
import subprocess
import tempfile
from pathlib import Path
import numpy as np
import train_glucose as tg

N_CASES = 12


def check_one(label, feature_cols, model_c_name, func_name, df, y, base):
    X = df[feature_cols].values.astype(float)
    model = tg.make_xgb(base_score=base)
    model.fit(X, y)  # 与 train_glucose.py 导出的 final 同配置（含 base_score）

    idx = np.linspace(0, len(X) - 1, N_CASES).astype(int)
    Xs = X[idx]
    py_pred = model.predict(Xs).astype(float)

    ndim = len(feature_cols)
    rows = ",\n".join("{" + ",".join(f"{v:.6f}" for v in r) + "}" for r in Xs)
    c_main = f"""#include <stdio.h>
double {func_name}(double * input);
int main(void) {{
    double X[{N_CASES}][{ndim}] = {{
{rows}
    }};
    for (int i = 0; i < {N_CASES}; i++) printf("%.6f\\n", {func_name}(X[i]));
    return 0;
}}
"""
    tmp = Path(tempfile.mkdtemp())
    main_c = tmp / "parity_main.c"
    main_c.write_text(c_main, encoding="utf-8")
    exe = tmp / "parity.exe"
    model_c = tg.COMP_DIR / model_c_name

    cmd = ["gcc", str(main_c), str(model_c), "-I", str(tg.COMP_DIR),
           "-O2", "-lm", "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print(f"[ERR] {label}: gcc 编译失败:\n", r.stderr)
        return False
    out = subprocess.run([str(exe)], capture_output=True, text=True)
    c_pred = np.array([float(x) for x in out.stdout.split()])

    print(f"\n=== {label}（{model_c_name} :: {func_name}）===")
    print(f"{'#':>3}{'Python':>12}{'C':>12}{'|diff|':>10}")
    diffs = np.abs(py_pred - c_pred)
    for i in range(N_CASES):
        print(f"{i:>3}{py_pred[i]:>12.4f}{c_pred[i]:>12.4f}{diffs[i]:>10.5f}")
    print("-" * 37)
    print(f"max |diff| = {diffs.max():.6f} mg/dL")
    ok = diffs.max() < 0.1
    if ok:
        print(f"[PASS] {label}: 端上 C 推理 == Python 模型（误差 < 0.1 mg/dL，远小于血糖精度）")
    else:
        print(f"[WARN] {label}: 误差偏大，需检查特征顺序/类型")
    return ok


def main():
    df = tg.load_data()
    y = df[tg.TARGET].values.astype(float)
    base = float(np.mean(y))

    ok1 = check_one("场景条件模型", tg.FEATURE_COLS, "glucose_model.c", "score", df, y, base)
    ok2 = check_one("随机栏-场景无关模型", tg.FEATURE_COLS_NOSCENE, "glucose_model_noscene.c",
                     "score_noscene", df, y, base)

    print("\n" + "=" * 37)
    print("[PASS] 两个模型均对拍通过" if (ok1 and ok2) else "[WARN] 有模型对拍未通过，见上方详情")


if __name__ == "__main__":
    main()
