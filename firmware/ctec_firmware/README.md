# CTEC control firmware (Pico 2)

Firmware for the CTEC temperature chamber. It reads the chamber sensors, runs a PID
controller, drives the Peltier through the BTS7960 H-bridge, and protects the hardware
with a state machine and safety checks. A PC talks to it over USB serial.

**Branch:** `control_firmware` (based on `host_communication`).
The sensor drivers come from Jiachen's `firmware/dummy_communication`; that project is unchanged.

## Status

| Part | State | Verified |
|---|---|---|
| PT1000 via MAX31865 (chamber temperature, PID input) | works | on the board, 2026-11-30 |
| BME280 (temperature + humidity) | works | on the board, 2026-11-30 |
| DS18B20 (heatsink temperature, overheat protection) | works, read without blocking | on the board, 2026-11-30 |
| Sensor fault → FAULT → latched → `CLEAR_FAULT` | works | on the board (DS18B20 unplugged), 2026-11-30 |
| BTS7960 output (`SET_DRIVE`, PID) | works in simulation and with LEDs | **not yet with 12 V / Peltier** |
| PID gains | tuned on a guessed chamber model | **not yet on the real chamber** |

---

## Contents

1. [How it works](#how-it-works)
2. [Setup](#setup)
3. [Build and flash](#build-and-flash)
4. [Run guide A: at home, simulation](#run-guide-a-at-home-simulation)
5. [Run guide B: on the CTEC board](#run-guide-b-on-the-ctec-board)
6. [Serial commands and output](#serial-commands-and-output)
7. [Safety behaviour](#safety-behaviour)
8. [Configuration](#configuration)
9. [Scripted tests and PC tests](#scripted-tests-and-pc-tests)
10. [Troubleshooting](#troubleshooting)
11. [TODO](#todo)

---

## How it works

Every second the firmware runs one control step:

```
read sensors → safety checks → compute output (PID or fixed) → drive the Peltier → print status
```

Four states:

| State | Peltier | Entered by | Left by |
|---|---|---|---|
| `STOPPED` | off | power-up, `STOP`, successful `CLEAR_FAULT` | `START`, `SET_DRIVE` |
| `RUNNING` | PID closed loop | `START` | `STOP`, a fault |
| `MANUAL` | fixed output (step tests) | `SET_DRIVE <pct>` | `STOP`, `START`, a fault |
| `FAULT` | off, fan 100 % | a fault in any state | `CLEAR_FAULT`, only when the cause is gone |

Two build modes, set at the top of `CMakeLists.txt`:

| `CTEC_SIMULATION` | Temperature comes from | Use it |
|---|---|---|
| `1` (default) | a chamber model running on the Pico | at home, Pico + LEDs only |
| `0` | the real sensors on the CTEC board | in the lab |

Everything except the sensor layer is the same in both modes. The PWM pins switch in both
modes, so LEDs on them show exactly what the BTS7960 would get.

> **Never run the simulation build on the board with 12 V connected.** It would drive the
> real Peltier from a simulated temperature. `GET_INFO` shows `mode=SIM` or `mode=HW`.

### Files

| File | Purpose |
|---|---|
| `src/pinout.h` | All pin numbers (schematic pinout, confirmed by Kanak and Yunxiang) |
| `src/config.h` | Limits, timing, PID defaults, sensor options |
| `src/main.c` | Main loop: watchdog, commands, control step, status output. Never blocks |
| `src/control.c` | State machine, safety checks, calls the PID |
| `src/pid.c` | PID with anti-windup and filtered derivative (pure C) |
| `src/tec.c`, `src/tec_logic.c` | BTS7960 + fan PWM; direction rules (pure C) |
| `src/hw_real.c` | Real sensors (hardware build) |
| `src/hw_sim.c`, `src/sim_plant.c` | Simulated chamber (simulation build) |
| `src/max31865.c`, `src/bme280.c`, `src/ds18b20.c` | Sensor drivers by Jiachen. `ds18b20.c` adds non-blocking start/read and interrupt-safe bit timing |
| `src/protocol.c` | Serial commands and status lines |
| `tools/run_test.py` | Scripted test runs with logging and a plot |
| `tests/host_test.c` | PC tests: direction rules and closed loop |

### Pins

| Signal | Pico 2 | Notes |
|---|---|---|
| BTS7960 RPWM (connector "P") | GP14 | PWM slice 7A, 20 kHz |
| BTS7960 LPWM (connector "D") | GP15 | PWM slice 7B, 20 kHz |
| Fan PWM (connector "F") | GP12 | PWM slice 6A, always 100 % for now |
| MAX31865 SCK / MOSI / MISO / CS | GP18 / GP19 / GP16 / GP17 | SPI0 |
| DS18B20 data | GP6 | 1-Wire, 4.7 kΩ pull-up on the board |
| BME280 SDA / SCL | GP4 / GP5 | I2C0 |
| Door reed switch | GP2 | 1 = no magnet, 0 = magnet |

---

## Setup

- VS Code with the **Raspberry Pi Pico** extension (publisher: Raspberry Pi).
  First use downloads the SDK and toolchain (5–20 min, once).
- A USB **data** cable (some cables only charge).
- For the scripts: Python 3 and `pip install pyserial matplotlib`.

---

## Build and flash

1. In VS Code: **File → Open Folder** → `firmware/ctec_firmware`
   (open this folder itself, not the whole repository).
2. Raspberry Pi icon in the left bar → **Import Project** → SDK **2.3.1**, board **pico2**.
3. Pick the mode in `CMakeLists.txt` (`set(CTEC_SIMULATION 1)` or `0`).
   After changing it: **Clean CMake**, then compile.
4. **Compile Project**. Done when the terminal shows `Linking CXX executable ctec_firmware.elf`.
5. Hold **BOOTSEL** on the Pico, plug in USB, release.
6. **Run Project (USB)**. Done when the terminal shows `The device was rebooted to start the application`.

Alternative to steps 5–6: drag `build/ctec_firmware.uf2` onto the `RP2350` drive.

> Do **not** use *Run and Debug* / F5 / *Debug Project* / *Flash Project (SWD)*.
> They need a Debug Probe on the SWD pins and fail with "GDB Server Quit Unexpectedly".

### Serial monitor

VS Code bottom panel → **Serial Monitor** → port *USB 串行设备 / USB Serial Device (COMx)*
(Bluetooth ports are not the Pico), **115200**, line ending **LF** → *Start Monitoring*.

Status lines start immediately, one group per second. Type commands in the box at the bottom
and press Enter. `STREAM OFF` pauses the status lines, `STREAM ON` resumes them.

---

## Run guide A: at home, simulation

Build with `CTEC_SIMULATION 1`. Only a Pico, a breadboard, 3 LEDs and 3 resistors (220 Ω–1 kΩ).

| Pico pin (physical) | Connect | Shows |
|---|---|---|
| GP14 (19) | resistor → LED long leg; short leg → GND | heating (RPWM) |
| GP15 (20) | resistor → LED long leg; short leg → GND | cooling (LPWM) |
| GP12 (16) | resistor → LED long leg; short leg → GND | fan, always on |
| GND (18) | breadboard GND rail | |

Test sequence:

| Type | Expected |
|---|---|
| `GET_INFO` | `mode=SIM` |
| `SET_DRIVE 30` | heating LED dim |
| `SET_DRIVE 100` | heating LED bright |
| `SET_DRIVE -50` | heating LED off, cooling LED on about 5 s later |
| `STOP` | both off, fan LED stays on |
| `SIM_SPEED 50`, `SET_TEMP 40`, `START` | heating LED bright, dims as the chamber nears 40 °C |
| `SET_TEMP 5` | heating off, then cooling on |
| `SIM_FAULT HEATSINK` | both off, board LED blinks fast (FAULT) |
| `SIM_FAULT NONE`, wait, `CLEAR_FAULT` | back to STOPPED |

**The heating and cooling LEDs must never be on at the same time.**

Scripted run with plot (close the serial monitor first, it holds the port):

```
python tools/run_test.py --port COM6 --steps 40:3600,10:3600 --speed 50
```

---

## Run guide B: on the CTEC board

Build with `CTEC_SIMULATION 0`. Power up in stages, as the hardware team asked.
Do not skip a stage.

### Stage 1: USB only, sensors (done 2026-11-30)

12 V **not** connected. Flash, open the serial monitor.

| Check | Expected (room temperature) |
|---|---|
| `GET_INFO` | `fw=0.2.0 mode=HW` |
| `DATA:` lines | four numbers, no `NA`, e.g. `DATA:24.5,22.4,41.9,22.9` |
| `GET_STATUS` | `state=STOPPED faults=NONE`, every sensor with a value |
| Pinch the PT1000 element (white chip at the end of the blue/white wire) | 1st value rises within seconds |
| Hold the DS18B20 probe (steel tube, black cable) | 4th value rises |
| Breathe on the BME280 (silver square with a pin hole) | 3rd value (humidity) jumps |
| Unplug the DS18B20 | 4th value `NA`, `CTRL` state `2` faults `2` within about 6 s |
| Plug it back, then `CLEAR_FAULT` | `OK CLEAR_FAULT`, state back to `0` |

Do not send `START` or `SET_DRIVE` in this stage.

### Stage 2: 12 V on, Peltier disconnected

Do this with someone from the hardware team present.

1. Disconnect the Peltier from the BTS7960 output. 12 V on.
2. `SET_DRIVE 20` → multimeter on the BTS7960 output: a voltage.
3. `SET_DRIVE -20` → opposite polarity.
4. `STOP` → 0 V.

### Stage 3: first Peltier run

Only when: both fans mounted and spinning, heatsink and thermal paste in place,
DS18B20 fixed on the hot-side heatsink.

1. `SET_DRIVE 20` for 2 minutes. Watch the 1st value (chamber) and the 4th (heatsink).
2. Chamber rises → heating is RPWM, leave `TEC_HEAT_IS_RPWM 1`.
   Chamber falls → set `TEC_HEAT_IS_RPWM 0`, rebuild.
3. `STOP`.

### Stage 4: open-loop step tests

Close the door, wait until the chamber is stable, then (1–2 h each, stay nearby):

```
python tools/run_test.py --port COM6 --drive 30:5400      heating
python tools/run_test.py --port COM6 --drive -30:5400     cooling, another day
```

The logs give the chamber model (gain K, time constant τ, dead time θ) for PID tuning.

### Stage 5: closed loop

```
python tools/run_test.py --port COM6 --steps 30:3600,15:3600 --pid 12 0.035 0
```

Each run is saved in `logs/<run_id>/`: `metadata.json`, `measurements.csv`, `events.csv`, `plot.png`.

---

## Serial commands and output

USB serial, 115200, one command per line, LF. Replies start with `OK` or `ERR`.

| Command | Meaning |
|---|---|
| `PING` | `OK PONG` |
| `HELP` | list of commands |
| `GET_INFO` | firmware version, `SIM` / `HW`, last reset reason |
| `GET_STATUS` | state, setpoint, output, faults, every sensor (with the reason if invalid), door |
| `SET_TEMP <c>` | setpoint, −40 … 85 °C |
| `GET_TEMP` | chamber temperature and setpoint |
| `START` | PID closed loop on |
| `STOP` | output off |
| `SET_DRIVE <pct>` | open loop, fixed output −100 … +100 % (negative = cooling). *Not in protocol v1.0 yet* |
| `SET_PID <kp> <ki> <kd>` / `GET_PID` | PID gains (output % per °C, per °C·s, per °C/s) |
| `STREAM ON` / `OFF` / `<ms>` | status lines on, off, or period |
| `CLEAR_FAULT` | refused while the cause is present; goes to STOPPED, never restarts the output |
| `2350` | old format from `software/log.py`: setpoint 23.50 °C, reply `OK 23.500000` |

Simulation build only: `SIM_SPEED <n>` (1–200× faster), `SIM_FAULT SENSOR|HEATSINK|NONE`,
`SIM_AMBIENT <c>`, `SIM_MODEL <k_heat> <k_cool> <tau_s> <theta_s>`, `SIM_RESET`.

Status lines, once per second:

```
DATA:<PT1000 °C>,<BME280 °C>,<BME280 RH %>,<DS18B20 °C>      NA = no valid reading
DOOR:<1 no magnet / 0 magnet>
CTRL:<setpoint>,<output %>,<state>,<faults>,<time s>
```

- state: `0` STOPPED, `1` RUNNING, `2` FAULT, `3` MANUAL
- faults (bits): `1` CHAMBER_SENSOR, `2` HEATSINK_SENSOR, `4` HEATSINK_OVERTEMP, `8` CHAMBER_OVERTEMP

`DATA` and `DOOR` keep the format of `dummy_communication`, so `software/log.py` works unchanged.

---

## Safety behaviour

- At power-up the Peltier pins are driven low before anything else; the state is STOPPED.
- Checked every second, in every state:
  PT1000 or DS18B20 invalid 3 times in a row, chamber above 90 °C, heatsink above 65 °C
  → FAULT: Peltier off, fan 100 %, fault latched.
- `CLEAR_FAULT` is refused while the cause is still there, and never restarts the output.
- BTS7960: RPWM and LPWM are never on together; a reversal passes through 0 and waits 5 s.
- Watchdog: if the main loop hangs for 2 s, the Pico reboots with the outputs off.
- Hardware build: output limited to 50 % until the Peltier current is checked.

---

## Configuration

All in `src/config.h`.

| Setting | Now | Change when |
|---|---|---|
| `RTD_NOMINAL_OHM` / `RTD_REF_OHM` | 1000 / 4300 (PT1000) | different RTD or board |
| `TEC_HEAT_IS_RPWM` | 1 | stage 3 shows the opposite |
| `TEC_MAX_PCT` (hardware) | 50 % | Peltier rated current is known |
| `HEATSINK_MAX_C` | 65 °C | the hardware team gives a limit |
| `HAVE_HEATSINK_SENSOR` / `HAVE_HUMIDITY_SENSOR` / `HAVE_DOOR_SWITCH` | 1 / 1 / 1 | a sensor is removed |
| `PID_KP_DEF` / `PID_KI_DEF` / `PID_KD_DEF` | 12 / 0.035 / 0 | after tuning (use `SET_PID` while tuning) |

---

## Scripted tests and PC tests

`tools/run_test.py`:

```
--port COM6                    serial port
--steps 40:3600,10:3600        closed loop: setpoint:seconds, ...
--drive 30:7200                open loop: output %:seconds, ...
--pid 12 0.035 0               set gains first
--speed 50                     simulation only
--note "text"                  saved in metadata.json
```

Stops on its own after the last step, on a FAULT, or on Ctrl+C, and always sends `STOP`.

PC tests (no Pico needed), from this folder:

```
gcc -O2 -Wall -Wextra -Isrc tests/host_test.c src/pid.c src/tec_logic.c src/sim_plant.c -lm -o host_test
./host_test
```

---

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| "GDB Server Quit Unexpectedly" | You started debugging. Use *Compile* + *Run Project (USB)* |
| No Pico in the port list, only Bluetooth ports | Program not running: unplug and replug without BOOTSEL; check for an `RP2350` drive (still in BOOTSEL mode); try another cable |
| Fake values like `DATA:25.5,40.0` | An old `dummy_communication` build is flashed |
| `GET_INFO` says `mode=SIM` on the board | Set `CTEC_SIMULATION 0`, Clean CMake, compile, flash again |
| DS18B20 `NA`, `GET_STATUS` shows `ds18b20=nan:NO_PRESENCE` | Probe not plugged in or no pull-up / power |
| PT1000 `NA`, `pt1000=nan:INIT` or `:RTD_FAULT` | MAX31865 wiring or the PT1000 wire is broken |
| BME280 `NA` | See the reason in `GET_STATUS` (`NOT_FOUND` = wiring / address) |
| Serial port busy in Python | Stop the VS Code serial monitor first |
| Git shows `dummy_communication` files as modified | Line endings only (CRLF/LF), no real change; do not commit them |

---

## TODO

- [ ] Stage 2: BTS7960 output with 12 V, Peltier disconnected
- [ ] Mount the DS18B20 on the hot-side heatsink and confirm `HEATSINK_MAX_C`
- [ ] Stage 3: heating direction → `TEC_HEAT_IS_RPWM`
- [ ] Peltier rated current → `TEC_MAX_PCT`
- [ ] Stage 4: step tests; put the measured K, τ, θ into `sim_plant.c` and retune the PID
- [ ] Door: decide what happens when the door opens (now only reported)
- [ ] Add `SET_DRIVE`, the `MANUAL` state and the `CTRL:` line to the protocol document (with Jiachen)
