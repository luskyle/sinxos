#pragma once

/* The host model checks calls; only the real ARM64 build supplies dsb sy. */
#define ARM64_DSB() do { } while (0)
