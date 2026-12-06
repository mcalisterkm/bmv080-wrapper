"""High-level Python API for the Bosch BMV080 sensor.

Usage::

    import time
    from bmv080_wrapper import Bmv080Device

    with Bmv080Device(bus=1, i2c_addr=0x40) as sensor:
        sensor.start_continuous_measurement()
        try:
            while True:
                if sensor.serve_interrupt():
                    print(sensor.get_output())
                time.sleep(0.1)
        finally:
            sensor.stop_measurement()
"""
from __future__ import annotations

import os
import re
from typing import Any, Dict, Optional

from .exceptions import Bmv080DeviceError, Bmv080OpenError, Bmv080UnavailableError
from ._constants import (
    DUTY_CYCLING_MODE_0,
    DEFAULT_I2C_ADDRESS,
    DEFAULT_I2C_BUS,
    MEASUREMENT_ALGORITHM_BALANCED,
    MEASUREMENT_ALGORITHM_FAST_RESPONSE,
    MEASUREMENT_ALGORITHM_HIGH_PRECISION,
    status_name,
)

try:  # pragma: no cover - import guard for environments without the extension
    from . import _bmv080_wrapper as _ext
except ImportError as exc:  # the built extension is missing / not on PATH
    _ext = None
    _IMPORT_ERROR = exc
else:
    _IMPORT_ERROR = None


def _require_ext():
    if _ext is None:
        raise Bmv080UnavailableError(
            "bmv080_wrapper._bmv080_wrapper could not be imported. "
            "Build the extension on the target machine first "
            "(see README.md). Original error: %s" % (_IMPORT_ERROR,)
        )


def _status_error(operation: str, exc: Exception) -> Bmv080DeviceError:
    """Map a raw RuntimeError to a typed error with a status hint."""
    return Bmv080DeviceError(f"{operation} failed: {exc}", status_code=None)


def _coerce_addr(value: Any) -> int:
    if isinstance(value, str):
        value = value.strip()
        try:
            value = int(value, 0)
        except ValueError as exc:
            # tolerate decimal or 0x-prefixed strings only
            raise ValueError(f"invalid I2C address {value!r} (expected hex like 0x40 or decimal)") from exc
    if not isinstance(value, int):
        raise ValueError(f"I2C address must be int or str, got {type(value).__name__}")
    if not (0 < value < 0x7F):
        raise ValueError(f"I2C address out of range: {value:#x}")
    return value


class Bmv080Device:
    """Context-managed handle to one BMV080 sensor on an I2C bus."""

    def __init__(
        self,
        bus: int = DEFAULT_I2C_BUS,
        i2c_addr: Any = DEFAULT_I2C_ADDRESS,
        *,
        measurement_algorithm: int = MEASUREMENT_ALGORITHM_FAST_RESPONSE,
        duty_cycling_mode: int = DUTY_CYCLING_MODE_0,
        auto_close: bool = True,
    ):
        _require_ext()
        self.bus = int(bus)
        self.i2c_addr = _coerce_addr(i2c_addr)
        if isinstance(measurement_algorithm, bool) or not isinstance(measurement_algorithm, int):
            raise TypeError("measurement_algorithm must be an integer")
        if measurement_algorithm not in (
            MEASUREMENT_ALGORITHM_FAST_RESPONSE,
            MEASUREMENT_ALGORITHM_BALANCED,
            MEASUREMENT_ALGORITHM_HIGH_PRECISION,
        ):
            raise ValueError("invalid measurement_algorithm")
        self.measurement_algorithm = measurement_algorithm
        self.duty_cycling_mode = int(duty_cycling_mode)
        self._auto_close = auto_close
        self._device_id: Optional[int] = None
        try:
            self._device_id = int(_ext.open(self.bus, self.i2c_addr))
        except RuntimeError as exc:
            raise Bmv080OpenError(str(exc)) from exc

    # -- context manager ---------------------------------------------------
    def __enter__(self) -> "Bmv080Device":
        return self

    def __exit__(self, exc_type, exc, tb):
        self.close()
        return False

    def __del__(self):
        if getattr(self, "_device_id", None) is not None:
            self.close()

    # -- lifecycle ---------------------------------------------------------
    def close(self) -> None:
        if self._device_id is None:
            return
        try:
            _ext.close(self._device_id)
        except (RuntimeError, OSError) as exc:
            raise _status_error("close", exc) from exc
        self._device_id = None

    # -- measurement --------------------------------------------------------
    def start_continuous_measurement(self) -> None:
        _require_ext()
        try:
            _ext.set_measurement_algorithm(self._device_id, self.measurement_algorithm)
            _ext.start_continuous(self._device_id)
        except RuntimeError as exc:
            raise _status_error("start_continuous_measurement", exc) from exc

    def start_duty_cycling_measurement(self, sleep_seconds: Optional[int] = None) -> None:
        """Start duty cycling, optionally setting the sensor's off-time in seconds."""
        _require_ext()
        if sleep_seconds is not None:
            if isinstance(sleep_seconds, bool) or not isinstance(sleep_seconds, int):
                raise TypeError("sleep_seconds must be an integer")
            if not 2 <= sleep_seconds <= 65535:
                raise ValueError("sleep_seconds must be between 2 and 65535")
        try:
            if sleep_seconds is not None:
                _ext.set_duty_cycle_sleep_time(self._device_id, sleep_seconds)
            _ext.start_duty_cycling(self._device_id)
        except RuntimeError as exc:
            raise _status_error("start_duty_cycling_measurement", exc) from exc

    def serve_interrupt(self) -> int:
        _require_ext()
        try:
            return int(_ext.serve(self._device_id))
        except RuntimeError as exc:
            raise _status_error("serve_interrupt", exc) from exc

    def stop_measurement(self) -> None:
        _require_ext()
        try:
            _ext.stop(self._device_id)
        except RuntimeError as exc:
            raise _status_error("stop_measurement", exc) from exc

    def reset(self) -> None:
        """Hardware and software reset. Parameters revert to defaults, so
        measurement must be started again afterwards."""
        _require_ext()
        try:
            _ext.reset(self._device_id)
        except RuntimeError as exc:
            raise _status_error("reset", exc) from exc

    # -- data --------------------------------------------------------------
    def get_output(self) -> Optional[Dict[str, Any]]:
        _require_ext()
        try:
            out = _ext.get_output(self._device_id)
        except RuntimeError as exc:
            raise _status_error("get_output", exc) from exc
        if out is None:
            return None
        out = dict(out)
        return out

    def get_sensor_id(self) -> str:
        _require_ext()
        try:
            return str(_ext.get_sensor_id(self._device_id))
        except RuntimeError as exc:
            raise _status_error("get_sensor_id", exc) from exc

    def get_driver_version(self) -> Dict[str, Any]:
        _require_ext()
        try:
            return dict(_ext.get_driver_version())
        except RuntimeError as exc:
            raise _status_error("get_driver_version", exc) from exc


def from_env(**overrides) -> Bmv080Device:
    """Build a device from ``BMV080_I2C_BUS`` / ``BMV080_I2C_ADDR`` env vars."""
    bus = overrides.pop("bus", None)
    addr = overrides.pop("i2c_addr", None)
    if bus is None:
        bus = os.environ.get("BMV080_I2C_BUS", str(DEFAULT_I2C_BUS))
    if addr is None:
        addr = os.environ.get("BMV080_I2C_ADDR", "0x40")
    return Bmv080Device(bus=int(bus), i2c_addr=addr, **overrides)
