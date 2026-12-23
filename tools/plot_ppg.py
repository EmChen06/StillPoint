"""Live plot of raw PPG samples printed by max30102_test over serial,
with optional recording to CSV.

Usage:
    python tools/plot_ppg.py                                  (COM5, plot only)
    python tools/plot_ppg.py COM6
    python tools/plot_ppg.py --save recordings/still.csv      (plot and record)

Close any other serial terminal on the port first: only one program can
use a COM port at a time.

CSV columns:
    sample  position in the recording; jumps forward when samples were lost,
            so sample / SAMPLE_RATE_HZ is always the true time in seconds
    ir      raw IR ADC counts
"""

import argparse
import csv
from collections import deque

import matplotlib.pyplot as plt
import serial
from matplotlib.animation import FuncAnimation

SAMPLE_RATE_HZ = 100  # must match .sample_rate in max30102_test/src/main.c
WINDOW_S = 5          # seconds of signal shown at once

parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
parser.add_argument("port", nargs="?", default="COM5")
parser.add_argument("--save", metavar="FILE", help="also record samples to this CSV file")
args = parser.parse_args()

window = SAMPLE_RATE_HZ * WINDOW_S
samples = deque(maxlen=window)  # oldest samples drop off the left edge
pending = b""                   # bytes received but not yet a full line
sample_index = 0                # counts every sample, including lost ones

ser = serial.Serial(args.port, 115200, timeout=0)

out_file = None
writer = None
if args.save:
    out_file = open(args.save, "w", newline="")
    writer = csv.writer(out_file)
    writer.writerow(["sample", "ir"])
    print(f"Recording to {args.save}. Close the plot window to stop.")

fig, ax = plt.subplots()
(line,) = ax.plot([], [])
ax.set_xlabel("time (s)")
ax.set_ylabel("IR ADC counts")
ax.set_title(f"MAX30102 IR, {SAMPLE_RATE_HZ} Hz, last {WINDOW_S} s")


def handle_line(text):
    """Handle one line from the board: a sample, a loss report, or other."""
    global sample_index

    if text.isdigit():
        samples.append(int(text))
        if writer:
            writer.writerow([sample_index, text])
        sample_index += 1
    elif text.startswith("lost "):
        # Firmware prints "lost N samples". Skip N positions so later
        # samples keep their true timing. N = 31 means "31 or more".
        lost = int(text.split()[1])
        sample_index += lost
        print(f"{text} (at sample {sample_index})")
    elif text:
        print(text)  # boot messages and anything else


def update(_frame):
    global pending

    pending += ser.read(ser.in_waiting or 1)
    *lines, pending = pending.split(b"\n")  # keep any half-received line

    for raw in lines:
        handle_line(raw.decode(errors="ignore").strip())

    if len(samples) < 2:
        return (line,)

    x = [i / SAMPLE_RATE_HZ for i in range(len(samples))]
    line.set_data(x, samples)
    ax.set_xlim(0, WINDOW_S)

    # Zoom the y axis to what is on screen, so a 1-2% pulse fills the plot.
    lo, hi = min(samples), max(samples)
    margin = max((hi - lo) * 0.1, 10)
    ax.set_ylim(lo - margin, hi + margin)
    return (line,)


anim = FuncAnimation(fig, update, interval=50, cache_frame_data=False)
plt.show()

ser.close()
if out_file:
    out_file.close()
    print(f"Saved {sample_index} samples ({sample_index / SAMPLE_RATE_HZ:.1f} s) to {args.save}")
