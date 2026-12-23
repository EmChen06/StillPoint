"""Generate a fake PPG recording with a known heart rate, for testing the
heart-rate algorithm without hardware.

Usage:
    python tools/make_fake_ppg.py --bpm 72 --out recordings/fake_72.csv
    python tools/make_fake_ppg.py --bpm 50 --motion --out recordings/fake_50_motion.csv

Writes the same CSV format as plot_ppg.py --save (columns: sample, ir), so
the analysis code runs unchanged on fake and real recordings.

The signal is built from parts you can switch on and off:
    pulse   a dip at each beat, about 1% of the signal, with slight
            beat-to-beat variation in timing (like real HRV)
    drift   a slow wander of the baseline, like finger pressure changing
    noise   small random jitter
    motion  (--motion) one large disturbance halfway through
"""

import argparse
import csv

import numpy as np

SAMPLE_RATE_HZ = 100

parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
parser.add_argument("--bpm", type=float, default=72, help="true average heart rate")
parser.add_argument("--seconds", type=float, default=30)
parser.add_argument("--no-drift", action="store_true")
parser.add_argument("--no-noise", action="store_true")
parser.add_argument("--motion", action="store_true")
parser.add_argument("--seed", type=int, default=1, help="same seed = same signal")
parser.add_argument("--out", required=True)
args = parser.parse_args()

rng = np.random.default_rng(args.seed)
n = int(args.seconds * SAMPLE_RATE_HZ)
t = np.arange(n) / SAMPLE_RATE_HZ

BASELINE = 80_000     # counts with a finger on, like your real recording
PULSE_DEPTH = 800     # about 1% of the baseline

# Beat times: average spacing from --bpm, each gap varied by up to +/-3%.
period = 60.0 / args.bpm
beat_times = []
next_beat = 0.5
while next_beat < args.seconds:
    beat_times.append(next_beat)
    next_beat += period * rng.uniform(0.97, 1.03)

# Each beat: a quick dip (blood arriving), then a slower recovery.
signal = np.full(n, float(BASELINE))
for bt in beat_times:
    dt = t - bt
    fall = np.exp(-(dt / 0.06) ** 2)                 # sharp part of the dip
    recover = np.where(dt > 0, np.exp(-dt / 0.25), 0) * 0.6
    signal -= PULSE_DEPTH * np.clip(fall + recover, 0, 1)

if not args.no_drift:
    signal += 3000 * np.sin(2 * np.pi * 0.05 * t)    # one wander every 20 s
    signal += 800 * np.sin(2 * np.pi * 0.21 * t + 1.0)

if not args.no_noise:
    signal += rng.normal(0, 30, n)

if args.motion:
    start = n // 2
    length = SAMPLE_RATE_HZ // 2                     # half a second
    signal[start:start + length] += 15_000 * np.hanning(length)

with open(args.out, "w", newline="") as f:
    writer = csv.writer(f)
    writer.writerow(["sample", "ir"])
    for i, value in enumerate(signal):
        writer.writerow([i, int(round(value))])

gaps = np.diff(beat_times)
print(f"Wrote {n} samples ({args.seconds:g} s) to {args.out}")
if len(gaps):
    print(f"True heart rate: {60 / gaps.mean():.1f} BPM average over {len(beat_times)} beats")
else:
    print(f"Only {len(beat_times)} beat(s): too short to have a heart rate")
