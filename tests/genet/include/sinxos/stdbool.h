#pragma once

/* Host models must use the host's bool definitions consistently, including
 * when a VFS/IRQ shim includes <stdbool.h> before a production driver header.
 */
#include <stdbool.h>
