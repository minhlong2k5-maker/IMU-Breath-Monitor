"""Phân tích số liệu cho báo cáo (cần numpy, matplotlib: dùng python của máy, không phải python của pio).
  python tools/phan_tich.py sosanh logs/a.csv [logs/b.csv ...] [--don-vi rpm] [--nguong 5]
        cột mach, maydo (lệnh sweep, compare) -> ME, MAE, RMSE, MAPE, hồi quy, Bland-Altman + hình
  python tools/phan_tich.py ablation logs/a.csv logs/b.csv
        hai cấu hình đo ở cùng các mức theo cùng thứ tự -> so |sai số| từng cặp (Wilcoxon, paired t)
  python tools/phan_tich.py buoc logs/a.csv [logs/b.csv ...]
        đường cong từ "step <rpm> 1" -> vẽ chồng
Hình lưu cạnh file CSV đầu tiên."""
import argparse
import math
import sys
from pathlib import Path

import numpy as np


def load(path):
    rows = [l.strip() for l in Path(path).read_text(encoding="utf-8").splitlines() if l.strip() and not l.startswith("#")]
    data = np.array([[float(x) for x in r.split(",")] for r in rows[1:]])
    return dict(zip(rows[0].split(","), data.T))


def t_cdf(t, df):
    """Phân bố Student: tích phân số từ 0 tới |t| theo biến góc, không cần scipy."""
    a = np.linspace(0, math.atan(abs(t) / math.sqrt(df)), 20001)
    y = np.cos(a) ** (df - 1)
    half = math.exp(math.lgamma((df + 1) / 2) - math.lgamma(df / 2)) / math.sqrt(math.pi) * float(np.sum((y[1:] + y[:-1]) / 2 * np.diff(a)))
    return 0.5 + math.copysign(half, t)


def t_crit(df, p=0.975):
    lo, hi = 0.0, 700.0
    for _ in range(60):
        mid = (lo + hi) / 2
        lo, hi = (mid, hi) if t_cdf(mid, df) < p else (lo, mid)
    return lo


def line(x, y):
    """Hồi quy y = a + b.x, kèm nửa khoảng tin cậy 95 % của b."""
    sxx = np.sum((x - x.mean()) ** 2)
    if len(x) < 3 or sxx == 0:
        return math.nan, math.nan, math.nan
    b = np.sum((x - x.mean()) * (y - y.mean())) / sxx
    a = y.mean() - b * x.mean()
    return a, b, t_crit(len(x) - 2) * math.sqrt(np.sum((y - a - b * x) ** 2) / (len(x) - 2) / sxx)


def agreement(y, r):
    e, n = y - r, len(y)
    sd = e.std(ddof=1)
    t = t_crit(n - 1)
    a, b, db = line(r, y)
    _, pb, dpb = line((y + r) / 2, e)
    return {"n": n, "ME": e.mean(), "MAE": np.abs(e).mean(), "RMSE": math.sqrt(np.mean(e ** 2)),
            "MAPE": 100 * np.mean(np.abs(e / r)) if np.all(r != 0) else math.nan, "max": np.abs(e).max(), "sd": sd,
            "low": e.mean() - 1.96 * sd, "high": e.mean() + 1.96 * sd,
            "ci_me": t * sd / math.sqrt(n), "ci_loa": t * sd * math.sqrt(1 / n + 1.96 ** 2 / (2 * (n - 1))),
            "a": a, "b": b, "db": db, "r": np.corrcoef(y, r)[0, 1], "pb": pb, "dpb": dpb}


def wilcoxon(d):
    """Signed-rank hai phía, phân bố chính xác (quy hoạch động trên hạng x2 để hạng trùng vẫn là số nguyên)."""
    d = d[d != 0]
    if len(d) == 0:
        return 1.0
    m = np.abs(d)
    rank2 = np.array([2 * np.sum(m < x) + np.sum(m == x) + 1 for x in m], dtype=int)
    ways = np.zeros(rank2.sum() + 1)
    ways[0] = 1
    for k in rank2:
        ways[k:] = ways[k:] * 0.5 + ways[:-k] * 0.5
        ways[:k] *= 0.5
    w = rank2[d > 0].sum()
    return min(1.0, 2 * min(ways[:w + 1].sum(), ways[w:].sum()))


def paired_t(d):
    sd = d.std(ddof=1)
    if sd == 0:
        return 1.0 if d.mean() == 0 else 0.0
    return 2 * (1 - t_cdf(abs(d.mean() / sd * math.sqrt(len(d))), len(d) - 1))


def plt():
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as p
    return p


def save(fig, path, name):
    out = Path(path).with_name(Path(path).stem + name)
    fig.tight_layout()
    fig.savefig(out, dpi=200)
    print(f"Hình: {out}")


def cmd_sosanh(a):
    sets = [load(f) for f in a.files]
    y, r = (np.concatenate([s[k] for s in sets]) for k in ("mach", "maydo"))
    if len(y) < 3:
        sys.exit("Cần ít nhất 3 cặp số")
    s, u = agreement(y, r), a.don_vi
    print(f"n = {s['n']} cặp" + ("  (đề tài đòi tối thiểu 100)" if s["n"] < 100 else ""))
    print(f"ME = {s['ME']:.4g} ± {s['ci_me']:.2g} {u} (KTC 95 %)   MAE = {s['MAE']:.4g}   RMSE = {s['RMSE']:.4g}   max = {s['max']:.4g} {u}   MAPE = {s['MAPE']:.3g} %")
    print(f"Giới hạn đồng thuận 95 %: {s['low']:.4g} .. {s['high']:.4g} {u} (mỗi giới hạn ± {s['ci_loa']:.2g})")
    print(f"Hồi quy: mạch = {s['a']:.4g} + ({s['b']:.5g} ± {s['db']:.2g}) x máy đo,  R² = {s['r'] ** 2:.6f}")
    print("Sai lệch tỉ lệ: " + ("CÓ, sai số đổi theo độ lớn" if abs(s["pb"]) > s["dpb"] else "không thấy") + f" (độ dốc {s['pb']:.3g} ± {s['dpb']:.2g})")
    if a.nguong:
        print("Ngưỡng khai báo trước ±%g %s: %s" % (a.nguong, u, "ĐẠT" if max(abs(s["low"]), abs(s["high"])) <= a.nguong else "KHÔNG ĐẠT"))
    p = plt()
    fig, (x1, x2) = p.subplots(1, 2, figsize=(10, 4.2))
    ends = [min(y.min(), r.min()), max(y.max(), r.max())]
    x1.plot(ends, ends, "k--", lw=1, label="y = r")
    x1.plot(r, y, "o", ms=4, alpha=0.7)
    x1.set(xlabel=f"Máy đo chuẩn ({u})", ylabel=f"Mạch ({u})")
    x1.legend()
    x2.plot((y + r) / 2, y - r, "o", ms=4, alpha=0.7)
    for v, ci, st in ((s["ME"], s["ci_me"], "-"), (s["low"], s["ci_loa"], "--"), (s["high"], s["ci_loa"], "--")):
        x2.axhline(v, color="C3", ls=st, lw=1)
        x2.axhspan(v - ci, v + ci, color="C3", alpha=0.12, lw=0)
        x2.annotate(f"{v:.3g}", (1, v), xycoords=("axes fraction", "data"), xytext=(3, 0), textcoords="offset points", va="center")
    x2.set(xlabel=f"Trung bình hai phép đo ({u})", ylabel=f"Mạch − máy đo ({u})", title=f"Bland–Altman, n = {s['n']}")
    save(fig, a.files[0], "_bland_altman.png")


def cmd_ablation(a):
    if len(a.files) != 2:
        sys.exit("Cần đúng 2 file")
    sets = [load(f) for f in a.files]
    if len(sets[0]["mach"]) != len(sets[1]["mach"]):
        sys.exit("Hai file phải có cùng số dòng, cùng thứ tự các mức đo")
    e = [np.abs(s["mach"] - s["maydo"]) for s in sets]
    d = e[0] - e[1]
    if len(d) < 3:
        sys.exit("Cần ít nhất 3 cặp")
    for f, x in zip(a.files, e):
        print(f"{Path(f).stem}: MAE = {x.mean():.4g} (SD {x.std(ddof=1):.3g})")
    sd = d.std(ddof=1)
    print(f"Hiệu |sai số| = {d.mean():.4g}, n = {len(d)}, Wilcoxon p = {wilcoxon(d):.4g}, paired t p = {paired_t(d):.4g}, "
          f"Cohen dz = {d.mean() / sd if sd else math.nan:.3g}")


def cmd_buoc(a):
    p = plt()
    fig, (x1, x2) = p.subplots(2, 1, sharex=True, figsize=(7, 5.5))
    for f in a.files:
        s = load(f)
        x1.plot(s["ms"] / 1000, s["rpm"], lw=1.2, label=Path(f).stem)
        x2.plot(s["ms"] / 1000, s["A"], lw=1)
    x1.plot(s["ms"] / 1000, s["rpm_dat"], "k--", lw=1, label="đặt")
    x1.set(ylabel="Tốc độ (rpm)")
    x1.legend()
    x2.set(xlabel="Thời gian (s)", ylabel="Dòng (A)")
    save(fig, a.files[0], "_buoc.png")


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("viec", choices=["sosanh", "ablation", "buoc"])
    ap.add_argument("files", nargs="+")
    ap.add_argument("--don-vi", default="")
    ap.add_argument("--nguong", type=float, help="ngưỡng chấp nhận, phải chọn TRƯỚC khi đo")
    a = ap.parse_args()
    globals()[f"cmd_{a.viec}"](a)


if __name__ == "__main__":
    main()
