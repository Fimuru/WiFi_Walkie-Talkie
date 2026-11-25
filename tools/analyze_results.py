#!/usr/bin/env python3
"""
analyze_results.py
Membaca seluruh file CSV hasil serial_logger.py (PING_SUMMARY dan/atau STAT),
menghitung ringkasan PDR, RTT, RSSI, audio packet loss, dan underrun, lalu
menyimpan tabel ringkasan (CSV & Markdown) serta grafik perbandingan (PNG).

Contoh pemakaian:
  python tools/analyze_results.py --input-dir logs --output-dir results
"""

import argparse
import csv
import glob
import os
import statistics
import sys
from collections import defaultdict
from typing import Dict, List, Tuple


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Analisis hasil uji lapangan Walkie-Talkie ESP32 (ESP-NOW vs UDP)."
    )
    parser.add_argument("--input-dir", required=True, help="Folder berisi file CSV dari serial_logger.py")
    parser.add_argument("--output-dir", default="results", help="Folder output tabel & grafik")
    return parser.parse_args()


def safe_float(val: str, default: float = 0.0) -> float:
    try:
        return float(val)
    except (ValueError, TypeError):
        return default


def safe_int(val: str, default: int = 0) -> int:
    try:
        return int(float(val))
    except (ValueError, TypeError):
        return default


def load_records(input_dir: str):
    files = sorted(glob.glob(os.path.join(input_dir, "*.csv")))
    if not files:
        print(f"Tidak ada file *.csv di folder: {input_dir}", file=sys.stderr)
        return {}, {}

    # Key: (condition, distance_m, mode)
    ping_groups: Dict[Tuple[str, float, str], List[dict]] = defaultdict(list)
    stat_groups: Dict[Tuple[str, float, str], List[dict]] = defaultdict(list)

    for path in files:
        with open(path, "r", encoding="utf-8", newline="") as f:
            reader = csv.DictReader(f)
            for row in reader:
                rtype = (row.get("record_type") or "").strip()
                cond = (row.get("condition") or "LOS").strip().upper()
                dist = safe_float(row.get("distance_m", "0"))
                mode = (row.get("session_mode") or row.get("c1") or "").strip().upper()

                if rtype == "PING_SUMMARY":
                    # c1=mode, c2=sent, c3=received, c4=tx_fail, c5=pdr_pct,
                    # c6=rtt_avg, c7=rtt_min, c8=rtt_p95, c9=rtt_max, c10=rssi_avg
                    mode = (row.get("c1") or mode).strip().upper()
                    ping_groups[(cond, dist, mode)].append({
                        "sent": safe_int(row.get("c2", "0")),
                        "received": safe_int(row.get("c3", "0")),
                        "tx_fail": safe_int(row.get("c4", "0")),
                        "pdr_pct": safe_float(row.get("c5", "0")),
                        "rtt_avg": safe_float(row.get("c6", "0")),
                        "rtt_min": safe_float(row.get("c7", "0")),
                        "rtt_p95": safe_float(row.get("c8", "0")),
                        "rtt_max": safe_float(row.get("c9", "0")),
                        "rssi_avg": safe_float(row.get("c10", "0")),
                    })
                elif rtype == "STAT":
                    # c1=ms, c2=mode, c3=state, c4=rx_pkts, c5=lost,
                    # c6=underruns, c7=rssi, c8=tx_pkts, c9=tx_fail
                    mode = (row.get("c2") or mode).strip().upper()
                    stat_groups[(cond, dist, mode)].append({
                        "rx_pkts": safe_int(row.get("c4", "0")),
                        "lost": safe_int(row.get("c5", "0")),
                        "underruns": safe_int(row.get("c6", "0")),
                        "rssi": safe_int(row.get("c7", "0")),
                        "tx_pkts": safe_int(row.get("c8", "0")),
                        "tx_fail": safe_int(row.get("c9", "0")),
                        "file": path,
                    })

    return ping_groups, stat_groups


def summarize(ping_groups, stat_groups) -> List[dict]:
    all_keys = sorted(set(ping_groups.keys()) | set(stat_groups.keys()))
    rows = []

    for cond, dist, mode in all_keys:
        p_list = ping_groups.get((cond, dist, mode), [])
        s_list = stat_groups.get((cond, dist, mode), [])

        pdr = statistics.mean(x["pdr_pct"] for x in p_list) if p_list else None
        rtt_avg = statistics.mean(x["rtt_avg"] for x in p_list) if p_list else None
        rtt_p95 = statistics.mean(x["rtt_p95"] for x in p_list) if p_list else None
        rssi_vals = [x["rssi_avg"] for x in p_list if x["rssi_avg"] != 0]

        audio_loss_pct = None
        total_underruns = None
        if s_list:
            # Karena counter STAT bersifat kumulatif per file, ambil nilai terakhir per file
            by_file: Dict[str, dict] = {}
            for s in s_list:
                by_file[s["file"]] = s
                if s["rssi"] != 0:
                    rssi_vals.append(float(s["rssi"]))
            tot_rx = sum(v["rx_pkts"] for v in by_file.values())
            tot_lost = sum(v["lost"] for v in by_file.values())
            total_underruns = sum(v["underruns"] for v in by_file.values())
            if tot_rx + tot_lost > 0:
                audio_loss_pct = 100.0 * tot_lost / (tot_rx + tot_lost)

        rssi_avg = statistics.mean(rssi_vals) if rssi_vals else None

        rows.append({
            "condition": cond,
            "distance_m": dist,
            "mode": mode,
            "pdr_pct": pdr,
            "rtt_avg_ms": rtt_avg,
            "rtt_p95_ms": rtt_p95,
            "rssi_avg_dbm": rssi_avg,
            "audio_loss_pct": audio_loss_pct,
            "underruns": total_underruns,
        })

    return rows


def fmt(val, digits=2) -> str:
    if val is None:
        return "-"
    if isinstance(val, int):
        return str(val)
    return f"{val:.{digits}f}"


def write_tables(rows: List[dict], output_dir: str) -> None:
    csv_path = os.path.join(output_dir, "summary_table.csv")
    md_path = os.path.join(output_dir, "summary_table.md")

    fieldnames = [
        "condition", "distance_m", "mode", "pdr_pct",
        "rtt_avg_ms", "rtt_p95_ms", "rssi_avg_dbm", "audio_loss_pct", "underruns"
    ]
    with open(csv_path, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames)
        w.writeheader()
        for r in rows:
            w.writerow({k: ("" if r[k] is None else r[k]) for k in fieldnames})

    lines = [
        "# Ringkasan Hasil Uji Lapangan (ESP-NOW vs Wi-Fi UDP)\n",
        "| Kondisi | Jarak (m) | Mode | PDR (%) | RTT Avg (ms) | RTT p95 (ms) | RSSI Avg (dBm) | Audio Loss (%) | Underrun |",
        "| :---: | :---: | :--- | :---: | :---: | :---: | :---: | :---: | :---: |",
    ]
    for r in rows:
        lines.append(
            f"| {r['condition']} | {fmt(r['distance_m'], 1)} | {r['mode']} | "
            f"{fmt(r['pdr_pct'])} | {fmt(r['rtt_avg_ms'])} | {fmt(r['rtt_p95_ms'])} | "
            f"{fmt(r['rssi_avg_dbm'], 1)} | {fmt(r['audio_loss_pct'])} | {fmt(r['underruns'])} |"
        )
    with open(md_path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")

    print(f"Tabel CSV disimpan : {csv_path}")
    print(f"Tabel MD  disimpan : {md_path}")
    print("\n" + "\n".join(lines[1:]))


def generate_plots(rows: List[dict], output_dir: str) -> None:
    try:
        import matplotlib.pyplot as plt  # type: ignore
    except ImportError:
        print("\nCatatan: 'matplotlib' tidak terpasang, pembuatan grafik PNG dilewati.")
        return

    metrics = [
        ("pdr_pct", "Packet Delivery Ratio (%)", "pdr_vs_distance.png", "PDR vs Jarak"),
        ("rtt_avg_ms", "RTT Rata-rata (ms)", "rtt_vs_distance.png", "RTT Rata-rata vs Jarak"),
        ("rssi_avg_dbm", "RSSI Rata-rata (dBm)", "rssi_vs_distance.png", "RSSI vs Jarak"),
    ]

    for key, ylabel, filename, title in metrics:
        series: Dict[Tuple[str, str], List[Tuple[float, float]]] = defaultdict(list)
        for r in rows:
            if r[key] is not None:
                series[(r["mode"], r["condition"])].append((r["distance_m"], float(r[key])))

        if not series:
            continue

        plt.figure(figsize=(8, 4.8))
        for (mode, cond), pts in sorted(series.items()):
            pts.sort(key=lambda t: t[0])
            xs = [p[0] for p in pts]
            ys = [p[1] for p in pts]
            style = "-o" if cond == "LOS" else "--s"
            plt.plot(xs, ys, style, linewidth=2, markersize=6, label=f"{mode} ({cond})")

        plt.title(f"{title}: ESP-NOW vs Wi-Fi UDP")
        plt.xlabel("Jarak (meter)")
        plt.ylabel(ylabel)
        plt.grid(True, linestyle=":", alpha=0.6)
        plt.legend()
        plt.tight_layout()

        out_path = os.path.join(output_dir, filename)
        plt.savefig(out_path, dpi=150)
        plt.close()
        print(f"Grafik disimpan    : {out_path}")


def main() -> int:
    args = parse_args()
    os.makedirs(args.output_dir, exist_ok=True)

    ping_groups, stat_groups = load_records(args.input_dir)
    rows = summarize(ping_groups, stat_groups)
    if not rows:
        print("Tidak ada data STAT atau PING_SUMMARY yang dapat dianalisis.", file=sys.stderr)
        return 1

    write_tables(rows, args.output_dir)
    generate_plots(rows, args.output_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
