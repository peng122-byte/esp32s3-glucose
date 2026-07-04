r"""
merge_excel_truth.py —— 把设备导出的 6 维特征 CSV 与 Excel 里手填的 CGM 真值
                        按 id 合并，换算 mmol/L -> mg/dL，生成训练用 CSV。

背景（2026/06/21 串口屏重构后的采集流程）：
  - 设备端只存 6 维特征 + 自增 id（不再在屏上填真值），进 Debug 页 dump 出：
        [CSV] id,scene,hr,spo2,to,ta,rh1,rh2
  - 你在 Excel 里按 id 记 CGM 读数（单位 mmol/L）：两列 id, mmol/L
  - 本脚本按 id join，glucose_mgdl = mmol/L * 18，输出对齐 train_glucose.py 的 CSV

用法（PowerShell）：
    python D:\Desktop\project\tools\merge_excel_truth.py ^
        --device device_20260621.csv ^
        --truth  truth_20260621.xlsx

  --device : 设备导出的 6 维 CSV（可带或不带行首 "[CSV] " 前缀，脚本自动清理）
  --truth  : Excel(.xlsx) 或 CSV，含两列 id, mmol/L（列名大小写/别名宽松匹配）
  --out    : 输出路径，缺省 dataset/cleaned/glucose_real_<today>.csv
"""
import argparse
import io
import sys
from datetime import date
from pathlib import Path
import pandas as pd

PROJECT = Path(__file__).resolve().parent.parent
DEFAULT_OUT_DIR = PROJECT / "dataset" / "cleaned"

FEATURE_COLS = ["scene", "hr", "spo2", "to", "ta", "rh1", "rh2"]  # 严格对齐 train_glucose.py
TARGET = "glucose_mgdl"
MMOL_TO_MGDL = 18.0  # 葡萄糖换算系数（精确 18.0182，竞赛用 18 足够）

# mmol/L 人体血糖合理范围，用于揪出"误把 mg/dL 填进来"这类错误（如填了 137 而非 7.6）
MMOL_MIN, MMOL_MAX = 2.0, 30.0


def _strip_csv_prefix(path):
    """读设备 CSV，容忍每行可能带 '[CSV] ' 前缀（直接抓串口 log 未清理的情况）。"""
    raw = Path(path).read_text(encoding="utf-8", errors="ignore").splitlines()
    cleaned = []
    for ln in raw:
        s = ln.strip()
        if not s:
            continue
        if s.startswith("[CSV]"):
            s = s[len("[CSV]"):].strip()
        cleaned.append(s)
    if not cleaned:
        sys.exit(f"[ERR] 设备文件为空: {path}")
    return cleaned


def load_device(path):
    df = pd.read_csv(io.StringIO("\n".join(_strip_csv_prefix(path))))
    df.columns = [c.strip().lower() for c in df.columns]
    need = ["id"] + FEATURE_COLS
    missing = [c for c in need if c not in df.columns]
    if missing:
        sys.exit(f"[ERR] 设备 CSV 缺列 {missing}\n  现有列: {list(df.columns)}\n  需要: {need}")
    return df[need]


def load_truth(path):
    p = Path(path)
    df = pd.read_excel(p) if p.suffix.lower() in (".xlsx", ".xls") else pd.read_csv(p)
    cols = {c.strip().lower(): c for c in df.columns}
    # 列名宽松匹配：id / 编号 / 序号 ; mmol / mmol/L / glucose / 血糖 / 真值
    id_key = next((cols[k] for k in cols if k in ("id", "编号", "序号")), None)
    mmol_key = next((cols[k] for k in cols
                     if "mmol" in k or k in ("glucose", "血糖", "真值")), None)
    if id_key is None or mmol_key is None:
        sys.exit(f"[ERR] 真值表需要 id 列和 mmol/L 列。现有列: {list(df.columns)}")
    out = df[[id_key, mmol_key]].copy()
    out.columns = ["id", "mmol"]
    out = out.dropna(subset=["id", "mmol"])
    out["id"] = out["id"].astype(int)
    out["mmol"] = out["mmol"].astype(float)
    return out


def main():
    ap = argparse.ArgumentParser(description="按 id 合并设备特征与 CGM 真值(mmol/L->mg/dL)")
    ap.add_argument("--device", required=True, help="设备导出的 6 维 CSV")
    ap.add_argument("--truth", required=True, help="Excel/CSV，含 id + mmol/L")
    ap.add_argument("--out", default=None,
                    help="输出 CSV 路径（缺省 dataset/cleaned/glucose_real_<today>.csv）")
    args = ap.parse_args()

    dev = load_device(args.device)
    tru = load_truth(args.truth)
    print(f"[DATA] 设备 {len(dev)} 条 (id {dev['id'].min()}~{dev['id'].max()})")
    print(f"[DATA] 真值 {len(tru)} 条 (id {tru['id'].min()}~{tru['id'].max()})")

    bad = tru[(tru["mmol"] < MMOL_MIN) | (tru["mmol"] > MMOL_MAX)]
    if len(bad):
        print(f"[WARN] {len(bad)} 条 mmol/L 超出合理范围 [{MMOL_MIN},{MMOL_MAX}]，"
              f"疑似误填(如填成了 mg/dL)。id: {list(bad['id'])}")

    merged = dev.merge(tru, on="id", how="inner")

    dev_ids, tru_ids = set(dev["id"]), set(tru["id"])
    only_dev = sorted(dev_ids - tru_ids)
    only_tru = sorted(tru_ids - dev_ids)
    if only_dev:
        print(f"[WARN] {len(only_dev)} 条设备数据没填真值，已丢弃。id: {only_dev}")
    if only_tru:
        print(f"[WARN] {len(only_tru)} 条真值在设备里找不到对应 id，已丢弃。id: {only_tru}")
    if merged.empty:
        sys.exit("[ERR] 没有任何 id 配对成功，检查两边 id 是否一致。")

    merged[TARGET] = (merged["mmol"] * MMOL_TO_MGDL).round(1)
    out_df = merged[["id"] + FEATURE_COLS + [TARGET]].sort_values("id")

    out_path = Path(args.out) if args.out else (
        DEFAULT_OUT_DIR / f"glucose_real_{date.today():%Y%m%d}.csv")
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_df.to_csv(out_path, index=False, encoding="utf-8")

    print(f"\n[OK] 配对 {len(out_df)} 条 -> {out_path}")
    print(f"[OK] 换算: mmol/L x {MMOL_TO_MGDL} = mg/dL  "
          f"(glucose_mgdl 范围 {out_df[TARGET].min():.0f}~{out_df[TARGET].max():.0f})")
    print("\n下一步: 移走 dataset/cleaned/ 里的合成数据(glucose_synthetic_v1.csv)，"
          "再跑 train_glucose.py 重训。")
    print(out_df.head(8).to_string(index=False))


if __name__ == "__main__":
    main()
