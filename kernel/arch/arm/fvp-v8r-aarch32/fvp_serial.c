/***************************************************************************
 * arch/arm/src/fvp-v8r-aarch32/fvp_serial.c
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
 ***************************************************************************/

/***************************************************************************
 * Included Files
 ***************************************************************************/

#include "sinxos-conf.h"
#include "sinxos/sys/types.h"
#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"
#include "sinxos/unistd.h"
#include "sinxos/string.h"
#include "sinxos/assert.h"
#include "sinxos/errno.h"
#include "sinxos/debug.h"

#include <sinxos/serial/uart_pl011.h>

#include "arm_internal.h"

#ifdef USE_SERIALDRIVER

/***************************************************************************
 * Public Functions
 ***************************************************************************/

/***************************************************************************
 * Name: arm_earlyserialinit
 *
 * Description:
 *   see arm_internal.h
 *
 ***************************************************************************/

void arm_earlyserialinit(void)
{
  /* Enable the console UART.  The other UARTs will be initialized if and
   * when they are first opened.
   */

#ifdef CONFIG_UART_PL011
  pl011_earlyserialinit();
#endif
}

/***************************************************************************
 * Name: arm_serialinit
 *
 * Description:
 *   see arm_internal.h
 *
 ***************************************************************************/

void arm_serialinit(void)
{
#ifdef CONFIG_UART_PL011
  pl011_serialinit();
#endif
}

#else /* USE_SERIALDRIVER */

void up_putc(int ch)
{
}

#endif /* USE_SERIALDRIVER */
