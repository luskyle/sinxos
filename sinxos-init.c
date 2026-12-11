#include "sinxos-conf.h"
#include "sinxos/fs/fs.h"
#include "sinxos/stdint.h"
#include "sinxos/sys/types.h"
#include <unwind.h>

#ifndef weak_function
#  define weak_function __attribute__((weak))
#endif

typedef void (*initializer_t)(void);

/* Link-time fallbacks for optional subsystems not linked in current profile. */
weak_function void binfmt_initialize(void) {}
weak_function int coredump_initialize(void) { return 0; }
weak_function void coredump_dump(pid_t pid) { (void)pid; }
weak_function int optee_register(void) { return 0; }
weak_function void mm_notify_pressure(size_t remaining, size_t largest)
{
    (void)remaining;
    (void)largest;
}
weak_function void x86_64_boardinitialize(void) {}

/* Fallback linker symbols expected by x86_64 startup and libc init paths. */
weak_function unsigned char _sbss[1];
weak_function unsigned char _ebss[1];
weak_function initializer_t _sinit[1] = {0};
weak_function initializer_t _einit[1] = {0};

/* Minimal unwind stubs for builds without libgcc unwinder linkage. */
weak_function _Unwind_Ptr _Unwind_GetIP(struct _Unwind_Context *context)
{
    (void)context;
    return (_Unwind_Ptr)0;
}

weak_function _Unwind_Word _Unwind_GetCFA(struct _Unwind_Context *context)
{
    (void)context;
    return (_Unwind_Word)0;
}

weak_function _Unwind_Reason_Code
_Unwind_Backtrace(_Unwind_Trace_Fn trace, void *trace_parameter)
{
    (void)trace;
    (void)trace_parameter;
    return _URC_END_OF_STACK;
}

extern void sinxos_start(void) __attribute__((weak));

int main(int argc, FAR char *argv[])
{
    (void)argc;
    (void)argv;

    sinxos_start();
}