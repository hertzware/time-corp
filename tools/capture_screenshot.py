#!/usr/bin/env python3
"""
capture_screenshot.py - Capture pixel-perfect screenshots from the TIME CORP clock over USB Serial.

Usage:
  python3 tools/capture_screenshot.py [--port /dev/cu.usbmodem11301] [--output screenshot.png] [--open]
"""

import argparse
import base64
import glob
import os
import subprocess
import sys
import time
import serial


def find_default_port():
    ports = glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/ttyACM*") + glob.glob("/dev/ttyUSB*")
    if ports:
        return ports[0]
    return None


def main():
    parser = argparse.ArgumentParser(description="Capture screenshot from TIME CORP clock over Serial.")
    parser.add_argument("--port", default=None, help="Serial port (auto-detected if omitted)")
    parser.add_argument("--baud", type=int, default=115200, help="Baud rate (default: 115200)")
    parser.add_argument("--output", "-o", default=None, help="Output image file (default: screenshot_YYYYMMDD_HHMMSS.png or .bmp)")
    parser.add_argument("--open", action="store_true", help="Automatically open image after capturing")
    args = parser.parse_args()

    port = args.port or find_default_port()
    if not port:
        print("Error: No ESP32-S3 serial port found. Please specify --port.")
        sys.exit(1)

    timestamp = time.strftime("%Y%m%d_%H%M%S")
    out_file = args.output or f"screenshot_{timestamp}.bmp"

    print(f"Connecting to {port} @ {args.baud} baud...")
    try:
        ser = serial.Serial(port, args.baud, timeout=0.1)
    except Exception as e:
        print(f"Error opening serial port: {e}")
        sys.exit(1)

    time.sleep(0.5)
    ser.reset_input_buffer()

    print("Sending SCREENSHOT command...")
    ser.write(b"SCREENSHOT\n")
    ser.flush()

    b64_data = ""
    capturing = False
    start_time = time.time()
    timeout = 10.0

    print("Waiting for screen data...")
    while time.time() - start_time < timeout:
        line = ser.readline().decode("utf-8", errors="ignore").strip()
        if not line:
            continue

        if "===SCREENSHOT_BEGIN===" in line:
            capturing = True
            b64_data = ""
            print("Receiving frame data...")
            continue
        elif "===SCREENSHOT_END===" in line:
            capturing = False
            break

        if capturing:
            b64_data += line

    ser.close()

    if not b64_data:
        print("Error: Timed out waiting for screenshot stream.")
        sys.exit(1)

    try:
        bmp_bytes = base64.b64decode(b64_data)
    except Exception as e:
        print(f"Error decoding base64 data: {e}")
        sys.exit(1)

    # Save to file
    with open(out_file, "wb") as f:
        f.write(bmp_bytes)

    print(f"Screenshot saved successfully: {out_file} ({len(bmp_bytes)} bytes)")

    # Attempt to convert to PNG if Pillow is installed and requested filename ends with .png
    if out_file.lower().endswith(".png"):
        try:
            from PIL import Image
            import io
            img = Image.open(io.BytesIO(bmp_bytes))
            img.save(out_file, format="PNG")
            print(f"Converted to PNG: {out_file}")
        except ImportError:
            pass

    if args.open or "--open" in sys.argv:
        if sys.platform == "darwin":
            subprocess.run(["open", out_file])
        elif sys.platform.startswith("linux"):
            subprocess.run(["xdg-open", out_file])
        elif sys.platform == "win32":
            os.startfile(out_file)


if __name__ == "__main__":
    main()
