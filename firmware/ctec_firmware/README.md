# CTEC firmware (Pico 2)

Chamber controller: Peltier output through the BTS7960, PT1000 via MAX31865, BME280, DS18B20,
state machine with safety checks, PID, and a USB serial command interface.

Two build modes, set at the top of `CMakeLists.txt`:

| `CTEC_SIMULATION` | What it does |
|---|---|
| `1` (default) | The chamber is a model running on the Pico. Test everything at home with only a Pico and a few LEDs. |
| `0` | Real sensors on the CTEC board. |

After changing it, delete the `build` folder and compile again.

The PWM pins switch in **both** modes, so LEDs on GP14 / GP15 / GP12 show
exactly what the BTS7960 and the fan would receive.

## Files

| File | Purpose |
|---|---|
| `src/pinout.h` | All pin numbers (confirmed schematic pinout) |
| `src/config.h` | Limits, timing, PID defaults, sensor options |
| `src/main.c` | Main loop: watchdog, commands, control tick, DATA stream |
| `src/control.c` | State machine, safety checks, PID call |
| `src/pid.c` | PID with anti-windup and filtered derivative (pure C) |
| `src/tec.c`, `src/tec_logic.c` | BTS7960 + fan PWM; direction rules (pure C) |
| `src/sim_plant.c`, `src/hw_sim.c` | Simulated chamber (simulation build) |
| `src/hw_real.c` | Real sensors (hardware build), DS18B20 read without blocking |
| `src/max31865.c`, `src/bme280.c`, `src/ds18b20.c` | Sensor drivers by Jiachen (from `dummy_communication`, verified on the board). `ds18b20.c` adds non-blocking start/read and interrupt-safe bit timing |
| `src/protocol.c` | Serial commands |
| `tests/host_test.c` | PC tests: direction rules, closed loop |
| `tools/run_test.py` | Scripted test runs with logging and plot |

## Breadboard test at home

| Pin | Connect | Shows |
|---|---|---|
| GP14 (pin 19) | LED + 330 Ω to GND | RPWM = heating (check `TEC_HEAT_IS_RPWM` in the lab) |
| GP15 (pin 20) | LED + 330 Ω to GND | LPWM = cooling |
| GP12 (pin 16) | LED + 330 Ω to GND | fan, always on |

**Rule to check: GP14 and GP15 must never be lit at the same time.**

## Commands

USB serial, 115200, one command per line, LF line ending. Replies start with `OK` or `ERR`.

| Command | Meaning |
|---|---|
| `PING` | `OK PONG` |
| `GET_INFO` | firmware version, SIM/HW mode, last reset reason |
| `SET_TEMP <c>` | setpoint, −40 … 85 °C |
| `GET_TEMP` | chamber temperature and setpoint |
| `START` / `STOP` | closed loop on / output off |
| `SET_DRIVE <pct>` | open loop, fixed output −100 … +100 % (step tests). *Not in protocol v1.0 yet.* |
| `GET_STATUS` | state, temperatures, output, faults |
| `SET_PID <kp> <ki> <kd>` / `GET_PID` | gains (output % per °C, per °C·s, per °C/s) |
| `STREAM ON` / `OFF` / `<ms>` | periodic DATA lines (default on, 1 s) |
| `CLEAR_FAULT` | only works when the cause is gone; goes to STOPPED |
| `HELP` | list commands |
| `2350` | old format from `software/log.py`: setpoint 23.50 °C, replies `OK 23.500000` |

Simulation build only:

| Command | Meaning |
|---|---|
| `SIM_SPEED <n>` | simulated time runs n× faster (1 … 200) |
| `SIM_FAULT SENSOR` / `HEATSINK` / `NONE` | inject a fault to test the safety logic |
| `SIM_AMBIENT <c>` | ambient temperature of the model |
| `SIM_MODEL <k_heat> <k_cool> <tau_s> <theta_s>` | model parameters (put the measured values here after the step tests) |
| `SIM_RESET` | chamber back to ambient |

Every period (default 1 s) three lines:

```
DATA:<PT1000 degC>,<BME280 degC>,<BME280 RH %>,<DS18B20 degC>     NA = no valid reading
DOOR:<1 no magnet / 0 magnet>
CTRL:<setpoint>,<output_pct>,<state>,<faults>,<time_s>
state: 0 STOPPED, 1 RUNNING, 2 FAULT, 3 MANUAL
faults (bits): 1 CHAMBER_SENSOR, 2 HEATSINK_SENSOR, 4 HEATSINK_OVERTEMP, 8 CHAMBER_OVERTEMP
```

`DATA` and `DOOR` are exactly the format of `dummy_communication`, so `software/log.py` works unchanged.
`GET_STATUS` shows every sensor with the reason when one is invalid.

## Safety behaviour

- Outputs are driven low before anything else at power-up; state starts as STOPPED.
- Every control period, in every state: chamber sensor (PT1000) or heatsink sensor (DS18B20) invalid 3× in a row,
  chamber above 90 °C, heatsink above 65 °C → FAULT, output off, fault latched.
- `CLEAR_FAULT` is refused while the cause is still present, and never restarts the output.
- BTS7960: RPWM and LPWM are never on together; a reversal goes through 0 and waits 5 s.
- Watchdog: if the main loop hangs for 2 s, the Pico reboots (outputs off).
- Hardware build: output limited to 50 % until the Peltier current is checked.

## Scripted tests

```
pip install pyserial matplotlib
python tools/run_test.py --port COM6 --steps 40:3600,10:3600 --speed 20
python tools/run_test.py --port COM6 --drive 30:7200          # open-loop step test
```

Results go to `logs/<run_id>/` (metadata.json, measurements.csv, events.csv, plot.png).

## PC tests

```
gcc -O2 -Wall -Wextra -Isrc tests/host_test.c src/pid.c src/tec_logic.c src/sim_plant.c -lm -o host_test
./host_test
```

## Status (2026-11-30)

Verified on the CTEC board with `dummy_communication`: PT1000 ≈ room temperature, BME280 temperature + humidity,
DS18B20 (after plugging in the probe). Merged here in v0.2.0; **the merged hardware build still needs one check
on the board** (same readings as `dummy_communication`).

## TODO

- [ ] Flash the hardware build on the board (USB only): `GET_STATUS` must show the same readings as `dummy_communication`
- [ ] Mount the DS18B20 on the hot-side heatsink (now it hangs in air) and confirm `HEATSINK_MAX_C`
- [ ] Which BTS7960 input heats → `TEC_HEAT_IS_RPWM` (+20 % output, temperature must rise)
- [ ] Peltier rated current → `TEC_MAX_PCT` (hardware build limited to 50 % until then)
- [ ] Door: decide what happens when the door opens (now only reported)
- [ ] Add `SET_DRIVE`, the `MANUAL` state and the `CTRL:` line to the protocol document (with Jiachen)
- [ ] Replace the model in `sim_plant.c` with the measured K, τ, θ
