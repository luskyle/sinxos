#pragma once

#include <stdint.h>
#include "sinxos/fs/ioctl.h"

#define WDIOC_START      _WDIOC(0x001)
#define WDIOC_STOP       _WDIOC(0x002)
#define WDIOC_GETSTATUS  _WDIOC(0x003)
#define WDIOC_SETTIMEOUT _WDIOC(0x004)
#define WDIOC_KEEPALIVE  _WDIOC(0x006)
#define WDFLAGS_ACTIVE   (1 << 0)
#define WDFLAGS_RESET    (1 << 1)

struct watchdog_status_s
{
  uint32_t flags;
  uint32_t timeout;
  uint32_t timeleft;
};
