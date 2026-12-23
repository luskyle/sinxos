/****************************************************************************
 * drivers/media/bcm2711_hdmi_cec_dev.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/mutex.h"
#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "drivers/gpu/bcm2711_hdmi_cec_protocol.h"

#define BCM2711_HDMI_CEC_DEV_PATH_MAX 32u
#define BCM2711_HDMI_CEC_DEV_MAX_FRAME BCM2711_HDMI_CEC_MAX_MESSAGE

#define BCM2711_HDMI_CEC_IOC_SET_ADDRESS 0x1430
#define BCM2711_HDMI_CEC_IOC_GET_ADDRESS 0x1431
#define BCM2711_HDMI_CEC_IOC_STATUS      0x1432
#define BCM2711_HDMI_CEC_IOC_START       0x1433
#define BCM2711_HDMI_CEC_IOC_RECOVER     0x1434

struct bcm2711_hdmi_cec_dev_status_s
{
  uint8_t logical_address;
  uint8_t opened;
  uint8_t started;
  uint8_t fault;
  uint8_t reserved[4];
};

struct bcm2711_hdmi_cec_dev_ops_s
{
  int (*start)(void *context, uint8_t logical_address);
  int (*set_address)(void *context, uint8_t logical_address);
  int (*transmit)(void *context, const uint8_t *message, size_t length,
                  unsigned int attempts);
  int (*receive)(void *context, uint8_t *message, size_t *length);
  int (*stop)(void *context);
  int (*recover)(void *context);
  bool (*faulted)(void *context);
  void *context;
};

struct bcm2711_hdmi_cec_dev_s
{
  struct bcm2711_hdmi_cec_dev_s *identity;
  struct bcm2711_hdmi_cec_dev_ops_s ops;
  mutex_t lock;
  char path[BCM2711_HDMI_CEC_DEV_PATH_MAX];
  uint8_t logical_address;
  unsigned int opens;
  bool registered;
  bool started;
  bool fault;
};

int bcm2711_hdmi_cec_dev_register(struct bcm2711_hdmi_cec_dev_s *dev,
                                  const char *path,
                                  const struct bcm2711_hdmi_cec_dev_ops_s *ops);
int bcm2711_hdmi_cec_dev_unregister(struct bcm2711_hdmi_cec_dev_s *dev);
