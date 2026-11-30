# CTEC — Controlled Temperature Experiments Chamber

This repository contains the firmware and host-side tools for the CTEC temperature-controlled chamber. The Pico firmware reads the chamber sensors and reports readings over USB serial. A host logger can record those readings alongside the requested setpoint and experiment metadata.

## Repository Layout

```text
docs/sensor-readings/assets/    Current Pico serial capture
firmware/dummy_communication/   Pico 2 sensor and USB serial firmware
software/log.py                 Host-side experiment logger
software/README.md              Host logger setup and usage
```

## Sensor Status

Status below reflects the latest observed serial output from 26 November 2026. A fault or `NA` means that the sensor has not yet produced a valid reading.

| Sensor / purpose | Pico connection | Current status |
|---|---|---|
| **PT1000 + MAX31865** — chamber temperature | MAX31865 SPI0: GP16 MISO, GP17 CS, GP18 SCK, GP19 MOSI | **Reading successfully.** Latest readings are around 23.40–23.43 °C. |
| **BME280** — chamber temperature and relative humidity | I²C0: GP4 SDA (physical pin 6), GP5 SCL (physical pin 7) | **Not detected.** The firmware reports `NOT_FOUND`; temperature and humidity are `NA`. For I²C, CSB must be held at 3.3 V; connect SDI/SDA to GP4, SCK/SCL to GP5, and strap SDO to GND or 3.3 V to select the address. |
| **DS18B20** — external temperature | 1-Wire DATA on GP6 (physical pin 9) | **Not detected yet.** The firmware reports `NO_PRESENCE`. The pull-up resistor was found shorted. Use a 4.7 kΩ resistor from DATA/DQ to 3.3 V; do not short DATA directly to 3.3 V or GND. The current firmware already includes DS18B20 reading. |
| **Door magnetic switch module** — door position | Module D0 to GP2 (physical pin 4), with 3.3 V and common GND | **Input is sampled, but door state is unverified.** The raw level has remained `1` with the door open and closed. Fit and position a magnet, then verify that the signal changes before assigning open/closed labels. |

## Firmware Serial Protocol

The Pico outputs diagnostic lines (`INFO:` and `FAULT:`), a sensor data line, and the raw door input. For example:

```text
FAULT:BME280_INIT,NOT_FOUND,PROBE=0x00,ID=0x00
FAULT:DS18B20,NO_PRESENCE
DATA:23.40,NA,NA,NA
DOOR:1
```

`DATA` contains four comma-separated fields in this order:

1. PT1000 chamber temperature in °C
2. BME280 chamber temperature in °C
3. BME280 relative humidity in %
4. DS18B20 external temperature in °C

`NA` means no valid reading is available for that field. `DOOR` is the raw GP2 logic level (`0` or `1`), not a decoded open/closed label. The DS18B20 conversion takes up to 750 ms, so readings are currently emitted approximately once per second.

### Latest Serial Capture

The capture shows a valid chamber temperature from the PT1000. BME280 and DS18B20 are not detected yet; the door input reads high.

![Current Pico sensor serial output](docs/sensor-readings/assets/current-serial-sample.png)

## Read Serial Output on macOS

1. Connect the Pico over USB and close any other serial monitor using its port.
2. Find the Pico device in Terminal:

   ```bash
   ls /dev/cu.usbmodem*
   ```

3. Open the port, replacing the device path if it differs:

   ```bash
   screen /dev/cu.usbmodem11201 115200
   ```

4. Read the repeating `FAULT`, `DATA`, and `DOOR` lines. The fields in `DATA` follow the order above.
5. Exit `screen` with **Control-A**, then **K**, then **Y** to confirm.

If a previous `screen` session remains open, run `screen -ls` in another Terminal window, then quit that specific session with `screen -S SESSION_ID -X quit`, replacing `SESSION_ID` with the listed session name.

## Log an Experiment

The host logger records the Pico acknowledgement and all four `DATA` fields in a timestamped run directory under `logs/`. It also records diagnostic serial messages in `events.csv`. Missing sensor readings are written as empty CSV fields.

From the repository root on macOS:

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install pyserial
```

Set `PORT` in `software/log.py` to the device path reported by `ls /dev/cu.usbmodem*`, then run:

```bash
python software/log.py
```

The logger prompts for the Pico setpoint, ambient temperature, and DUT/load description. The Pico's `OK` response confirms receipt of a setpoint command; it does not mean the chamber has reached that temperature. See [software/README.md](software/README.md) for host logger details.
