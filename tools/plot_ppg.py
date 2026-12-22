"""Live plot of raw PPG samples printed by max30102_test over serial.

Usage:
    python tools/plot_ppg.py            (defaults to COM5)
    python tools/plot_ppg.py COM6

Close any other serial terminal on the port first: only one program can
use a COM port at a time.
"""

import sys
from collections import deque

import matplotlib.pyplot as plt
import serial
from matplotlib.animation import FuncAnimation

PORT = sys.argv[1] if len(sys.argv) > 1 else "COM5"
BAUD = 115200
SAMPLE_RATE_HZ = 100  # must match .sample_rate in max30102_test/src/main.c
WINDOW_S = 5          # seconds of signal shown at once

window = SAMPLE_RATE_HZ * WINDOW_S
samples = deque(maxlen=window)  # oldest samples drop off the left edge
pending = b""                   # bytes received but not yet a full line

ser = serial.Serial(PORT, BAUD, timeout=0)

fig, ax = plt.subplots()
(line,) = ax.plot([], [])
ax.set_xlabel("time (s)")
ax.set_ylabel("IR ADC counts")
ax.set_title(f"MAX30102 IR, {SAMPLE_RATE_HZ} Hz, last {WINDOW_S} s")


def update(_frame):
    global pending

    pending += ser.read(ser.in_waiting or 1)
    *lines, pending = pending.split(b"\n")  # keep any half-received line

    for raw in lines:
        text = raw.decode(errors="ignore").strip()
        if text.isdigit():
            samples.append(int(text))
        elif text:
            print(text)  # anything else: boot messages, "lost N samples"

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
