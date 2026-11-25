/* Shim: the vendored drm_mode.h includes <linux/bits.h>, which older userspace headers (Debian bookworm) lack. */
#ifndef HS_SHIM_LINUX_BITS_H
#define HS_SHIM_LINUX_BITS_H
#ifndef __GENMASK
#define __GENMASK(h, l) (((~0UL) - (1UL << (l)) + 1) & (~0UL >> (8 * sizeof(long) - 1 - (h))))
#endif
#ifndef __KERNEL_DIV_ROUND_CLOSEST
#define __KERNEL_DIV_ROUND_CLOSEST(x, divisor) (((x) + (divisor) / 2) / (divisor))
#endif
#endif
