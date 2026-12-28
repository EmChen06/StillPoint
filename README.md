# StillPoint

StillPoint is a wrist-worn sleep and recovery band, built from the firmware up on the Nordic nRF52840. The goal is to track overnight heart rate, heart-rate variability, skin temperature and motion trends, and stream them to a phone over Bluetooth Low Energy.

> **StillPoint is a personal learning project, not a medical device.** It does not diagnose, treat or monitor any condition, and its readings have not been clinically validated.

## Status

Early development, on the nRF52840 DK.

- [x] Toolchain set up, with firmware running on the board
- [x] BLE link to a phone, using Zephyr's `peripheral_hr` sample with **simulated** heart-rate data
- [x] TMP117 temperature sensor reading over I2C
- [x] MAX30102 driver written from the datasheet, streaming raw IR PPG samples
- [x] Heart-rate algorithm prototyped in Python on recorded and synthetic PPG data
- [ ] Heart-rate estimation on the device, with motion rejection and overnight trends
- [ ] Custom GATT service with notification-based streaming
- [ ] Over-the-air firmware updates with rollback (MCUboot)
- [ ] Measured power budget
- [ ] Port to the wearable board

## Hardware

| Part | Role |
|---|---|
| Nordic nRF52840 DK (PCA10056) | Development board |
| Seeed Studio XIAO nRF52840 Sense | Planned wearable board, with onboard IMU |
| MAX30102 | Optical pulse sensor (PPG), I2C address `0x57` |
| TMP117 | Temperature sensor, I2C address `0x48` |
| Nordic Power Profiler Kit II | Current measurement |

### Wiring on the DK

Both sensors share one I2C bus on the DK's Arduino header.

| Sensor pin | DK pin |
|---|---|
| VIN | 3.3 V |
| GND | GND |
| SDA | P0.26 |
| SCL | P0.27 |

## Repository layout

| Folder | Contents |
|---|---|
| `drivers/max30102/` | MAX30102 driver, shared by every app that uses the sensor |
| `max30102_test/` | Bring-up app: initialises the MAX30102 and prints raw IR samples |
| `tmp11x/` | TMP117 temperature reading, based on Zephyr's `tmp11x` sample |
| `peripheral_hr/` | BLE heart-rate demo with simulated data, based on Zephyr's sample |
| `tools/` | PC-side Python: live PPG plotter and recorder, synthetic PPG generator, heart-rate prototype |

## MAX30102 driver

A small C driver written from the datasheet rather than Zephyr's MAX30101 driver, so that it can read the sensor's 32-sample FIFO in batches and let the MCU sleep between reads.

- Checks the part ID, then resets the chip, with a time limit on the wait
- Applies settings from a config struct, rejecting out-of-range values
- Samples the IR LED only, in multi-LED mode
- Detects when the chip silently lowers an unsupported sample rate, and refuses to start
- Reads every waiting sample in one I2C transfer, and reports samples lost to FIFO overflow

## Heart-rate prototype

The heart-rate algorithm is developed in Python first, on recorded data, then ported to C. It is written as a plain loop over one sample at a time, using only past samples, so it maps directly onto firmware.

1. **Remove drift:** subtract a 1-second moving average, leaving only the beat-to-beat wobble.
2. **Find beats:** a beat is a local minimum deeper than half the deepest point of the last 2 seconds (never shallower than a fixed noise floor), and at least 0.4 s after the previous beat.
3. **Estimate heart rate:** convert each gap between beats to BPM, and take the median, so a few missed or false beats barely move the result.

The threshold is relative because a fixed one, tuned on synthetic data, missed most beats on a real recording, where the pulse was half as deep. The 0.4 s minimum gap stops a small notch after each pulse being counted as an extra beat, and caps detection at 150 BPM, which suits sleep but not hard exercise.

**Results so far,** from a fingertip at rest: within about 2 BPM of a consumer smartwatch. During movement it misses many beats, so motion rejection is the next step. Wrist recordings, which have a weaker pulse, are still to come.

## Software

Application code is written in C on Zephyr RTOS, using Nordic's nRF Connect SDK v3.4.3.

## Build and flash

You need nRF Connect SDK v3.4.3 with its toolchain, and SEGGER J-Link. From an nRF Connect terminal in the root of this repository, replace `<app>` with an app folder such as `max30102_test`:

```
west build -b nrf52840dk/nrf52840 <app> -d <app>/build
west flash -d <app>/build
```

Serial output appears on the DK's first virtual COM port at 115200 baud.

### `max30102_test`

Prints one raw IR sample per line, 100 times per second. To see it as a live graph, close any serial terminal on the port and run:

```
pip install pyserial matplotlib
python tools/plot_ppg.py COM5
```

With a finger resting lightly on the sensor, the pulse appears as a small repeating wave.

To record while plotting, then estimate heart rate from the recording:

```
python tools/plot_ppg.py COM5 --save recordings/still.csv
python tools/hr_analysis.py recordings/still.csv
```

To test the algorithm without hardware, generate a synthetic recording with a known heart rate:

```
python tools/make_fake_ppg.py --bpm 72 --out recordings/fake_72.csv
```

Recordings are git-ignored, because they are personal physiological data.

### `peripheral_hr`

The board advertises as `StillPoint`. Connect with a BLE app such as nRF Connect for Mobile and subscribe to Heart Rate Measurement. The simulated value climbs from 90 to 159 bpm, then repeats.

## Acknowledgements

`peripheral_hr` and `tmp11x` are based on Zephyr Project samples of the same names, licensed under Apache-2.0.
