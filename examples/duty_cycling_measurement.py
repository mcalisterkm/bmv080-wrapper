#!/usr/bin/env python3
"""Duty-cycling measurement with the BMV080 sensor.

Usage:
    python3 examples/duty_cycling_measurement.py --bus 1 --addr 0x40
    python3 examples/duty_cycling_measurement.py   # falls back to env vars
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


def main():
    parser = argparse.ArgumentParser(description="Duty-cycled BMV080 measurement")
    parser.add_argument("--bus", type=int, default=int(os.environ.get("BMV080_I2C_BUS", "1")),
                        help="I2C bus number (default: BMV080_I2C_BUS or 1)")
    parser.add_argument("--addr", type=parse_addr,
                        default=parse_addr(os.environ.get("BMV080_I2C_ADDR", "0x40")),
                        help="Sensor I2C address (default: BMV080_I2C_ADDR or 0x40)")
    parser.add_argument("--iter", type=int, default=None,
                        help="Number of polling cycles (default: unlimited)")
    parser.add_argument("--interval", type=float, default=0.1,
                        help="Seconds between polling calls, at most 1 (default: 0.1)")
    parser.add_argument("--sleep-time", type=int, default=None, metavar="SECONDS",
                        help="Sensor off-time in whole seconds (default: SDK setting)")
    args = parser.parse_args()
    if args.iter is not None and args.iter < 0:
        parser.error("--iter must be non-negative")
    if not math.isfinite(args.interval) or not 0 < args.interval <= 1:
        parser.error("--interval must be a finite number greater than 0 and at most 1")
    if args.sleep_time is not None and not 2 <= args.sleep_time <= 65535:
        parser.error("--sleep-time must be between 2 and 65535 seconds")

    print(f"bmv080 duty-cycling measurement — bus {args.bus}, addr {args.addr:#04x}")

    try:
        with Bmv080Device(bus=args.bus, i2c_addr=args.addr) as sensor:
            print(f"sensor id: {sensor.get_sensor_id()}")
            if args.sleep_time is None:
                sensor.start_duty_cycling_measurement()
            else:
                sensor.start_duty_cycling_measurement(sleep_seconds=args.sleep_time)
            try:
                i = 0
                while args.iter is None or i < args.iter:
                    n = sensor.serve_interrupt()
                    out = sensor.get_output() if n else None
                    if out:
                        print(f"[{i:4d}] served={n} "
                              f"pm2.5={out['pm2_5_mass_concentration']:.1f} ug/m3 "
                              f"pm10={out['pm10_mass_concentration']:.1f} ug/m3 "
                              f"pm1={out['pm1_mass_concentration']:.1f} ug/m3 "
                              f"obstructed={out['is_obstructed']} "
                              f"t={out['runtime_in_sec']:.1f}s")
                    i += 1
                    time.sleep(args.interval)
            finally:
                sensor.stop_measurement()
    except KeyboardInterrupt:
        print("\nMeasurement stopped.")
    except (Bmv080Error, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        raise SystemExit(2)


if __name__ == "__main__":
    main()
