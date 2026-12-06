"""bmv080_wrapper — Python wrapper for the Bosch BMV080 particulate-matter SDK."""
from __future__ import annotations

from .exceptions import (
    Bmv080DeviceError,
    Bmv080Error,
    Bmv080OpenError,
    Bmv080UnavailableError,
)
from ._constants import (
    DUTY_CYCLING_MODE_0,
    MEASUREMENT_ALGORITHM_BALANCED,
    MEASUREMENT_ALGORITHM_FAST_RESPONSE,
    MEASUREMENT_ALGORITHM_HIGH_PRECISION,
    status_name,
    STATUS_CODES,
)
from .wrapper import Bmv080Device, from_env

__version__ = "0.1.0"

__all__ = [
    "Bmv080Device",
    "from_env",
    "Bmv080Error",
    "Bmv080OpenError",
    "Bmv080UnavailableError",
    "Bmv080DeviceError",
    "MEASUREMENT_ALGORITHM_FAST_RESPONSE",
    "MEASUREMENT_ALGORITHM_BALANCED",
    "MEASUREMENT_ALGORITHM_HIGH_PRECISION",
    "DUTY_CYCLING_MODE_0",
    "STATUS_CODES",
    "status_name",
    "__version__",
]
