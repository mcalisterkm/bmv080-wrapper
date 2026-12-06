/*
 * _bmv080_wrapper.c — I2C plumbing + SDK glue for the Bosch BMV080 sensor.
 *
 * Linux /dev/i2c-N only (no SPI). Built from setup.py against a user-owned
 * SDK copy. This file is ours; no Bosch SDK content is copied here.
 */

#include <Python.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <fcntl.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>

#include "bmv080.h"

/* ---------------------------------------------------------------------- */
/* BMV080 callbacks                                                       */
/* ---------------------------------------------------------------------- */

typedef struct
{
    bmv080_handle_t sdk_handle;
    int i2c_fd;               /* open /dev/i2c-N fd */
    bmv080_output_t last_output;
    int have_output;          /* bool: has any data_ready callback fired? */
    int serve_count;          /* number of data_ready calls since last reset */
} Device;

/* Fixed-size device table. Each successful open() gets a slot in this table;
   the device id returned to Python is the slot index - it lets us avoid
   passing pointers back through the Python boundary safely. */
#define DEV_MAX 8
static Device devices[DEV_MAX];
static int dev_count = 0;
static int dev_used[DEV_MAX] = {0};

/* ---------------------------------------------------------------------- */
/* I2C I/O                                                                  */
/* ---------------------------------------------------------------------- */

/* POSIX read/write like the SDK's example combridge does:
   header (2 bytes) written first, then payload bytes read/written as MSB
   first. All bytes always transferred as 16-bit words. */

#define I2C_MAX_PAYLOAD_BYTES 2048 /* SDK Raspberry Pi transfer limit */

static int8_t bmv080_i2c_read(bmv080_sercom_handle_t handle, uint16_t header,
                              uint16_t* payload, uint16_t payload_length)
{
    Device* dev = (Device*)handle;

    if (dev == NULL || dev->i2c_fd < 0 || payload == NULL)
        return (int8_t)E_BMV080_ERROR_HW_READ;

    if (payload_length == 0 || payload_length > I2C_MAX_PAYLOAD_BYTES / sizeof(*payload))
        return (int8_t)E_BMV080_ERROR_HW_READ;

    uint16_t header_adjusted = (uint16_t)(header << 1);
    uint16_t rx_length = (uint16_t)(payload_length * 2);
    uint8_t buffer[2 + I2C_MAX_PAYLOAD_BYTES] = {0};

    buffer[0] = (uint8_t)((header_adjusted >> 8) & 0xFF);
    buffer[1] = (uint8_t)(header_adjusted & 0xFF);

    if (write(dev->i2c_fd, buffer, 2) < 0)
        return (int8_t)E_BMV080_ERROR_HW_READ;

    ssize_t n = read(dev->i2c_fd, &buffer[2], rx_length);
    if (n < 0)
        return (int8_t)E_BMV080_ERROR_HW_READ;
    if (n != (ssize_t)rx_length)
        return (int8_t)E_BMV080_ERROR_HW_READ;

    for (uint16_t i = 0; i < payload_length; i++)
    {
        uint16_t j = 2 + i * 2;
        uint16_t word = (uint16_t)((buffer[j] << 8) | buffer[j + 1]);
        payload[i] = word;
    }

    return (int8_t)E_BMV080_OK;
}

static int8_t bmv080_i2c_write(bmv080_sercom_handle_t handle, uint16_t header,
                               const uint16_t* payload, uint16_t payload_length)
{
    Device* dev = (Device*)handle;

    if (dev == NULL || dev->i2c_fd < 0 || payload == NULL)
        return (int8_t)E_BMV080_ERROR_HW_WRITE;

    if (payload_length == 0 || payload_length > I2C_MAX_PAYLOAD_BYTES / sizeof(*payload))
        return (int8_t)E_BMV080_ERROR_HW_WRITE;

    uint16_t header_adjusted = (uint16_t)(header << 1);
    uint16_t tx_length = (uint16_t)(2 + payload_length * 2);
    uint8_t buffer[2 + I2C_MAX_PAYLOAD_BYTES] = {0};

    buffer[0] = (uint8_t)((header_adjusted >> 8) & 0xFF);
    buffer[1] = (uint8_t)(header_adjusted & 0xFF);

    for (uint16_t i = 0; i < payload_length; i++)
    {
        uint16_t j = 2 + i * 2;
        buffer[j] = (uint8_t)((payload[i] >> 8) & 0xFF);
        buffer[j + 1] = (uint8_t)(payload[i] & 0xFF);
    }

    if (write(dev->i2c_fd, buffer, tx_length) < 0)
        return (int8_t)E_BMV080_ERROR_HW_WRITE;

    return (int8_t)E_BMV080_OK;
}

static int8_t bmv080_i2c_delay(uint32_t duration_in_ms)
{
    struct timespec ts = {
        .tv_sec = (time_t)(duration_in_ms / 1000),
        .tv_nsec = (long)(duration_in_ms % 1000) * 1000000L
    };
    if (nanosleep(&ts, NULL) != 0)
        return (int8_t)E_BMV080_ERROR_CALLBACK_DELAY;
    return (int8_t)E_BMV080_OK;
}

static uint32_t bmv080_tick_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

static void bmv080_data_ready(bmv080_output_t bmv080_output, void* callback_parameters)
{
    Device* dev = (Device*)callback_parameters;
    if (dev == NULL)
        return;
    dev->last_output = bmv080_output;
    dev->last_output.extended_info = NULL; /* never expose SDK-internal pointer */
    dev->have_output = 1;
    dev->serve_count += 1;
}

/* ---------------------------------------------------------------------- */
/* device table                                                           */
/* ---------------------------------------------------------------------- */

static Device* get_device(int dev_id)
{
    if (dev_id < 0 || dev_id >= DEV_MAX)
        return NULL;
    if (!dev_used[dev_id])
        return NULL;
    return &devices[dev_id];
}

/* ---------------------------------------------------------------------- */
/* Python API                                                             */
/* ---------------------------------------------------------------------- */

/* Insert a new-reference value into a dict and release the caller's reference. */
static int pydict_setitem(PyObject* dict, const char* key, PyObject* value)
{
    if (value == NULL)
    {
        /* Py*_From* already set the exception; nothing taken. */
        return 0;
    }
    int result = PyDict_SetItemString(dict, key, value);
    Py_DECREF(value);
    return result == 0;
}

#define SETITEM(dict, key, value)                                       \
    do {                                                                \
        if (!pydict_setitem((dict), (key), (value))) {                  \
            Py_DECREF(dict);                                            \
            return NULL;                                                \
        }                                                               \
    } while (0)

/* open(bus, i2c_addr) -> device_id (int)
   Raises RuntimeError with the SDK status code name / number on failure. */
static PyObject* extension_open(PyObject* self, PyObject* args)
{
    int bus, addr;
    if (!PyArg_ParseTuple(args, "ii", &bus, &addr))
        return NULL;

    /* find free slot */
    int slot = -1;
    for (int i = 0; i < DEV_MAX; i++)
    {
        if (!dev_used[i])
        {
            slot = i;
            break;
        }
    }
    if (slot < 0)
    {
        PyErr_SetString(PyExc_RuntimeError, "no free device slot");
        return NULL;
    }

    Device* dev = &devices[slot];
    memset(dev, 0, sizeof(*dev));
    dev->i2c_fd = -1;
    dev_used[slot] = 1;
    dev_count++;

    char i2c_path[64];
    snprintf(i2c_path, sizeof(i2c_path), "/dev/i2c-%d", bus);

    dev->i2c_fd = open(i2c_path, O_RDWR);
    if (dev->i2c_fd < 0)
    {
        PyErr_SetString(PyExc_RuntimeError, "failed to open /dev/i2c-N (check bus number and permissions)");
        devices[slot].i2c_fd = -1;
        dev_used[slot] = 0;
        dev_count--;
        return NULL;
    }

    if (ioctl(dev->i2c_fd, I2C_SLAVE, addr) < 0)
    {
        PyErr_SetString(PyExc_RuntimeError, "failed to set I2C address");
        close(dev->i2c_fd);
        devices[slot].i2c_fd = -1;
        dev_used[slot] = 0;
        dev_count--;
        return NULL;
    }

    bmv080_handle_t sdk_handle = NULL;
    bmv080_status_code_t status = bmv080_open(
        &sdk_handle,
        (bmv080_sercom_handle_t)dev,
        bmv080_i2c_read,
        bmv080_i2c_write,
        bmv080_i2c_delay);

    if (status != E_BMV080_OK)
    {
        PyErr_Format(PyExc_RuntimeError, "bmv080_open failed: status=%d", status);
        close(dev->i2c_fd);
        devices[slot].i2c_fd = -1;
        dev_used[slot] = 0;
        dev_count--;
        return NULL;
    }

    dev->sdk_handle = sdk_handle;

    PyObject* id = PyLong_FromLong((long)slot);
    if (id == NULL)
    {
        /* OOM on the return path: release the slot and the fd we just took. */
        bmv080_close(&dev->sdk_handle);
        if (dev->i2c_fd >= 0)
            close(dev->i2c_fd);
        dev->i2c_fd = -1;
        dev_used[slot] = 0;
        dev_count--;
        return NULL;
    }
    return id; /* new reference; ownership moves to Python */
}

static PyObject* extension_close(PyObject* self, PyObject* args)
{
    int dev_id;
    if (!PyArg_ParseTuple(args, "i", &dev_id))
        return NULL;

    Device* dev = get_device(dev_id);
    if (dev == NULL)
    {
        PyErr_SetString(PyExc_RuntimeError, "invalid device id");
        return NULL;
    }

    if (dev->sdk_handle != NULL)
    {
        bmv080_status_code_t status = bmv080_close(&dev->sdk_handle);
        if (status != E_BMV080_OK)
        {
            PyErr_Format(PyExc_RuntimeError, "bmv080_close failed: status=%d", status);
            return NULL;
        }
    }
    if (dev->i2c_fd >= 0)
    {
        int result = close(dev->i2c_fd);
        dev->i2c_fd = -1;
        if (result < 0)
            return PyErr_SetFromErrno(PyExc_OSError);
    }

    dev->have_output = 0;
    dev->serve_count = 0;
    dev_used[dev_id] = 0;
    dev_count--;

    Py_RETURN_NONE;
}

static PyObject* extension_start_continuous(PyObject* self, PyObject* args)
{
    int dev_id;
    if (!PyArg_ParseTuple(args, "i", &dev_id))
        return NULL;

    Device* dev = get_device(dev_id);
    if (dev == NULL)
    {
        PyErr_SetString(PyExc_RuntimeError, "invalid device id");
        return NULL;
    }

    bmv080_status_code_t status = bmv080_start_continuous_measurement(dev->sdk_handle);
    if (status != E_BMV080_OK)
    {
        PyErr_Format(PyExc_RuntimeError, "bmv080_start_continuous_measurement failed: status=%d", status);
        return NULL;
    }
    Py_RETURN_NONE;
}

static PyObject* extension_set_measurement_algorithm(PyObject* self, PyObject* args)
{
    int dev_id, mode;
    if (!PyArg_ParseTuple(args, "ii", &dev_id, &mode))
        return NULL;

    Device* dev = get_device(dev_id);
    if (dev == NULL)
    {
        PyErr_SetString(PyExc_RuntimeError, "invalid device id");
        return NULL;
    }
    if (mode != E_BMV080_MEASUREMENT_ALGORITHM_FAST_RESPONSE &&
        mode != E_BMV080_MEASUREMENT_ALGORITHM_BALANCED &&
        mode != E_BMV080_MEASUREMENT_ALGORITHM_HIGH_PRECISION)
    {
        PyErr_SetString(PyExc_ValueError, "invalid measurement algorithm");
        return NULL;
    }

    bmv080_measurement_algorithm_t algorithm = (bmv080_measurement_algorithm_t)mode;
    bmv080_status_code_t status = bmv080_set_parameter(dev->sdk_handle, "measurement_algorithm", &algorithm);
    if (status != E_BMV080_OK)
    {
        PyErr_Format(PyExc_RuntimeError, "setting measurement_algorithm failed: status=%d", status);
        return NULL;
    }
    Py_RETURN_NONE;
}

static PyObject* extension_start_duty_cycling(PyObject* self, PyObject* args)
{
    int dev_id;
    if (!PyArg_ParseTuple(args, "i", &dev_id))
        return NULL;

    Device* dev = get_device(dev_id);
    if (dev == NULL)
    {
        PyErr_SetString(PyExc_RuntimeError, "invalid device id");
        return NULL;
    }

    bmv080_status_code_t status = bmv080_start_duty_cycling_measurement(dev->sdk_handle, bmv080_tick_ms, E_BMV080_DUTY_CYCLING_MODE_0);
    if (status != E_BMV080_OK)
    {
        PyErr_Format(PyExc_RuntimeError, "bmv080_start_duty_cycling_measurement failed: status=%d", status);
        return NULL;
    }
    Py_RETURN_NONE;
}

static PyObject* extension_set_duty_cycle_sleep_time(PyObject* self, PyObject* args)
{
    int dev_id, sleep_seconds;
    if (!PyArg_ParseTuple(args, "ii", &dev_id, &sleep_seconds))
        return NULL;

    Device* dev = get_device(dev_id);
    if (dev == NULL)
    {
        PyErr_SetString(PyExc_RuntimeError, "invalid device id");
        return NULL;
    }
    if (sleep_seconds < 2 || sleep_seconds > UINT16_MAX)
    {
        PyErr_SetString(PyExc_ValueError, "sleep time must be between 2 and 65535 seconds");
        return NULL;
    }

    float integration_time = 0;
    bmv080_status_code_t status = bmv080_get_parameter(dev->sdk_handle, "integration_time", &integration_time);
    if (status != E_BMV080_OK)
    {
        PyErr_Format(PyExc_RuntimeError, "getting integration_time failed: status=%d", status);
        return NULL;
    }
    if (!isfinite(integration_time) || integration_time < 0)
    {
        PyErr_SetString(PyExc_RuntimeError, "SDK returned an invalid integration_time");
        return NULL;
    }

    double period_seconds = (double)integration_time + sleep_seconds;
    if (period_seconds > UINT16_MAX || period_seconds != (uint16_t)period_seconds)
    {
        PyErr_SetString(PyExc_ValueError, "integration time plus sleep time must be a whole number of seconds no greater than 65535");
        return NULL;
    }
    uint16_t period = (uint16_t)period_seconds;
    status = bmv080_set_parameter(dev->sdk_handle, "duty_cycling_period", &period);
    if (status != E_BMV080_OK)
    {
        PyErr_Format(PyExc_RuntimeError, "setting duty_cycling_period failed: status=%d", status);
        return NULL;
    }
    Py_RETURN_NONE;
}

/* Event-FIFO overflow is reported as a warning: measurement continues, and the
   next serve call drains the backlog. */
static int is_fifo_overflow_warning(bmv080_status_code_t status)
{
    return status == E_BMV080_WARNING_FIFO_EVENTS_OVERFLOW
        || status == E_BMV080_WARNING_FIFO_HW_BUFFER_SIZE;
}

/* Errors seen under close obstruction that are expected to clear on their own.
   They are retried a bounded number of times before being reported. */
static int is_recoverable_serve_error(bmv080_status_code_t status)
{
    return status == E_BMV080_ERROR_DC_CANCEL_RANGE
        || status == E_BMV080_ERROR_HW_READ;
}

#define SERVE_RETRY_ATTEMPTS 5
#define SERVE_RETRY_DELAY_NS 50000000L /* 50 ms */

static PyObject* extension_serve(PyObject* self, PyObject* args)
{
    int dev_id;
    if (!PyArg_ParseTuple(args, "i", &dev_id))
        return NULL;

    Device* dev = get_device(dev_id);
    if (dev == NULL)
    {
        PyErr_SetString(PyExc_RuntimeError, "invalid device id");
        return NULL;
    }

    bmv080_status_code_t status = E_BMV080_OK;
    for (int attempt = 0; attempt < SERVE_RETRY_ATTEMPTS; attempt++)
    {
        dev->serve_count = 0;
        status = bmv080_serve_interrupt(dev->sdk_handle, bmv080_data_ready, dev);
        if (!is_recoverable_serve_error(status))
            break;
        struct timespec ts = { 0, SERVE_RETRY_DELAY_NS };
        nanosleep(&ts, NULL);
    }
    if (status != E_BMV080_OK && !is_fifo_overflow_warning(status))
    {
        PyErr_Format(PyExc_RuntimeError, "bmv080_serve_interrupt failed: status=%d", status);
        return NULL;
    }
    PyObject* rc = PyLong_FromLong((long)dev->serve_count);
    return rc; /* new reference or NULL (PyErr already set) */
}

static PyObject* extension_reset(PyObject* self, PyObject* args)
{
    int dev_id;
    if (!PyArg_ParseTuple(args, "i", &dev_id))
        return NULL;

    Device* dev = get_device(dev_id);
    if (dev == NULL)
    {
        PyErr_SetString(PyExc_RuntimeError, "invalid device id");
        return NULL;
    }

    bmv080_status_code_t status = bmv080_reset(dev->sdk_handle);
    if (status != E_BMV080_OK)
    {
        PyErr_Format(PyExc_RuntimeError, "bmv080_reset failed: status=%d", status);
        return NULL;
    }
    Py_RETURN_NONE;
}

static PyObject* extension_stop(PyObject* self, PyObject* args)
{
    int dev_id;
    if (!PyArg_ParseTuple(args, "i", &dev_id))
        return NULL;

    Device* dev = get_device(dev_id);
    if (dev == NULL)
    {
        PyErr_SetString(PyExc_RuntimeError, "invalid device id");
        return NULL;
    }

    bmv080_status_code_t status = bmv080_stop_measurement(dev->sdk_handle);
    if (status != E_BMV080_OK)
    {
        PyErr_Format(PyExc_RuntimeError, "bmv080_stop_measurement failed: status=%d", status);
        return NULL;
    }
    Py_RETURN_NONE;
}

static PyObject* extension_get_output(PyObject* self, PyObject* args)
{
    int dev_id;
    if (!PyArg_ParseTuple(args, "i", &dev_id))
        return NULL;

    Device* dev = get_device(dev_id);
    if (dev == NULL)
    {
        PyErr_SetString(PyExc_RuntimeError, "invalid device id");
        return NULL;
    }

    if (!dev->have_output)
        Py_RETURN_NONE;

    bmv080_output_t out = dev->last_output;
    PyObject* dict = PyDict_New();
    if (dict == NULL)
        return NULL;

    SETITEM(dict, "runtime_in_sec", PyFloat_FromDouble(out.runtime_in_sec));
    SETITEM(dict, "pm2_5_mass_concentration", PyFloat_FromDouble(out.pm2_5_mass_concentration));
    SETITEM(dict, "pm1_mass_concentration", PyFloat_FromDouble(out.pm1_mass_concentration));
    SETITEM(dict, "pm10_mass_concentration", PyFloat_FromDouble(out.pm10_mass_concentration));
    SETITEM(dict, "pm2_5_number_concentration", PyFloat_FromDouble(out.pm2_5_number_concentration));
    SETITEM(dict, "pm1_number_concentration", PyFloat_FromDouble(out.pm1_number_concentration));
    SETITEM(dict, "pm10_number_concentration", PyFloat_FromDouble(out.pm10_number_concentration));
    SETITEM(dict, "is_obstructed", PyBool_FromLong(out.is_obstructed));
    SETITEM(dict, "is_outside_measurement_range", PyBool_FromLong(out.is_outside_measurement_range));

    return dict; /* new reference; ownership moves to Python */
}

static PyObject* extension_get_sensor_id(PyObject* self, PyObject* args)
{
    int dev_id;
    if (!PyArg_ParseTuple(args, "i", &dev_id))
        return NULL;

    Device* dev = get_device(dev_id);
    if (dev == NULL)
    {
        PyErr_SetString(PyExc_RuntimeError, "invalid device id");
        return NULL;
    }

    char id[13] = {0};
    bmv080_status_code_t status = bmv080_get_sensor_id(dev->sdk_handle, id);
    if (status != E_BMV080_OK)
    {
        PyErr_Format(PyExc_RuntimeError, "bmv080_get_sensor_id failed: status=%d", status);
        return NULL;
    }

    PyObject* s = PyUnicode_FromString(id);
    return s; /* new reference or NULL (PyErr already set) */
}

/* get_driver_version() — no device needed; version of the linked SDK driver */
static PyObject* extension_get_driver_version(PyObject* self, PyObject* args)
{
    uint16_t major = 0, minor = 0, patch = 0;
    char git_hash[12] = {0};
    int32_t num_commits_ahead = 0;

    bmv080_status_code_t status = bmv080_get_driver_version(&major, &minor, &patch, git_hash, &num_commits_ahead);
    if (status != E_BMV080_OK)
    {
        PyErr_Format(PyExc_RuntimeError, "bmv080_get_driver_version failed: status=%d", status);
        return NULL;
    }

    PyObject* dict = PyDict_New();
    if (dict == NULL)
        return NULL;
    SETITEM(dict, "major", PyLong_FromLong(major));
    SETITEM(dict, "minor", PyLong_FromLong(minor));
    SETITEM(dict, "patch", PyLong_FromLong(patch));
    SETITEM(dict, "git_hash", PyUnicode_FromString(git_hash));
    SETITEM(dict, "num_commits_ahead", PyLong_FromLong((long)num_commits_ahead));
    return dict; /* new reference; ownership moves to Python */
}

/* ---------------------------------------------------------------------- */
/* module                                                                 */
/* ---------------------------------------------------------------------- */

static PyMethodDef methods_extension[] = {
    {"open", extension_open, METH_VARARGS, "open(bus, i2c_addr) -> device_id"},
    {"close", extension_close, METH_VARARGS, "close(device_id)"},
    {"start_continuous", extension_start_continuous, METH_VARARGS, "start_continuous(device_id)"},
    {"set_measurement_algorithm", extension_set_measurement_algorithm, METH_VARARGS, "set_measurement_algorithm(device_id, algorithm)"},
    {"start_duty_cycling", extension_start_duty_cycling, METH_VARARGS, "start_duty_cycling(device_id)"},
    {"set_duty_cycle_sleep_time", extension_set_duty_cycle_sleep_time, METH_VARARGS, "set_duty_cycle_sleep_time(device_id, seconds)"},
    {"serve", extension_serve, METH_VARARGS, "serve(device_id) -> int (number of outputs)"},
    {"stop", extension_stop, METH_VARARGS, "stop(device_id)"},
    {"reset", extension_reset, METH_VARARGS, "reset(device_id)"},
    {"get_output", extension_get_output, METH_VARARGS, "get_output(device_id) -> dict or None"},
    {"get_sensor_id", extension_get_sensor_id, METH_VARARGS, "get_sensor_id(device_id) -> str"},
    {"get_driver_version", extension_get_driver_version, METH_VARARGS, "get_driver_version() -> dict"},
    {NULL, NULL, 0, NULL}
};

static struct PyModuleDef module_def = {
    PyModuleDef_HEAD_INIT,
    "_bmv080_wrapper",
    "I2C plumbing for the Bosch BMV080 sensor (I2C only)",
    -1,
    methods_extension,
};

PyMODINIT_FUNC PyInit__bmv080_wrapper(void)
{
    return PyModule_Create(&module_def);
}
