"""
Run a scripted test on the CTEC firmware and log the result.

Closed loop (PID), setpoint 40 degC for 1 h then 10 degC for 1 h:
    python tools/run_test.py --port COM6 --steps 40:3600,10:3600

Open loop step test (no PID), +30 % output for 2 h:
    python tools/run_test.py --port COM6 --drive 30:7200

Options:
    --speed 20          simulation only: run the simulated chamber 20x faster
    --pid 12 0.035 0    set PID gains before starting
    --note "text"       saved in metadata.json

Durations are in chamber seconds (simulated seconds in simulation mode).
Each run creates logs/<run_id>/ with metadata.json, measurements.csv,
events.csv, and plot.png if matplotlib is installed.
Ctrl+C stops the run and sends STOP.

Needs: pip install pyserial   (optional: pip install matplotlib)
"""
import argparse
import csv
import json
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

import serial

STATES = {0: "STOPPED", 1: "RUNNING", 2: "FAULT", 3: "MANUAL"}
DATA_FIELDS = ["chamber_c", "bme_temp_c", "humidity_pct", "heatsink_c"]
CTRL_FIELDS = ["setpoint_c", "output_pct", "state", "faults", "time_s"]
FIELDS = DATA_FIELDS + CTRL_FIELDS


def now_utc():
    return datetime.now(timezone.utc).isoformat(timespec="milliseconds")


def parse_steps(text):
    """'40:3600,10:3600' -> [(40.0, 3600.0), (10.0, 3600.0)]"""
    steps = []
    for part in text.split(","):
        value, duration = part.split(":")
        steps.append((float(value), float(duration)))
    return steps


def parse_fields(line, prefix, names):
    """'DATA:24.1,NA,...' -> {name: float}, NA -> nan. None if not that line."""
    if not line.startswith(prefix):
        return None
    values = line[len(prefix):].split(",")
    if len(values) != len(names):
        return None
    try:
        return {n: (float("nan") if v == "NA" else float(v)) for n, v in zip(names, values)}
    except ValueError:
        return None


class Device:
    def __init__(self, ser, events):
        self.ser = ser
        self.events = events
        self.pending_data = []

    def readline(self):
        return self.ser.readline().decode("utf-8", errors="replace").strip()

    def command(self, cmd, timeout=3.0):
        """Send one command, return the OK/ERR reply. DATA lines that arrive
        meanwhile are kept for the logger."""
        self.ser.write((cmd + "\n").encode("ascii"))
        self.ser.flush()
        self.events.writerow([now_utc(), "SENT", cmd])
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            line = self.readline()
            if not line:
                continue
            if line.startswith(("DATA:", "CTRL:", "DOOR:")):
                self.pending_data.append(line)
                continue
            self.events.writerow([now_utc(), "REPLY", line])
            if line.startswith("ERR"):
                raise RuntimeError(f"{cmd} -> {line}")
            if line.startswith("OK"):
                return line
        raise TimeoutError(f"no reply to {cmd}")


def plot(run_dir):
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except ImportError:
        return
    rows = list(csv.DictReader(open(run_dir / "measurements.csv", encoding="utf-8")))
    if not rows:
        return
    t = [float(r["time_s"]) / 60 for r in rows]
    t0 = t[0]
    t = [x - t0 for x in t]
    fig, (ax1, ax2) = plt.subplots(2, 1, sharex=True, figsize=(9, 6),
                                   gridspec_kw={"height_ratios": [2, 1]})
    ax1.plot(t, [float(r["chamber_c"]) for r in rows], label="chamber (PT1000)")
    ax1.plot(t, [float(r["setpoint_c"]) for r in rows], "--", label="setpoint")
    ax1.set_ylabel("temperature (°C)")
    ax1.legend()
    ax1.grid(alpha=0.3)
    ax2.plot(t, [float(r["output_pct"]) for r in rows])
    ax2.set_ylabel("Peltier output (%)")
    ax2.set_xlabel("time (min)")
    ax2.grid(alpha=0.3)
    fig.tight_layout()
    fig.savefig(run_dir / "plot.png", dpi=120)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", required=True, help="e.g. COM6 or /dev/cu.usbmodem1101")
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--steps", help="closed loop: setpoint:seconds,...")
    mode.add_argument("--drive", help="open loop: output_pct:seconds,...")
    ap.add_argument("--pid", nargs=3, type=float, metavar=("KP", "KI", "KD"))
    ap.add_argument("--speed", type=float, help="simulation speed-up (SIM build only)")
    ap.add_argument("--note", default="")
    args = ap.parse_args()

    steps = parse_steps(args.steps or args.drive)
    closed_loop = args.steps is not None

    started = datetime.now(timezone.utc)
    run_id = started.strftime("run_%Y%m%dT%H%M%SZ")
    run_dir = Path("logs") / run_id
    run_dir.mkdir(parents=True)

    with serial.Serial(args.port, 115200, timeout=1) as ser, \
         open(run_dir / "events.csv", "w", newline="", encoding="utf-8") as ef, \
         open(run_dir / "measurements.csv", "w", newline="", encoding="utf-8") as mf:

        events = csv.writer(ef)
        events.writerow(["timestamp_utc", "event", "details"])
        meas = csv.writer(mf)
        meas.writerow(["timestamp_utc"] + FIELDS + ["state_name"])

        time.sleep(2)                       # USB serial settles
        ser.reset_input_buffer()
        dev = Device(ser, events)

        info = dev.command("GET_INFO")
        if "mode=SIM" in info:
            dev.command("SIM_RESET")
        if args.speed:
            dev.command(f"SIM_SPEED {args.speed:g}")
        if args.pid:
            dev.command("SET_PID {} {} {}".format(*args.pid))
        pid = dev.command("GET_PID")
        dev.command("STREAM 1000")

        metadata = {
            "run_id": run_id,
            "started_at_utc": started.isoformat(timespec="seconds"),
            "port": args.port,
            "firmware": info,
            "mode": "closed_loop" if closed_loop else "open_loop",
            "steps": steps,
            "pid": pid,
            "sim_speed": args.speed,
            "note": args.note,
        }
        (run_dir / "metadata.json").write_text(json.dumps(metadata, indent=2), encoding="utf-8")

        def apply_step(i):
            value = steps[i][0]
            if closed_loop:
                dev.command(f"SET_TEMP {value:g}")
                if i == 0:
                    dev.command("START")
            else:
                dev.command(f"SET_DRIVE {value:g}")
            events.writerow([now_utc(), "STEP", f"{i}: {value:g} for {steps[i][1]:g} s"])
            print(f"step {i + 1}/{len(steps)}: {'setpoint' if closed_loop else 'output'} "
                  f"{value:g} for {steps[i][1]:g} s")

        step = 0
        t0 = None
        step_end = None
        last_data = None
        apply_step(0)

        try:
            while True:
                lines = dev.pending_data or [dev.readline()]
                dev.pending_data = []
                for line in lines:
                    d = parse_fields(line, "DATA:", DATA_FIELDS)
                    if d is not None:
                        last_data = d
                        continue
                    if line.startswith("DOOR:"):
                        continue
                    c = parse_fields(line, "CTRL:", CTRL_FIELDS)
                    if c is None:
                        if line:
                            events.writerow([now_utc(), "SERIAL", line])
                        continue
                    if last_data is None:
                        continue
                    d = {**last_data, **c}
                    if t0 is None:
                        t0 = d["time_s"]
                        step_end = t0 + steps[0][1]
                    state = STATES.get(int(d["state"]), "?")
                    meas.writerow([now_utc()] + [d[f] for f in FIELDS] + [state])
                    mf.flush()
                    print(f"\r t={d['time_s'] - t0:7.0f}s  T={d['chamber_c']:7.2f}  "
                          f"SP={d['setpoint_c']:6.2f}  out={d['output_pct']:6.1f}%  "
                          f"HS={d['heatsink_c']:6.2f}  {state:8s}", end="")
                    if state == "FAULT":
                        print("\nFAULT reported by the firmware, stopping.")
                        events.writerow([now_utc(), "FAULT", line])
                        raise KeyboardInterrupt
                    if d["time_s"] >= step_end:
                        step += 1
                        if step >= len(steps):
                            print("\nall steps done")
                            raise KeyboardInterrupt
                        print()
                        apply_step(step)
                        step_end += steps[step][1]
        except KeyboardInterrupt:
            pass
        finally:
            try:
                dev.command("STOP")
                if args.speed:
                    dev.command("SIM_SPEED 1")
            except Exception as e:                       # still save the log
                events.writerow([now_utc(), "STOP_FAILED", str(e)])
            events.writerow([now_utc(), "RUN_ENDED", run_id])

    plot(run_dir)
    print(f"saved to {run_dir}")


if __name__ == "__main__":
    sys.exit(main())
