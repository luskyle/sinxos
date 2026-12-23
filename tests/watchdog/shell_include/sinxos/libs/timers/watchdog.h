#pragma once
#include <stdbool.h>
#include <stdint.h>
#define WDIOC_START 0x001
#define WDIOC_STOP 0x002
#define WDIOC_GETSTATUS 0x003
#define WDIOC_SETTIMEOUT 0x004
#define WDIOC_KEEPALIVE 0x006
#define WDFLAGS_ACTIVE 1u
#define WDFLAGS_RESET 2u
struct watchdog_status_s
{
  uint32_t flags;
  uint32_t timeout;
  uint32_t timeleft;
};
