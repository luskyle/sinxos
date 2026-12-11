/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_console.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __BSP_ARM64_RASPI4B_SRC_RASPI4B_CONSOLE_H
#define __BSP_ARM64_RASPI4B_SRC_RASPI4B_CONSOLE_H

int raspi4b_console_register(void);
void raspi4b_console_error(const char *message, int error);

#endif
