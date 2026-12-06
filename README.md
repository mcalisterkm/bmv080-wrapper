# bmv080-wrapper

## Release Note

A Python wrapper for the Bosch BMV080 (particulate matter) sensor SDK,
built for Linux / Raspberry Pi (I2C only).

> The Bosch BMV080 SDK is **not** part of this repository. 
> The BMV080 SDK SDK_V11.3.1 is available from Bosch [here](https://www.bosch-sensortec.com/en/products/environmental-sensors/particulate-matter-sensor/bmv080#software) 

The BMV080 is a small particulate sensor, using a laser and software algorithms to detect particulates in the air. iIt has two main features a) small size b) low power consumption.

## What this software does

- Wraps the Bosch Sensortec SDK (`lib_bmv080.so`) behind a small Python API.
- Speaks I2C over `/dev/i2c-N` (Linux) — no SPI.
- Provides two example python scripts: continuous measurement and duty-cycling measurement.
- No SDK files, no Bosch copyright, no SDK examples are committed or
  redistributed.

## Architecture

```
┌──────────────────────┐   Python (this repo)         ┌─────────────────────────┐
│  examples/*.py       │ ──────────────────────────▶  │ bmv080_wrapper/         │
│  (continuous, duty)  │                              │   wrapper.py            │
└──────────────────────┘                              │   _bmv080_wrapper.c     │
                                                      │   _constants.py         │
                                                      └──────────┬──────────────┘
                                                                 │ linked
                                                                 ▼
                                                ┌────────────────────────┐
                                                │ lib_bmv080.so          │  (Bosch, local)
                                                │ lib_postProcessor.so   │  (Bosch, local)
                                                └──────────┬─────────────┘
                                                           │ I2C  (/dev/i2c-N)
                                                           ▼
                                                         BMV080 sensor
```

## License & the SDK

The BMV080 Python wrapper is open source (MIT License)
The Bosch BMV080 SDK is **not**: it is licensed to you by Bosch individually. 
Concretely:

- Each user who wants to build this wrapper downloads the SDK from Bosch's
  website and accepts Bosch's software license agreement before use.
  The SDK is never committed or shipped in this repository.
- The Python Wrapper is compiled locally on the target machine against the local SDK

## Prerequisites

- Raspberry Pi running Raspberry Pi OS, **or** a Linux
  host with the Bosch Raspberry Pi-compatible SDK available
- Python 3.8+
- The Bosch BMV080 SDK - BMV080-SDK-v11.3.1
- A BMV080 module. In Dec 2026 three are available: 
    - SparkFun Air Quality PM1/PM2.5/PM10 Sensor - BMV080 (Qwiic)
    - BOSCH Sensortec BMV080 Shuttle Board
    - DFRobot/Fermion BMV080

Testing has only been carried out with the Bosch Shuttle Board (see sensor-wiring).

Recent releases of Raspbian have common Python modules distributed via a package manager, and the following packages are required: 
``` 
$ sudo apt install python3-dev
$ sudo apt install python3-build
$ sudo apt install i2c-tools
```
The BMV080 uses I2C which will need to be enabled on the target PI and can be enabled using raspi-config and the "Interface Options" menu. i2c-tools (apt install i2c-tools) is a useful utility to validate the I2C port your sensor is working on (i2cdetect -y 1).  The connection of the Shuttle Board to a PI is described in the folder sensor-wiring. 


## Build (on the target machine)

Bosch Sensortec provides ARMv8 64-bit and 32-bit libraries and an ARMv6
32-bit library. Set `BMV080_ARCH` to `armv8_a` for 64-bit ARMv8,
`armv8_a_hf` for 32-bit ARMv8, or `armv6` for 32-bit ARMv6.

The build needs to know where the SDK resides, and if you followed these instructions it will be here:
```bash
export BMV080_SDK_DIR="$HOME/bmv080-wrapper/BMV080-SDK-v11.3.1" # adjust to your SDK location
```
Bosch generally release new version annually, so this is likely to change. 

Optional env vars:

| Variable          | Meaning                                                | Default       |
|-------------------|--------------------------------------------------------|---------------|
| `BMV080_SDK_DIR`  | Path to the unpacked SDK root                          | required      |
| `BMV080_ARCH`     | `armv6`, `armv8_a`, or `armv8_a_hf`                    | auto-detect   |
| `BMV080_I2C_BUS`  | I2C bus number (e.g. `1`)                              | `1`           |
| `BMV080_I2C_ADDR` | Sensor I2C address (hex string, e.g. `0x40`)           | `0x40`        |

Note: BMV080_I2C_BUS and BMV080_I2C_ADDR are not required to build the module, they are runtime options. 

The build copies the user's SDK `lib_bmv080.so` and `lib_postProcessor.so` into
the built package directory (gitignored) so the extension can load them at
runtime. **Never commit these files.**

Build and install the wheel with the setting that matches your system:

For 64-bit Raspbian on ARMv8 hardware:

BMV080_ARCH=armv8_a python3 -m build --wheel
python3 -m pip install dist/*.whl

For 32-bit Raspbian on ARMv8 hardware:

BMV080_ARCH=armv8_a_hf python3 -m build --wheel
python3 -m pip install dist/*.whl

For 32-bit PI, PI Zero, PI Zero2 Raspbian on ARMv6 hardware:

BMV080_ARCH=armv6 python3 -m build --wheel
python3 -m pip install dist/*.whl

If you change the selected library, remove the previous build/ and dist/ directories before rebuilding so that an old wheel is not installed accidentally. A mismatched library can fail during linking with an error such as "file in wrong format". 


### Walkthrough of a build and install with Raspbian trixie 64bit on a PI4.
```
$ i2cdetect -y  1
     0  1  2  3  4  5  6  7  8  9  a  b  c  d  e  f
00:                         -- -- -- -- -- -- -- -- 
10: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- 
20: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- 
30: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- 
40: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- 
50: -- -- -- -- 54 -- -- -- -- -- -- -- -- -- -- -- 
60: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- 
70: -- -- -- -- -- -- -- --                         

```
The BMV080 sensor is present at 0x54.
 
Unzip the repo download, it should look like this:

```
<user>:~ $ cd bmv080-wrapper/
<user>:~/bmv080-wrapper $ ls -l
drwxr-xr-x 2 kpi kpi 4096 Dec  1 10:40 docs
drwxr-xr-x 2 kpi kpi 4096 Dec  1 10:40 examples
-rw-r--r-- 1 kpi kpi 1386 Dec  1 10:40 LICENSE
-rw-r--r-- 1 kpi kpi  867 Dec  1 10:40 pyproject.toml
-rw-r--r-- 1 kpi kpi 7162 Dec  1 17:00 README.md
drwxr-xr-x 2 kpi kpi 4096 Dec  1 10:40 scripts
-rw-r--r-- 1 kpi kpi 3705 Dec  1 10:40 setup.py
drwxr-xr-x 3 kpi kpi 4096 Dec  1 10:40 src
```

Unzip the Bosch SDK in the top level of the wrapper, it should look like this:

```
kpi@dev2:~/bmv080-wrapper $ ls -l
total 40
drwxr-xr-x 5 kpi kpi 4096 Dec  1 10:40 BMV080-SDK-v11.3.1
drwxr-xr-x 2 kpi kpi 4096 Dec  1 10:40 docs
drwxr-xr-x 2 kpi kpi 4096 Dec  1 10:40 examples
-rw-r--r-- 1 kpi kpi 1386 Dec  1 10:40 LICENSE
-rw-r--r-- 1 kpi kpi  867 Dec  1 10:40 pyproject.toml
-rw-r--r-- 1 kpi kpi 7162 Dec  1 17:00 README.md
drwxr-xr-x 2 kpi kpi 4096 Dec  1 10:40 scripts
-rw-r--r-- 1 kpi kpi 3705 Dec  1 10:40 setup.py
drwxr-xr-x 3 kpi kpi 4096 Dec  1 10:40 src

```
Create a Python virtual environment like this:
```
<user>:~/bmv080-wrapper $ python -m venv --system-site-packages ./
xuser>:~/bmv080-wrapper $ ls -l
total 56
drwxr-xr-x 2 kpi kpi 4096 Dec  1 18:28 bin
drwxr-xr-x 5 kpi kpi 4096 Dec  1 10:40 BMV080-SDK-v11.3.1
drwxr-xr-x 2 kpi kpi 4096 Dec  1 10:40 docs
drwxr-xr-x 2 kpi kpi 4096 Dec  1 10:40 examples
drwxr-xr-x 3 kpi kpi 4096 Dec  1 18:28 include
drwxr-xr-x 3 kpi kpi 4096 Dec  1 18:28 lib
lrwxrwxrwx 1 kpi kpi    3 Dec  1 18:28 lib64 -> lib
-rw-r--r-- 1 kpi kpi 1386 Dec  1 10:40 LICENSE
-rw-r--r-- 1 kpi kpi  867 Dec  1 10:40 pyproject.toml
-rw-r--r-- 1 kpi kpi  184 Dec  1 18:28 pyvenv.cfg
-rw-r--r-- 1 kpi kpi 7162 Dec  1 17:00 README.md
drwxr-xr-x 2 kpi kpi 4096 Dec  1 10:40 scripts
-rw-r--r-- 1 kpi kpi 3705 Dec  1 10:40 setup.py
drwxr-xr-x 3 kpi kpi 4096 Dec  1 10:40 src
<user>:~/bmv080-wrapper $ source bin/activate ./

```
The last line above activates the virtual environment, which has added bin and lib folders containing the local python environment.a

Now we set the environment variables for this build and run it.
```
(bmv080-wrapper) <user>:~/bmv080-wrapper $ export BMV080_SDK_DIR=$HOME/bmv080-wrapper/BMV080-SDK-v11.3.1
(bmv080-wrapper) <user>:~/bmv080-wrapper $ export BMV080_ARCH=armv8_a
(bmv080-wrapper) <user>:~/bmv080-wrapper $ python3 -m build --wheel
(bmv080-wrapper) <user>:~/bmv080-wrapper $ python3 -m pip install  dist/*.whl
Successfully built bmv080_wrapper-0.1.0-cp311-cp311-linux_aarch64.whl
(bmv080-wrapper) kpi@dev2:~/bmv080-wrapper $ python3 -m pip install dist/*.whl
Looking in indexes: https://pypi.org/simple, https://www.piwheels.org/simple
Processing ./dist/bmv080_wrapper-0.1.0-cp311-cp311-linux_aarch64.whl
Installing collected packages: bmv080-wrapper
Successfully installed bmv080-wrapper-0.1.0

```

### Walkthrough of a build and install with Raspbian trixie 32bit on a PI Zero.

Starting whith the bmv080-wrapper and SDK unpacked, the next step is to create the virtual environment.

````

<user>:~ $ cd bmv080-wrapper/
<user>:~/bmv080-wrapper $ python3 -m venv --system-site-packages ./
<user>:~/bmv080-wrapper $ export BMV080_SDK_DIR=$HOME/bmv080-wrapper/BMV080-SDK-v11.3.1

````
The PI Zero is 32bit and we can see this with the uname -a command, so the BMV080 library is 'armv6'.
```
(bmv080-wrapper) <user>:~/bmv080-wrapper  $ uname -a
Linux PI80 6.18.50-v7+ #2004 SMP Fri Sep 11 10:35:31 BST 2026 armv7l GNU/Linux
(bmv080-wrapper) <user>:~/bmv080-wrapper  $ export BMV080_ARCH=armv6
(bmv080-wrapper) <user>:~/bmv080-wrapper $ python3 -m build --wheel
* Creating isolated environment: venv+pip...
* Installing packages in isolated environment:
  - setuptools>=77
  - wheel
* Getting build dependencies for wheel...
......
......
......
adding 'bmv080_wrapper-0.1.0.dist-info/licenses/LICENSE'
adding 'bmv080_wrapper-0.1.0.dist-info/METADATA'
adding 'bmv080_wrapper-0.1.0.dist-info/WHEEL'
adding 'bmv080_wrapper-0.1.0.dist-info/top_level.txt'
adding 'bmv080_wrapper-0.1.0.dist-info/RECORD'
removing build/bdist.linux-armv7l/wheel
Successfully built bmv080_wrapper-0.1.0-cp313-cp313-linux_armv7l.whl
(bmv080-wrapper) kpi@PI80:~/bmv080-wrapper $ python3 -m pip install dist/*.whl
python3: No module named pip
````
The Lite versions of Raspbian with no desktop give the most issues with missing packages.

````
(bmv080-wrapper) <user>:~/bmv080-wrapper $ python3 -m pip install dist/*.whl
Looking in indexes: https://pypi.org/simple, https://www.piwheels.org/simple
Processing ./dist/bmv080_wrapper-0.1.0-cp313-cp313-linux_armv7l.whl
Installing collected packages: bmv080-wrapper
Successfully installed bmv080-wrapper-0.1.0
````
and a quick test

````
(bmv080-wrapper) <user>:~/bmv080-wrapper $ cd examples/
(bmv080-wrapper) <user>:~/bmv080-wrapper/examples $ python3 continuous_measurement.py --bus 1 --addr 0x54
bmv080 continuous measurement — bus 1, addr 0x54
sensor id: D0LP19161345
driver version: {'major': 24, 'minor': 4, 'patch': 1, 'git_hash': '19419a0a499', 'num_commits_ahead': -1}
[  18] served=1 pm2.5=38.0 ug/m3 pm10=53.0 ug/m3 pm1=17.0 ug/m3 obstructed=False outside_range=False t=1.9s
[  28] served=1 pm2.5=54.0 ug/m3 pm10=74.0 ug/m3 pm1=24.0 ug/m3 obstructed=False outside_range=False t=2.9s
[  37] served=1 pm2.5=50.0 ug/m3 pm10=68.0 ug/m3 pm1=23.0 ug/m3 obstructed=False outside_range=False t=4.0s
````



## Usage

### Continuous measurement

```bash
python3 examples/continuous_measurement.py --bus 1 --addr 0x54
```

### Duty-cycling measurement

```bash
python3 examples/duty_cycling_measurement.py --bus 1 --addr 0x54
```

Both scripts also read `BMV080_I2C_BUS` and `BMV080_I2C_ADDR` when CLI
arguments are not provided.

Both examples run until interrupted with Ctrl+C. Use `--iter N` to limit
the number of polling cycles, not the number of readings, and `--interval
SECONDS` to set the delay between polls (default: 0.1 seconds). For example:

```bash
python3 examples/duty_cycling_measurement.py --interval 0.2 --iter 200
```

In duty-cycling mode the SDK requires polling at least once per second, so
the example accepts intervals greater than 0 and at most 1 second. Allow for
processing and scheduling delays; 0.1 seconds is recommended by the SDK
example. This polling delay does not set the sensor's duty-cycle sleep time.

Set the sensor's off-time separately, in whole seconds:

```bash
python3 examples/duty_cycling_measurement.py --sleep-time 20
```

The SDK defines the period as integration time plus sleep time. The wrapper
reads the current integration time and sets the period accordingly before
starting the measurement. Sleep must be at least 2 seconds, and the resulting
period must be a whole number of seconds no greater than 65535. If omitted,
the SDK setting is unchanged (SDK defaults: 10 seconds integration and 30
seconds period, or 20 seconds sleep). The SDK may reject unsupported settings.
In Python, use `sensor.start_duty_cycling_measurement(sleep_seconds=20)`.
Rebuild and reinstall the extension after updating the wrapper. For example,
after rebuilding the wheel as described above, use `python3 -m pip install
--force-reinstall --no-deps dist/*.whl` to replace an already installed wheel
of the same version.

Stop measurements before closing the device. Explicit `close()` calls and
context-manager exits raise `Bmv080DeviceError` if cleanup fails. After a
failure, the device retains its cleanup state so `close()` can be retried;
for example, stop an active measurement first if the SDK rejected the close.

### Python API

Continuous measurement defaults to fast response. To select another algorithm
when creating the device:

```python
from bmv080_wrapper import Bmv080Device, MEASUREMENT_ALGORITHM_BALANCED

with Bmv080Device(bus=1, i2c_addr=0x40,
                  measurement_algorithm=MEASUREMENT_ALGORITHM_BALANCED) as sensor:
    # Start, poll, and stop the measurement here.
    pass
```

The choices for continuous measurement are `MEASUREMENT_ALGORITHM_FAST_RESPONSE` (low latency),
`MEASUREMENT_ALGORITHM_BALANCED` (balance of precision and response time),
and `MEASUREMENT_ALGORITHM_HIGH_PRECISION` (optimum precision).  The selection is applied before starting continuous measurement.  Continuous output is available every second regardless of the selected algorithm.
 
 For duty-cycling the SDK fixes measurements to fast response (`MEASUREMENT_ALGORITHM_FAST_RESPONSE`), and there are no other options.  


## Repo layout

```
bmv080-wrapper/
├── pyproject.toml            # metadata (no dependencies)
├── setup.py                  # builds the C extension against your local SDK
├── README.md
├── LICENSE                   # the wrapper's own code (ours)
├── .gitignore
├── .env.example
├── src/
│   └── bmv080_wrapper/
│       ├── __init__.py
│       ├── wrapper.py        # Bmv080Device, connect/from_env helpers
│       ├── _constants.py     # Bosch status-code / mode constants
│       ├── _bmv080_wrapper.c # the C extension (I2C + SDK plumbing)
│       └── exceptions.py     # Bmv080Error / Bmv080UnavailableError / ...
├── examples/
│   ├── continuous_measurement.py
│   └── duty_cycling_measurement.py
├── scripts/
│   └── verify_sdk.py         # check env var / SDK layout / arch match
└── docs/
    └── BUILDING.md           # deeper build notes
```

## License

The wrapper code (this repository, excluding Bosch SDK material and anything
copied under Bosch's license) is MIT.

The Bosch BMV080 SDK is © Bosch Sensortec GmbH and is covered by Bosch's
agreements. This project does not redistribute the SDK.
