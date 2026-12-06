#!/usr/bin/env python3
"""Continuous measurement with the BMV080 sensor.

Usage:
    python3 examples/continuous_measurement.py --bus 1 --addr 0x40
    python3 examples/continuous_measurement.py   # falls back to env vars
"""
import argparse
import math
import os
import sys
import time

try:
    from bmv080_wrapper import Bmv080Device, Bmv080Error
except ImportError:
    # Fall back to the in-repo source tree (no install required).
    try:
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src"))
        from bmv080_wrapper import Bmv080Device, Bmv080Error
    except ImportError as exc:
        print("error: bmv080_wrapper not importable. Is it installed / on PYTHONPATH?\n"
              "       (set PYTHONPATH=src/ or build the extension first)", file=sys.stderr)
        print(f"original error: {exc}", file=sys.stderr)
        raise SystemExit(1)


def parse_addr(value):
    value = value.strip()
    try:
        return int(value, 0)
    except ValueError:
        raise argparse.ArgumentTypeError(f"invalid I2C address {value!r}")


def recover(sensor, step, stall_seconds):
    """First stall: restart measurement. If it stalls again: full sensor reset."""
    if step == 0:
        print(f"warning: no output for {stall_seconds:g}s, restarting measurement",
              file=sys.stderr)
        try:
            sensor.stop_measurement()
        except Bmv080Error:
            pass  # a wedged sensor may refuse stop; the reset below covers it
        sensor.start_continuous_measurement()
    else:
        print("warning: still no output, resetting sensor", file=sys.stderr)
        sensor.reset()
        sensor.start_continuous_measurement()


def main():
    parser = argparse.ArgumentParser(description="Continuous BMV080 measurement")
    parser.add_argument("--bus", type=int, default=int(os.environ.get("BMV080_I2C_BUS", "1")),
                        help="I2C bus number (default: BMV080_I2C_BUS or 1)")
    parser.add_argument("--addr", type=parse_addr,
                        default=parse_addr(os.environ.get("BMV080_I2C_ADDR", "0x40")),
                        help="Sensor I2C address (default: BMV080_I2C_ADDR or 0x40)")
    parser.add_argument("--iter", type=int, default=None,
                        help="Number of polling cycles (default: unlimited)")
    parser.add_argument("--interval", type=float, default=0.1,
                        help="Seconds between polling calls (default: 0.1)")
    parser.add_argument("--stall-seconds", type=float, default=5.0,
                        help="Seconds without output before recovery starts (default: 5)")
    args = parser.parse_args()
    if args.iter is not None and args.iter < 0:
        parser.error("--iter must be non-negative")
    if not math.isfinite(args.interval) or args.interval <= 0:
        parser.error("--interval must be a positive finite number")
    if not math.isfinite(args.stall_seconds) or args.stall_seconds <= 0:
        parser.error("--stall-seconds must be a positive finite number")

    print(f"bmv080 continuous measurement — bus {args.bus}, addr {args.addr:#04x}")

    try:
        with Bmv080Device(bus=args.bus, i2c_addr=args.addr) as sensor:
            print(f"sensor id: {sensor.get_sensor_id()}")
            print(f"driver version: {sensor.get_driver_version()}")
            sensor.start_continuous_measurement()
            try:
                i = 0
                last_output = time.monotonic()
                recovery_step = 0
                while args.iter is None or i < args.iter:
                    n = sensor.serve_interrupt()
                    out = sensor.get_output() if n else None
                    if out:
                        last_output = time.monotonic()
                        recovery_step = 0
                        print(f"[{i:4d}] served={n} "
                              f"pm2.5={out['pm2_5_mass_concentration']:.1f} ug/m3 "
                              f"pm10={out['pm10_mass_concentration']:.1f} ug/m3 "
                              f"pm1={out['pm1_mass_concentration']:.1f} ug/m3 "
                              f"obstructed={out['is_obstructed']} "
                              f"outside_range={out['is_outside_measurement_range']} "
                              f"t={out['runtime_in_sec']:.1f}s")
                    elif time.monotonic() - last_output > args.stall_seconds:
                        recover(sensor, recovery_step, args.stall_seconds)
                        recovery_step += 1
                        last_output = time.monotonic()
                    i += 1
                    time.sleep(args.interval)
            finally:
                sensor.stop_measurement()
    except KeyboardInterrupt:
        print("\nMeasurement stopped.")
    except Bmv080Error as exc:
        print(f"error: {exc}", file=sys.stderr)
        raise SystemExit(2)


if __name__ == "__main__":
    main()
