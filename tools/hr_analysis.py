"""Heart-rate analysis prototype, one step at a time.

Usage:
    python tools/hr_analysis.py recordings/fake_72.csv
    python tools/hr_analysis.py recordings/fake_72.csv --window 0.05

Step 1 (done): remove the slow drift with a moving average.
Step 2 (yours): find the dips.
Step 3 (yours): turn the gaps between dips into BPM.
"""

import argparse
import csv

import matplotlib.pyplot as plt
import numpy as np

SAMPLE_RATE_HZ = 100

parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
parser.add_argument("file", help="CSV with columns sample, ir")
parser.add_argument("--window", type=float, default=1.0,
                    help="moving-average window in seconds (default 1.0)")
parser.add_argument("--png", help="save the plot to this file instead of showing it")
args = parser.parse_args()


def load(path):
    """Return (time in seconds, IR counts) from a recording."""
    with open(path, newline="") as f:
        rows = list(csv.DictReader(f))
    sample = np.array([int(r["sample"]) for r in rows])
    ir = np.array([float(r["ir"]) for r in rows])
    return sample / SAMPLE_RATE_HZ, ir


def moving_average(x, n):
    """Average of the n samples centred on each sample, same length as x.

    The ends are padded by repeating the first and last values, so the
    average near the edges isn't dragged towards zero.
    """
    pad_left = n // 2
    pad_right = n - 1 - pad_left
    padded = np.pad(x, (pad_left, pad_right), mode="edge")
    return np.convolve(padded, np.ones(n) / n, mode="valid")


t, ir = load(args.file)

# Step 1: remove the drift.
window_samples = max(1, int(args.window * SAMPLE_RATE_HZ))
baseline = moving_average(ir, window_samples)
beats = ir - baseline  # what's left: the beat wobble, centred on 0

# Step 2: find the dips. Written as a plain loop over one sample at a time,
# because that is how it will run in C on the nRF52840.
DIP_THRESHOLD = -300   # counts; fake dips reach ~-600, noise ~+/-50
MIN_GAP_S = 0.3        # beats closer than this would be over 200 BPM
min_gap = int(MIN_GAP_S * SAMPLE_RATE_HZ)

dips = []  # sample index of each beat
for i in range(1, len(beats) - 1):
    # Rule 1: the bottom of a dip is lower than both neighbours.
    if not (beats[i] < beats[i - 1] and beats[i] < beats[i + 1]):
        continue
    # Rule 2: deep enough to be a beat, not a noise wiggle.
    if beats[i] > DIP_THRESHOLD:
        continue
    # Rule 3: far enough from the last dip to be a new beat...
    if not dips or i - dips[-1] >= min_gap:
        dips.append(i)
    # ...otherwise it's the same beat: keep the lower of the two.
    elif beats[i] < beats[dips[-1]]:
        dips[-1] = i

print(f"Found {len(dips)} dips")

# Step 3: gaps between dips -> BPM.
# N dips have N - 1 gaps. range() stops before its end value, so k runs
# 0 .. len(dips) - 2, and dips[k + 1] reaches the last dip.
bpms = []
for k in range(len(dips) - 1):
    gap_s = (dips[k + 1] - dips[k]) / SAMPLE_RATE_HZ
    bpms.append(60 / gap_s)

if not bpms:
    # 0 or 1 dip: no finger, or too short. Report nothing rather than guess.
    print("Not enough beats to estimate heart rate")
else:
    # Median, not mean: one missed or false beat makes an extreme value,
    # which drags the mean but barely moves the median.
    print(f"Heart rate: {np.median(bpms):.1f} BPM "
          f"(median of {len(bpms)} gaps; mean {np.mean(bpms):.1f}; "
          f"range {min(bpms):.1f}-{max(bpms):.1f})")

fig, (top, bottom) = plt.subplots(2, 1, sharex=True, figsize=(11, 6))
top.plot(t, ir, label="raw IR")
top.plot(t, baseline, label=f"baseline ({args.window:g} s moving average)")
top.set_ylabel("counts")
top.legend(loc="upper right")
top.set_title(args.file)

bottom.plot(t, beats, color="tab:green")
bottom.axhline(0, color="grey", linewidth=0.5)
bottom.axhline(DIP_THRESHOLD, color="grey", linewidth=0.5, linestyle="--")
bottom.plot(t[dips], beats[dips], "rx", label=f"{len(dips)} dips")
bottom.legend(loc="upper right")
bottom.set_ylabel("raw - baseline")
bottom.set_xlabel("time (s)")

plt.tight_layout()
if args.png:
    plt.savefig(args.png, dpi=90)
    print(f"Saved plot to {args.png}")
else:
    plt.show()
