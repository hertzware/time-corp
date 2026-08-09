#!/usr/bin/env python3
"""
TIME CORP - ESP32-S3 Serial Monitor & Reset Tool
Auto-detects USB serial connections, triggers DTR/RTS hardware resets,
and monitors real-time ESP32 logs.
"""

import sys
import os
import glob
import time
import argparse

# Dynamically append macOS user site-packages paths to resolve pyserial paths
for user_site in glob.glob(os.path.expanduser('~/Library/Python/3.*/lib/python/site-packages')):
    if user_site not in sys.path:
        sys.path.append(user_site)

try:
    import serial
except ImportError:
    print("=" * 60)
    print(" ERROR: 'pyserial' library is not installed on your system.")
    print("=" * 60)
    print(" To install the required dependency, run:")
    print("   pip install pyserial")
    print("=" * 60)
    sys.exit(1)

BANNER = """
============================================================
           TIME CORP - SERIAL MONITOR UTILITY
============================================================
"""

def find_serial_port():
    # Detect typical macOS/Linux ports
    ports = glob.glob('/dev/cu.usbmodem*') + glob.glob('/dev/cu.usbserial*') + glob.glob('/dev/ttyUSB*') + glob.glob('/dev/ttyACM*')
    if ports:
        return ports[0]
    return None

def main():
    parser = argparse.ArgumentParser(
        description="TIME CORP ESP32-S3 Serial Monitor & Reset Tool.",
        epilog="Example:\n  ./tools/monitor.py -p /dev/cu.usbmodem21101 -b 115200\n  ./tools/monitor.py --no-reset",
        formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument(
        "-p", "--port", 
        help="Specify the target serial port device. If omitted, the utility scans and auto-selects the first active ESP32 interface."
    )
    parser.add_argument(
        "-b", "--baud", 
        type=int, 
        default=115200, 
        help="Baud rate for serial communication (default: 115200)."
    )
    parser.add_argument(
        "-r", "--no-reset", 
        action="store_true", 
        help="Disable the automatic DTR/RTS hardware reset when opening the connection."
    )
    parser.add_argument(
        "-v", "--verbose", 
        action="store_true", 
        help="Enable verbose output (prints extra connection details)."
    )
    
    args = parser.parse_args()
    
    print(BANNER)
    
    port = args.port
    if not port:
        if args.verbose:
            print("No port specified. Scanning available USB CDC interfaces...")
        port = find_serial_port()
        if not port:
            print("[-] Error: No ESP32 serial interfaces found.")
            print("\nAvailable USB interfaces currently connected to your Mac:")
            interfaces = glob.glob('/dev/cu.*')
            if interfaces:
                for p in interfaces:
                    print(f"  * {p}")
            else:
                print("  (None found)")
            print("\nTroubleshooting:")
            print("  1. Verify the board is plugged in.")
            print("  2. Ensure you are using a data-cable (not power-only).")
            print("  3. Press the hardware RESET button on the back of the board.")
            sys.exit(1)
            
    print(f"[+] Targeting port: {port}")
    print(f"[+] Baud rate:      {args.baud}")
    
    try:
        # Open port without read timeout to utilize OS blocking reads (extremely stable)
        s = serial.Serial(port, args.baud)
    except Exception as e:
        print(f"[-] Error: Connection failed to open {port}: {e}")
        sys.exit(1)
        
    if not args.no_reset:
        print("[*] Triggering hardware reset (DTR=Low, RTS=High)...")
        s.dtr = False
        s.rts = True
        time.sleep(0.1)
        s.dtr = True
        time.sleep(0.5)
        
    print("\n[+] Connection opened. Listening... (Press Ctrl+C to terminate)")
    print("-" * 60)
    
    try:
        while True:
            # Blocks natively in OS kernel driver wait state; 100% stable
            line = s.readline().decode('utf-8', errors='ignore')
            sys.stdout.write(line)
            sys.stdout.flush()
    except KeyboardInterrupt:
        print("\n\n[-] Monitor stopped by user.")
    finally:
        s.close()
        print("[+] Serial port connection closed.")

if __name__ == "__main__":
    main()
