#!/usr/bin/env python3
"""
serial_logger.py
Merekam output CSV dari ESP32 (baris STAT,... atau PING_SUMMARY,...) ke file CSV
dengan metadata sesi uji (mode, jarak, kondisi LOS/NLOS).

Contoh pemakaian:
  python tools/serial_logger.py --port COM3 --mode ESPNOW --distance 10 --condition LOS --out logs/espnow_10m_los.csv
  python tools/serial_logger.py --port COM3 --mode UDP --distance 20 --condition NLOS --trigger-ping --out logs/udp_20m_nlos.csv
"""

import argparse
import csv
import datetime as dt
import os
import sys
import time


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Rekam log CSV Serial dari ESP32 Walkie-Talkie / Ping Benchmark."
    )
    parser.add_argument("--port", required=True, help="Port serial (mis. COM3 atau /dev/ttyUSB0)")
    parser.add_argument("--baud", type=int, default=115200, help="Baudrate (default: 115200)")
    parser.add_argument("--mode", required=True, choices=["ESPNOW", "UDP", "LOOPBACK"],
                        help="Mode komunikasi sesi uji")
    parser.add_argument("--distance", type=float, required=True, help="Jarak uji dalam meter")
    parser.add_argument("--condition", required=True, choices=["LOS", "NLOS"],
                        help="Kondisi lintasan (LOS atau NLOS)")
    parser.add_argument("--out", required=True, help="Path file CSV output")
    parser.add_argument("--duration", type=float, default=0.0,
                        help="Durasi rekam dalam detik (0 = sampai Ctrl+C atau PING_SUMMARY selesai)")
    parser.add_argument("--trigger-ping", action="store_true",
                        help="Kirim karakter 's' otomatis setelah 2 detik untuk mulai t05/t06")
    return parser.parse_args()


def main() -> int:
    args = parse_args()

    try:
        import serial  # type: ignore
    except ImportError:
        print("ERROR: Library 'pyserial' belum terpasang. Jalankan: pip install -r tools/requirements.txt",
              file=sys.stderr)
        return 1

    out_dir = os.path.dirname(os.path.abspath(args.out))
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)

    file_exists = os.path.isfile(args.out) and os.path.getsize(args.out) > 0

    print(f"Membuka {args.port} @ {args.baud} baud -> {args.out}")
    print(f"Metadata: mode={args.mode}, distance={args.distance} m, condition={args.condition}")
    print("Tekan Ctrl+C untuk berhenti merekam.\n")

    recorded_rows = 0
    start_time = time.monotonic()
    triggered = False

    with serial.Serial(args.port, args.baud, timeout=0.5) as ser, \
            open(args.out, "a", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        if not file_exists:
            writer.writerow([
                "timestamp_iso", "session_mode", "distance_m", "condition", "record_type",
                "c1", "c2", "c3", "c4", "c5", "c6", "c7", "c8", "c9", "c10"
            ])

        try:
            while True:
                elapsed = time.monotonic() - start_time
                if args.duration > 0 and elapsed >= args.duration:
                    print(f"\nDurasi {args.duration:.1f} detik tercapai. Selesai.")
                    break

                if args.trigger_ping and not triggered and elapsed >= 2.0:
                    ser.write(b"s")
                    ser.flush()
                    triggered = True
                    print("[LOGGER] Mengirim perintah 's' untuk memulai benchmark ping...")

                raw = ser.readline()
                if not raw:
                    continue

                line = raw.decode("utf-8", errors="replace").strip()
                if not line:
                    continue
                print(line)

                if line.startswith("STAT,") or line.startswith("PING_SUMMARY,"):
                    parts = line.split(",")
                    # Lewati baris header CSV STAT dari ESP32
                    if len(parts) >= 2 and parts[1] == "ms":
                        continue
                    record_type = parts[0]
                    fields = parts[1:11]
                    while len(fields) < 10:
                        fields.append("")
                    writer.writerow([
                        dt.datetime.now().isoformat(timespec="seconds"),
                        args.mode,
                        args.distance,
                        args.condition,
                        record_type,
                        *fields,
                    ])
                    f.flush()
                    recorded_rows += 1

                    if args.trigger_ping and record_type == "PING_SUMMARY" and args.duration == 0:
                        print("\n[LOGGER] PING_SUMMARY terekam. Selesai.")
                        break
        except KeyboardInterrupt:
            print("\nRekaman dihentikan pengguna.")

    print(f"Total baris data terekam: {recorded_rows} -> {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
