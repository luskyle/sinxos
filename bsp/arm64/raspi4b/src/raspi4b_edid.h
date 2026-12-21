/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_edid.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/video/raspberrypi_edid.h"

/* Read the attached display's EDID through the validated Pi 4B mailbox
 * mapping and persistent DMA buffer.  This is read-only and performs no boot
 * call, mode/HDMI/framebuffer write, hot-plug action or node registration.
 * It requires the runtime FDT mailbox resources to translate the persistent
 * buffer address and does not retain ownership of the mailbox after return.
 */
int raspi4b_edid_read(struct raspberrypi_edid_s *edid);
