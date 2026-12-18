/* tzasc_test.c - minimal probe: does writing to live kernel text trip TZASC/RKP?
 *
 * Load with:
 *   insmod tzasc_test.ko target=<addr of a kernel text word> patcher=<addr of aarch64_insn_patch_text_nosync>
 *
 * It writes the SAME value back through the kernel's own text-patching helper,
 * so nothing changes functionally - but the write attempt to the protected page
 * happens exactly as it does when frida patches fixup_exception.
 * If TZASC/RKP watches kernel text writes, the phone will panic here.
 */
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/types.h>

static unsigned long target;
module_param(target, ulong, 0444);
static unsigned long patcher;
module_param(patcher, ulong, 0444);

static int __init
tzasc_test_init (void)
{
  typedef int (* patch_text_nosync_func) (void * addr, u32 insn);
  patch_text_nosync_func patch;
  u32 before, after;
  int res;

  if (target == 0 || patcher == 0)
    {
      pr_err ("tzasc_test: need target= and patcher=\n");
      return -EINVAL;
    }

  patch = (patch_text_nosync_func) patcher;

  before = *(volatile u32 *) target;
  pr_info ("tzasc_test: target=0x%lx word=%08x patcher=%p\n", target, before, patch);

  res = patch ((void *) target, before);
  pr_info ("tzasc_test: patch same-value res=%d\n", res);

  after = *(volatile u32 *) target;
  pr_info ("tzasc_test: after=%08x\n", after);

  return -EINVAL;
}

static void __exit
tzasc_test_exit (void)
{
}

module_init (tzasc_test_init);
module_exit (tzasc_test_exit);

MODULE_LICENSE ("GPL");
MODULE_DESCRIPTION ("kernel text write probe");
