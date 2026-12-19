// SPDX-License-Identifier: GPL-2.0
/*
 * memscan - fault-safe physical memory scanner for TZASC research.
 *
 * Reads a physical range through the linear map with probe_kernel_read(),
 * counts readable vs faulting pages and reports pages containing TEEGRIS
 * artifacts. Read-only: never writes to the scanned memory.
 *
 * insmod memscan.ko [start=0x80000000] [size=0x40000000] [step=0x1000]
 */
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/types.h>
#include <linux/uaccess.h>

static unsigned long start = 0x80000000UL;
static unsigned long size = 0x40000000UL;
static unsigned int step = 0x1000;
static unsigned int max_hits = 400;

module_param(start, ulong, 0444);
module_param(size, ulong, 0444);
module_param(step, uint, 0444);
module_param(max_hits, uint, 0444);
MODULE_PARM_DESC(start, "physical start address");
MODULE_PARM_DESC(size, "bytes to scan");
MODULE_PARM_DESC(step, "granularity in bytes");

static const u8 magic_tzar[] = { 0x7f, 0xa5, 0x54, 0x41 };

static int find_bytes(const u8 *hay, size_t n, const u8 *needle, size_t m)
{
	size_t i;

	if (m == 0 || m > n)
		return -1;
	for (i = 0; i + m <= n; i++)
		if (hay[i] == needle[0] && memcmp(hay + i, needle, m) == 0)
			return i;
	return -1;
}

static const char *classify(const u8 *buf, size_t n)
{
	if (find_bytes(buf, n, magic_tzar, sizeof(magic_tzar)) >= 0)
		return "tzar/SPKG-magic";
	if (find_bytes(buf, n, (const u8 *)"teegris", 7) >= 0)
		return "teegris";
	if (find_bytes(buf, n, (const u8 *)"TEEGRIS", 7) >= 0)
		return "TEEGRIS";
	if (find_bytes(buf, n, (const u8 *)"SEC2", 4) >= 0 &&
	    find_bytes(buf, n, (const u8 *)"\x7f" "ELF", 4) >= 0)
		return "SEC2+ELF";
	if (find_bytes(buf, n, (const u8 *)"SEC3", 4) >= 0 &&
	    find_bytes(buf, n, (const u8 *)"\x7f" "ELF", 4) >= 0)
		return "SEC3+ELF";
	if (find_bytes(buf, n, (const u8 *)"Samsung Secure OS", 17) >= 0)
		return "Samsung Secure OS";
	return NULL;
}

static int __init memscan_init(void)
{
	u8 *buf;
	unsigned long p, end, readable = 0, faults = 0, hits = 0;

	if (step == 0 || step > PAGE_SIZE)
		step = PAGE_SIZE;
	buf = kmalloc(PAGE_SIZE, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;
	end = start + size;
	if (end < start)
		end = ULONG_MAX;

	pr_info("memscan: start %#lx size %#lx step %#x\n", start, size, step);
	for (p = start; p < end; p += step) {
		const char *sig;

		if (probe_kernel_read(buf, (void *)__va(p), PAGE_SIZE) != 0) {
			faults++;
			continue;
		}
		readable++;
		sig = classify(buf, PAGE_SIZE);
		if (!sig)
			continue;
		pr_info("memscan: HIT phys %#lx sig %s head %02x%02x%02x%02x %02x%02x%02x%02x %02x%02x%02x%02x %02x%02x%02x%02x\n",
			p, sig, buf[0], buf[1], buf[2], buf[3], buf[4], buf[5], buf[6], buf[7],
			buf[8], buf[9], buf[10], buf[11], buf[12], buf[13], buf[14], buf[15]);
		if (max_hits && ++hits >= max_hits) {
			pr_info("memscan: hit limit reached, stopping\n");
			break;
		}
	}
	pr_info("memscan: done readable=%lu faults=%lu hits=%lu\n",
		readable, faults, hits);
	kfree(buf);
	return 0;
}

static void __exit memscan_exit(void)
{
}

module_init(memscan_init);
module_exit(memscan_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Fault-safe physical memory scanner for TZASC research");
