# Host Communication

This host logger sends a temperature setpoint to the Pico over USB serial and records the Pico acknowledgement and sensor readings. The firmware currently reads chamber temperature from a PT1000/MAX31865 and also polls a BME280 and DS18B20; sensors that are not detected are recorded as `NA`. The firmware acknowledges the setpoint, but it does not yet control chamber temperature.

## Setup (macOS)

From the repository root:

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install pyserial
```

Find the Pico serial port with `ls /dev/cu.usbmodem*`, then update `PORT` in `software/log.py`.

## Run

With the virtual environment active, run from the repository root:

```bash
python software/log.py
```

Enter the requested setpoint in °C, ambient temperature, and DUT/load description. The host sends the setpoint as hundredths of a degree (for example, 23.5 °C is sent as `2350`) and waits for an `OK` acknowledgement. Press `Ctrl+C` to stop logging.

Each run creates a timestamped directory under `logs/` with `metadata.json`, `measurements.csv`, and `events.csv`. The measurements file contains the PT1000 chamber temperature, BME280 temperature and relative humidity, DS18B20 external temperature, setpoint, and raw `DATA` line. Missing readings are stored as empty CSV cells. The event log stores serial messages, including the raw Pico acknowledgement (for example, `OK 33.000000`) and sensor fault messages. These generated logs and the local `.venv/` are excluded from Git by the root `.gitignore`. An `OK` response confirms command receipt only; it does not confirm that the chamber reached the setpoint.
