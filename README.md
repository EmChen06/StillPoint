# StillPoint

StillPoint is a wrist-worn sleep and recovery band, built from the firmware up on the Nordic nRF52840. The goal is to track overnight heart rate, heart-rate variability, skin temperature and motion trends, and stream them to a phone over Bluetooth Low Energy.

> **StillPoint is a personal learning project, not a medical device.** It does not diagnose, treat or monitor any condition, and its readings have not been clinically validated.

## Status

Early development, on the nRF52840 DK.

- [x] Toolchain set up, with firmware running on the board
- [x] BLE link to a phone, using Zephyr's `peripheral_hr` sample with **simulated** heart-rate data
- [ ] Sensor bring-up over I2C (temperature, then PPG)
- [ ] Custom GATT service with notification-based streaming
- [ ] Heart-rate estimation and overnight trends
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

## Software

Application code is written in C on Zephyr RTOS, using Nordic's nRF Connect SDK v3.4.3.

## Build and flash

You need nRF Connect SDK v3.4.3 with its toolchain, and SEGGER J-Link. From an nRF Connect terminal in the root of this repository:

```
west build -b nrf52840dk/nrf52840 peripheral_hr -d peripheral_hr/build
west flash -d peripheral_hr/build
```

The board then advertises as `StillPoint`. Connect with a BLE app such as nRF Connect for Mobile and subscribe to Heart Rate Measurement. The simulated value climbs from 90 to 159 bpm, then repeats.

## Acknowledgements

`peripheral_hr` is based on the Zephyr Project sample of the same name, licensed under Apache-2.0.
