/* MicroPython for the tests, with the features of PythonExtra+: something that's
   missing on the calculator is also missing here. run.sh copies calculator.h
   from PythonExtra+'s own configuration. */
#include "calculator.h"
#include "variants/mpconfigvariant_common.h"

/* Only for the tests themselves */
#define MICROPY_PY_OS (1)
#define MICROPY_CAN_OVERRIDE_BUILTINS (1)
#define MICROPY_VFS (1)
#define MICROPY_VFS_POSIX (1)
#define MICROPY_READER_VFS (1)
#define MICROPY_MODULE___FILE__ (1)
