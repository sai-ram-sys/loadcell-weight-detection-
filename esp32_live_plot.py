"""
esp32_live_plot.py

Reads lines from a serial port (ESP32) that output lines like:
  Weight = 123.45 g   |   Door = OPEN

Parses timestamp, weight (grams) and door state, displays a live-updating plot of weight,
and appends every reading to a CSV file. If the serial port is not available you can switch
to SIMULATION mode to test the plotting locally.

Usage (real device):
  python esp32_live_plot.py --port COM3 --baud 115200 --csv readings.csv

Usage (simulation):
  python esp32_live_plot.py --simulate --csv readings.csv

Requirements (run locally):
  - Python 3.7+
  - pyserial (only for actual device): pip install pyserial
  - matplotlib, pandas, numpy

Behavior:
  - Realtime plot of last N seconds (default 30s).
  - CSV is appended to on each sample; safe on crash.
  - Clean shutdown on Ctrl+C (saves/flushes file).
"""

import argparse
import sys
import time
from collections import deque
from datetime import datetime
import csv
import re
import threading

import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation

# Try to import serial; if not available, we'll fall back to simulation unless user asked for serial explicitly.
try:
    import serial
except Exception:
    serial = None

LINE_REGEX = re.compile(r"Weight\s*=\s*([-+]?[0-9]*\.?[0-9]+)\s*g\s*\|\s*Door\s*=\s*(OPEN|CLOSED)", re.IGNORECASE)

def parse_line(line):
    """Parse a single line of ESP32 serial output. Returns (weight_float, door_bool) or None on parse fail."""
    m = LINE_REGEX.search(line)
    if not m:
        return None
    weight = float(m.group(1))
    door = True if m.group(2).upper() == "OPEN" else False
    return weight, door

class SerialReader(threading.Thread):
    def __init__(self, port, baud, callback, simulate=False, interval=0.3):
        super().__init__(daemon=True)
        self.port = port
        self.baud = baud
        self.callback = callback  # callback(timestamp, weight, door)
        self.simulate = simulate
        self.interval = interval
        self._stop = threading.Event()
        self._ser = None

    def stop(self):
        self._stop.set()
        if self._ser and self._ser.is_open:
            try:
                self._ser.close()
            except Exception:
                pass

    def run(self):
        if self.simulate:
            self._run_simulation()
            return

        if serial is None:
            print("pyserial not installed. Install with: pip install pyserial")
            return

        try:
            self._ser = serial.Serial(self.port, self.baud, timeout=1)
            print(f"Opened serial port {self.port} at {self.baud} baud.")
        except Exception as e:
            print("Failed to open serial port:", e)
            return

        # Read loop
        while not self._stop.is_set():
            try:
                raw = self._ser.readline().decode("utf-8", errors="ignore").strip()
                if not raw:
                    continue
                parsed = parse_line(raw)
                if parsed is None:
                    # not a matching line; print for debugging
                    # print("Unparsed:", raw)
                    continue
                weight, door = parsed
                ts = datetime.now()
                self.callback(ts, weight, door)
            except Exception as e:
                print("Serial read error:", e)
                break

    def _run_simulation(self):
        # Simple simulation: weight is a baseline plus small noise and occasional door toggles
        baseline = 150.0  # grams
        door = False
        t0 = time.time()
        while not self._stop.is_set():
            t = time.time() - t0
            # make weight vary slowly with a sine wave + noise
            weight = baseline + 20.0 * np.sin(0.4 * t) + np.random.normal(scale=2.0)
            # toggle door occasionally
            if np.random.rand() < 0.02:
                door = not door
            ts = datetime.now()
            self.callback(ts, float(weight), bool(door))
            time.sleep(self.interval)

class LiveCSVLogger:
    def __init__(self, csv_path):
        self.csv_path = csv_path
        # Ensure header exists
        try:
            with open(self.csv_path, "a", newline="") as f:
                writer = csv.writer(f)
                if f.tell() == 0:
                    writer.writerow(["timestamp_iso", "timestamp_unix", "weight_g", "door_open"])
        except Exception as e:
            print("Failed to initialize CSV file:", e)
            raise

    def append(self, ts, weight, door):
        try:
            with open(self.csv_path, "a", newline="") as f:
                writer = csv.writer(f)
                writer.writerow([ts.isoformat(), ts.timestamp(), "{:.3f}".format(weight), int(bool(door))])
        except Exception as e:
            print("Failed to append to CSV:", e)

def main():
    p = argparse.ArgumentParser(prog="esp32_live_plot.py")
    p.add_argument("--port", default="COM3", help="Serial port (e.g. COM3 or /dev/ttyUSB0)")
    p.add_argument("--baud", type=int, default=115200, help="Serial baud rate")
    p.add_argument("--csv", default="readings.csv", help="CSV output path")
    p.add_argument("--window", type=float, default=30.0, help="Plot window length in seconds")
    p.add_argument("--simulate", action="store_true", help="Run simulation instead of reading serial")
    p.add_argument("--interval", type=float, default=0.3, help="Expected sampling interval (seconds)")
    args = p.parse_args()

    logger = LiveCSVLogger(args.csv)

    times = deque()
    weights = deque()
    doors = deque()

    maxlen = int(max(10, args.window / max(0.001, args.interval))) * 2  # safe cap
    times = deque(maxlen=maxlen)
    weights = deque(maxlen=maxlen)
    doors = deque(maxlen=maxlen)

    def on_sample(ts, weight, door):
        times.append(ts)
        weights.append(weight)
        doors.append(1 if door else 0)
        logger.append(ts, weight, door)

    reader = SerialReader(args.port, args.baud, on_sample, simulate=args.simulate, interval=args.interval)
    reader.start()

    # Setup matplotlib plot
    plt.ion()
    fig, ax = plt.subplots(figsize=(10, 4))
    line, = ax.plot([], [])
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Weight (g)")
    ax.set_title("Live weight readings")

    # Door state as stem/marker on secondary axis
    ax2 = ax.twinx()
    ax2.set_ylabel("Door (1=open, 0=closed)")
    door_scatter = ax2.scatter([], [], s=30)

    start_time = time.time()

    def update(frame):
        if len(times) == 0:
            return line, door_scatter
        # convert times to seconds relative to last point
        t0 = times[0].timestamp()
        xs = np.array([t.timestamp() - t0 for t in times])
        ys = np.array(weights)
        line.set_data(xs, ys)
        ax.relim()
        ax.autoscale_view()
        # door markers
        xs_d = xs
        ys_d = np.array(doors)
        # update scatter: we can set offsets
        door_scatter.set_offsets(np.column_stack([xs_d, ys_d]))
        ax2.set_ylim(-0.2, 1.2)
        # keep last N seconds in view
        last = xs[-1]
        ax.set_xlim(max(0, last - args.window), last + 0.1)
        return line, door_scatter

    ani = FuncAnimation(fig, update, interval=max(100, int(args.interval*1000)), blit=False)

    print("Press Ctrl+C in this terminal to stop and exit. CSV is being appended to:", args.csv)
    try:
        plt.show(block=True)
    except KeyboardInterrupt:
        pass
    finally:
        print("Stopping reader...")
        reader.stop()
        time.sleep(0.2)
        print("Exiting cleanly. CSV saved to", args.csv)

if __name__ == "__main__":
    main()
