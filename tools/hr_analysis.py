"""Heart-rate analysis prototype, one step at a time.

Usage:
    python tools/hr_analysis.py recordings/fake_72.csv
    python tools/hr_analysis.py recordings/fake_72.csv --window 0.05

Step 1: remove the slow drift with a moving average.
Step 2: find the dips, with a threshold relative to recent dips.
Step 3: turn the gaps between dips into BPM (median).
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
#
# The threshold is relative: a dip must be at least THRESHOLD_FRACTION as
# deep as the deepest point in the last LOOKBACK_S seconds. A fixed number
# failed on real data, where dips were half as deep as in the fake signal,
# and finger pressure changes the size of the pulse.
MIN_GAP_S = 0.4           # caps detection at 150 BPM: enough for sleep, not
                          # for hard exercise. At 0.3 s, a small notch just
                          # after some real dips was counted as an extra beat.
LOOKBACK_S = 2.0          # long enough to hold a full beat even at 30 BPM
THRESHOLD_FRACTION = 0.5  # tried 0.4-0.6 on still.csv; 0.5 balanced misses and extras
NOISE_FLOOR = -50         # counts; never accept a dip shallower than this,
                          # or pure noise (no finger) would count as beats
min_gap = int(MIN_GAP_S * SAMPLE_RATE_HZ)
lookback = int(LOOKBACK_S * SAMPLE_RATE_HZ)

dips = []                          # sample index of each beat
threshold = np.full(len(beats), np.nan)  # kept only for the plot

# Start after one full lookback window: before that, the window holds too
# few samples to know how deep a real dip is.
for i in range(lookback, len(beats) - 1):
    # Relative threshold from the recent past only, as firmware would see it.
    recent_deepest = beats[i - lookback:i + 1].min()
    threshold[i] = min(THRESHOLD_FRACTION * recent_deepest, NOISE_FLOOR)

    # Rule 1: the bottom of a dip is lower than both neighbours.
    if not (beats[i] < beats[i - 1] and beats[i] < beats[i + 1]):
        continue
    # Rule 2: deep enough compared with recent dips, not a noise wiggle.
    if beats[i] > threshold[i]:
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
bpm_times = []  # when each per-beat value happened: the later dip of the gap
for k in range(len(dips) - 1):
    gap_s = (dips[k + 1] - dips[k]) / SAMPLE_RATE_HZ
    bpms.append(60 / gap_s)
    bpm_times.append(t[dips[k + 1]])

if not bpms:
    # 0 or 1 dip: no finger, or too short. Report nothing rather than guess.
    print("Not enough beats to estimate heart rate")
else:
    # Median, not mean: one missed or false beat makes an extreme value,
    # which drags the mean but barely moves the median.
    print(f"Heart rate: {np.median(bpms):.1f} BPM "
          f"(median of {len(bpms)} gaps; mean {np.mean(bpms):.1f}; "
          f"range {min(bpms):.1f}-{max(bpms):.1f})")

fig, (top, bottom, rate) = plt.subplots(
    3, 1, sharex=True, figsize=(11, 8), gridspec_kw={"height_ratios": [2, 2, 1.5]})
top.plot(t, ir, label="raw IR")
top.plot(t, baseline, label=f"baseline ({args.window:g} s moving average)")
top.set_ylabel("counts")
top.legend(loc="upper right")
top.set_title(args.file)

bottom.plot(t, beats, color="tab:green")
bottom.axhline(0, color="grey", linewidth=0.5)
bottom.plot(t, threshold, color="grey", linewidth=0.8, linestyle="--", label="threshold")
bottom.plot(t[dips], beats[dips], "rx", label=f"{len(dips)} dips")
bottom.legend(loc="upper right")
bottom.set_ylabel("raw - baseline")

# Per-beat heart rate over time. Clean stretches sit in a tight band;
# missed beats show as low points and extra beats as high points.
rate.plot(bpm_times, bpms, "o-", markersize=3, linewidth=0.8)
if bpms:
    rate.axhline(np.median(bpms), color="tab:red", linewidth=0.8,
                 label=f"median {np.median(bpms):.1f} BPM")
    rate.legend(loc="upper right")
rate.set_ylim(0, 160)
rate.set_ylabel("BPM per beat")
rate.set_xlabel("time (s)")

plt.tight_layout()
if args.png:
    plt.savefig(args.png, dpi=90)
    print(f"Saved plot to {args.png}")
else:
    plt.show()
