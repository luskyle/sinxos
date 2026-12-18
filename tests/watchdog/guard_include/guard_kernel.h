/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/types.h>
#define FAR
#define CODE
#define NXMUTEX_INITIALIZER {false}
typedef struct { bool held; } mutex_t;
typedef unsigned long irqstate_t;
struct inode { void *i_private; };
struct file { struct inode *f_inode; void *f_priv; };
struct file_operations
{
  int (*open)(struct file *);
  int (*close)(struct file *);
  int (*ioctl)(struct file *,int,unsigned long);
};
int register_driver(const char *,const struct file_operations *,unsigned int,void *);
int file_open(struct file *,const char *,int,...);
int file_close(struct file *);
int file_ioctl(struct file *,int,unsigned long);
int nxmutex_lock(mutex_t *);
int nxmutex_timedlock(mutex_t *,unsigned int);
int nxmutex_unlock(mutex_t *);
bool nxmutex_is_hold(mutex_t *);
bool up_interrupt_context(void);
irqstate_t enter_critical_section(void);
void leave_critical_section(irqstate_t);
int sched_lock(void);
int sched_unlock(void);
void *kmm_zalloc(size_t);
void kmm_free(void *);
uint32_t getreg32(unsigned long);
void putreg32(uint32_t,unsigned long);
void test_dsb(void);
void up_mdelay(unsigned int);
uint64_t test_cntfrq_el0(void);
uint64_t test_cntvct_el0(void);
#define read_sysreg(reg) test_##reg()
#define ARM64_DSB() test_dsb()
