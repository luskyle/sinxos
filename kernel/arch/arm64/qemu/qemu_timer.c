/****************************************************************************
 * arch/arm64/src/qemu/qemu_timer.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.  The
 * ASF licenses this file to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance with the
 * License.  You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
 * License for the specific language governing permissions and limitations
 * under the License.
 *
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include "sinxos/libs/timers/arch_alarm.h"
#include "sinxos/arch/arch.h"

#include "arm64_arch.h"
#include "arm64_arch_timer.h"

/****************************************************************************
 * Private Functions
 ****************************************************************************/

#if !defined(CONFIG_SCHED_TICKLESS) && !defined(CONFIG_ALARM_ARCH)
static void qemu_process_ticks(uint64_t ticks)
{
#ifdef SINXOS_LEGACY_PERIODIC_TICKS
  while (ticks-- > 0)
    {
      nxsched_process_timer();
    }
#else
  nxsched_process_ticks(ticks);
#endif
}
#endif

/****************************************************************************
 * Public Functions
 ****************************************************************************/

void up_timer_initialize(void)
{
#if defined(CONFIG_SCHED_TICKLESS) || defined(CONFIG_ALARM_ARCH)
  up_alarm_set_lowerhalf(arm64_oneshot_initialize());
#else
  arm64_arch_timer_tick_initialize(qemu_process_ticks);
#endif
}

static void qemu_delay_us(uint64_t microseconds)
{
  uint64_t frequency = read_sysreg(cntfrq_el0);
  uint64_t ticks = (microseconds * frequency + 999999) / 1000000;
  uint64_t start = read_sysreg(cntpct_el0);

  while (read_sysreg(cntpct_el0) - start < ticks)
    {
      __asm__ volatile ("yield");
    }
}

void up_udelay(unsigned int microseconds)
{
  qemu_delay_us(microseconds);
}

void up_mdelay(unsigned int milliseconds)
{
  qemu_delay_us((uint64_t)milliseconds * 1000);
}
