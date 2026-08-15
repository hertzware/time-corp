#!/usr/bin/env python3
"""
Capture TIME CORP voice PCM from serial and write a WAV file.

The firmware dumps the exact base64 audio payload sent to Google STT between:
  ===VOICE_CAPTURE_BEGIN===
  ...
  ===VOICE_B64===
  <base64>
  ===VOICE_CAPTURE_END===

Usage:
  ./tools/capture_voice.py
  ./tools/capture_voice.py -o scratch/voice_capture.wav --play
"""

from __future__ import annotations

import argparse
import base64
import glob
import os
import struct
import sys
import time
import wave

for user_site in glob.glob(os.path.expanduser("~/Library/Python/3.*/lib/python/site-packages")):
    if user_site not in sys.path:
        sys.path.append(user_site)

try:
    import serial
except ImportError:
    print("ERROR: pyserial is required. Install with: pip install pyserial")
    sys.exit(1)


def find_serial_port() -> str | None:
    ports = (
        glob.glob("/dev/cu.usbmodem*")
        + glob.glob("/dev/cu.usbserial*")
        + glob.glob("/dev/ttyUSB*")
        + glob.glob("/dev/ttyACM*")
    )
    return ports[0] if ports else None


def write_wav(path: str, pcm: bytes, sample_rate: int, channels: int = 1) -> None:
    with wave.open(path, "wb") as wf:
        wf.setnchannels(channels)
        wf.setsampwidth(2)  # s16le
        wf.setframerate(sample_rate)
        wf.writeframes(pcm)


def analyze_pcm(pcm: bytes) -> dict:
    if len(pcm) < 2:
        return {"samples": 0, "peak": 0, "rms": 0.0, "non_zero": 0}
    n = len(pcm) // 2
    peak = 0
    sum_sq = 0.0
    non_zero = 0
    for i in range(n):
        (sample,) = struct.unpack_from("<h", pcm, i * 2)
        a = abs(sample)
        if a > peak:
            peak = a
        if sample != 0:
            non_zero += 1
        sum_sq += float(sample) * float(sample)
    rms = (sum_sq / n) ** 0.5
    return {
        "samples": n,
        "peak": peak,
        "rms": rms,
        "non_zero": non_zero,
        "non_zero_pct": 100.0 * non_zero / n if n else 0.0,
        "duration_s": n / 24000.0,  # overwritten by caller with real rate
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Capture TIME CORP voice dump to WAV")
    parser.add_argument("-p", "--port", help="Serial port (auto-detect if omitted)")
    parser.add_argument("-b", "--baud", type=int, default=115200)
    parser.add_argument(
        "-o",
        "--output",
        default="scratch/voice_capture.wav",
        help="Output WAV path (default: scratch/voice_capture.wav)",
    )
    parser.add_argument("--no-reset", action="store_true", help="Do not toggle DTR/RTS reset")
    parser.add_argument("--play", action="store_true", help="Play WAV with afplay after capture")
    parser.add_argument(
        "--skip-google-wait",
        action="store_true",
        help="Exit right after WAV is written (don't wait for STT logs)",
    )
    args = parser.parse_args()

    port = args.port or find_serial_port()
    if not port:
        print("No serial port found. Plug in the board or pass -p /dev/cu.usbmodemXXX")
        return 1

    out_path = args.output
    os.makedirs(os.path.dirname(out_path) or ".", exist_ok=True)

    print("=" * 60)
    print(" TIME CORP — VOICE CAPTURE")
    print("=" * 60)
    print(f"[+] Port:   {port}")
    print(f"[+] Output: {out_path}")
    print("[*] Long-press the screen and speak after the device boots.")
    print("-" * 60)

    ser = serial.Serial(port, args.baud, timeout=0.2)
    if not args.no_reset:
        ser.dtr = False
        ser.rts = True
        time.sleep(0.1)
        ser.dtr = True
        time.sleep(0.5)

    collecting = False
    in_b64 = False
    meta: dict[str, str] = {}
    b64_parts: list[str] = []

    try:
        while True:
            raw = ser.readline()
            if not raw:
                continue
            try:
                line = raw.decode("utf-8", errors="ignore").rstrip("\r\n")
            except Exception:
                continue

            # Mirror device logs until capture starts filling b64
            if not in_b64:
                print(line)

            if line.strip() == "===VOICE_CAPTURE_BEGIN===":
                collecting = True
                in_b64 = False
                meta = {}
                b64_parts = []
                print("[*] Voice capture started...")
                continue

            if collecting and not in_b64:
                if line.strip() == "===VOICE_B64===":
                    in_b64 = True
                    print("[*] Receiving base64 audio (may take ~10s)...")
                    continue
                if "=" in line:
                    key, _, val = line.partition("=")
                    meta[key.strip()] = val.strip()
                continue

            if in_b64:
                if line.strip() == "===VOICE_CAPTURE_END===":
                    b64 = "".join(b64_parts).strip()
                    sample_rate = int(meta.get("rate", "24000"))
                    channels = int(meta.get("channels", "1"))
                    expected_bytes = int(meta.get("bytes", "0") or "0")

                    print(f"[*] Decoding {len(b64)} base64 chars...")
                    try:
                        pcm = base64.b64decode(b64, validate=False)
                    except Exception as exc:
                        print(f"[-] Base64 decode failed: {exc}")
                        return 1

                    write_wav(out_path, pcm, sample_rate, channels)
                    stats = analyze_pcm(pcm)
                    stats["duration_s"] = stats["samples"] / float(sample_rate) if sample_rate else 0.0

                    print("-" * 60)
                    print(f"[+] Wrote {out_path}")
                    print(f"    rate={sample_rate} Hz  channels={channels}")
                    print(f"    pcm_bytes={len(pcm)} (expected {expected_bytes})")
                    print(
                        f"    samples={stats['samples']}  duration={stats['duration_s']:.2f}s"
                    )
                    print(
                        f"    peak={stats['peak']}  rms={stats['rms']:.1f}  "
                        f"non_zero={stats['non_zero']}/{stats['samples']} "
                        f"({stats['non_zero_pct']:.1f}%)"
                    )
                    if stats["peak"] < 50:
                        print("[!] Near-silence — mic/I2S path is wrong.")
                    elif stats["non_zero_pct"] < 30:
                        print("[!] Sparse non-zero samples — likely framing/clock issue, not clean speech.")
                    else:
                        print("[+] Energy looks continuous enough to audition.")

                    raw_path = os.path.splitext(out_path)[0] + ".pcm"
                    with open(raw_path, "wb") as f:
                        f.write(pcm)
                    print(f"[+] Also wrote raw PCM: {raw_path}")

                    if args.play:
                        print("[*] Playing with afplay...")
                        os.system(f'afplay "{out_path}"')

                    if args.skip_google_wait:
                        return 0

                    print("[*] Capture done. Watching remaining STT logs (Ctrl+C to exit)...")
                    collecting = False
                    in_b64 = False
                    continue

                # Base64 payload may arrive split across lines or as long chunks
                b64_parts.append(line.strip())
                if sum(len(p) for p in b64_parts) % 8192 < 100:
                    got = sum(len(p) for p in b64_parts)
                    print(f"    ... {got} chars", flush=True)

    except KeyboardInterrupt:
        print("\n[-] Stopped.")
    finally:
        ser.close()

    return 0


if __name__ == "__main__":
    sys.exit(main())
