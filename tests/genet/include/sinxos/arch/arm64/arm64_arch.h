#pragma once

#include <stdint.h>

uint32_t getreg32(unsigned long address);
void putreg32(uint32_t value, unsigned long address);

#define SCTLR_C_BIT (1u << 2)
#define read_sysreg(reg) test_read_##reg()
#define write_sysreg(value, reg) test_write_##reg(value)
#define ARM64_ISB() test_isb()
#define ARM64_DSB() do { } while (0)
#define ARM64_DMB() do { } while (0)
uint64_t test_read_sctlr_el1(void);
uint64_t test_read_csselr_el1(void);
uint64_t test_read_ccsidr_el1(void);
uint64_t test_read_cntfrq_el0(void);
uint64_t test_read_cntvct_el0(void);
uint64_t test_read_ttbr0_el1(void);
void test_write_csselr_el1(uint64_t value);
void test_isb(void);
