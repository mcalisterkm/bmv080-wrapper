"""Exception hierarchy for the BMV080 wrapper."""
from __future__ import annotations


class Bmv080Error(RuntimeError):
    """Base class for all errors raised by the wrapper."""

    def __init__(self, message, status_code=None):
        super().__init__(message)
        self.status_code = status_code

    def __str__(self):
        base = super().__str__()
        if self.status_code is not None:
            return f"{base} (status={self.status_code})"
        return base


class Bmv080OpenError(Bmv080Error):
    """Opening the I2C bus or the SDK failed."""


class Bmv080UnavailableError(Bmv080Error):
    """The extension or SDK .so files could not be loaded at import time."""


class Bmv080DeviceError(Bmv080Error):
    """A runtime error against a device handle."""
