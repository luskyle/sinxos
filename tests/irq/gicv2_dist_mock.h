/* SPDX-License-Identifier: Apache-2.0 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <errno.h>

#define CONFIG_ARM64_GIC_VERSION 2
#define CONFIG_ARM64_GICV2_LEGACY_IRQ0 32
#define CONFIG_GICD_BASE 0x10000UL
#define CONFIG_GICR_BASE 0x20000UL
#define NR_IRQS 160
#define GIC_IRQ_SGI0 0
#define GIC_IRQ_SGI7 7
#define GIC_IRQ_SGI15 15
#define GIC_IRQ_SPI 32
#define GIC_IS_SGI(n) ((n) <= GIC_IRQ_SGI15)
#define GICD_PIDR2_ARCH_MASK 0xf0
#define GICD_PIDR2_ARCH_GICV2 0x20
#define IRQ_TYPE_EDGE 1
#define SP_UNLOCKED 0
#define PCI_SLOT(devfn) ((devfn) >> 3)
#define DEBUGASSERT(condition) ((void)sizeof(condition))
#define DEBUGVERIFY(expression) ((void)sizeof(expression))
#define UNUSED(value) ((void)(value))
#define sinfo(...) ((void)0)
#define ierr(...) test_log_error()
#define OK 0

typedef unsigned int cpu_set_t;
typedef unsigned int irqstate_t;
typedef unsigned int spinlock_t;

uint32_t getreg32(uintptr_t address);
void putreg32(uint32_t value, uintptr_t address);
void test_log_error(void);
irqstate_t spin_lock_irqsave(spinlock_t *lock);
void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags);
void up_enable_irq(int irq);
void up_disable_irq(int irq);
void up_trigger_irq(int irq, cpu_set_t cpuset);
int up_prioritize_irq(int irq, int priority);
void up_affinity_irq(int irq, cpu_set_t cpuset);
int arm64_gicv_irq_trigger(int irq, bool edge);
void arm64_gic_irq_set_priority(unsigned int intid, unsigned int priority,
                                uint32_t flags);
#ifdef CONFIG_ARCH_TRUSTZONE_SECURE
void up_secure_irq(int irq, bool secure);
#endif
#ifdef CONFIG_SMP
#  define GIC_SMP_SCHED 1
#  define GIC_SMP_CALL 2
int irq_attach(int irq, int (*handler)(int, void *, void *), void *arg);
int arm64_smp_sched_handler(int irq, void *context, void *arg);
int nxsched_smp_call_handler(int irq, void *context, void *arg);
void arm64_gic_raise_sgi(unsigned int sgi, uint16_t cpuset);
#endif
