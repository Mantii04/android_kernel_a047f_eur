/* init.c - minimal static init for the QEMU barebone test.
 * Mounts proc/sys/dev, reads the two kallsyms addresses from /proc/kallsyms,
 * loads /frida-agent.ko with lookup_name/each_symbol params, then powers off.
 * Built freestanding for aarch64 (no libc).
 */
typedef unsigned long u64;

static long
syscall6 (long n, long a, long b, long c, long d, long e, long f)
{
  register long x8 __asm__ ("x8") = n;
  register long x0 __asm__ ("x0") = a;
  register long x1 __asm__ ("x1") = b;
  register long x2 __asm__ ("x2") = c;
  register long x3 __asm__ ("x3") = d;
  register long x4 __asm__ ("x4") = e;
  register long x5 __asm__ ("x5") = f;
  __asm__ volatile ("svc #0"
      : "+r" (x0)
      : "r" (x8), "r" (x1), "r" (x2), "r" (x3), "r" (x4), "r" (x5)
      : "memory");
  return x0;
}

static long
syscall3 (long n, long a, long b, long c)
{
  return syscall6 (n, a, b, c, 0, 0, 0);
}

static long
syscall2 (long n, long a, long b)
{
  return syscall6 (n, a, b, 0, 0, 0, 0);
}

static long
syscall1 (long n, long a)
{
  return syscall6 (n, a, 0, 0, 0, 0, 0);
}

#define SYS_mount      40
#define SYS_openat     56
#define SYS_close      57
#define SYS_read       63
#define SYS_write      64
#define SYS_nanosleep  101
#define SYS_reboot     142
#define SYS_finit_module 273

#define AT_FDCWD (-100)
#define O_RDONLY 0
#define O_WRONLY 1

static unsigned long
strlen_ (const char * s)
{
  unsigned long n = 0;
  while (s[n] != '\0')
    n++;
  return n;
}

static void
puts_ (const char * s)
{
  syscall3 (SYS_write, 1, (long) s, strlen_ (s));
}

static void
puthex_ (unsigned long v)
{
  char buf[19];
  int i;
  buf[0] = '0';
  buf[1] = 'x';
  for (i = 0; i != 16; i++)
    {
      unsigned int nib = (v >> ((15 - i) * 4)) & 0xf;
      buf[2 + i] = (nib < 10) ? ('0' + nib) : ('a' + nib - 10);
    }
  buf[18] = '\0';
  puts_ (buf);
}

static int
str_eql (const char * a, const char * b)
{
  while (*a != '\0' && *a == *b)
  {
    a++;
    b++;
  }
  return *a == *b;
}

static int
ends_with (const char * s, const char * suffix)
{
  unsigned long ls = strlen_ (s), lf = strlen_ (suffix);
  if (lf > ls)
    return 0;
  return str_eql (s + ls - lf, suffix);
}

static void
sleep_ (long seconds)
{
  long ts[2];
  ts[0] = seconds;
  ts[1] = 0;
  syscall2 (SYS_nanosleep, (long) ts, 0);
}

static int
load_ko (const char * path, const char * params)
{
  long fd = syscall3 (SYS_openat, AT_FDCWD, (long) path, O_RDONLY);
  if (fd < 0)
    return (int) fd;
  return (int) syscall3 (SYS_finit_module, fd, (long) params, 0);
}

void
main (void)
{
  char params[128];
  char line[512];
  unsigned long lookup = 0, each = 0;
  int res, i, fd;

  syscall3 (SYS_mount, (long) "proc", (long) "/proc", (long) "proc");
  syscall3 (SYS_mount, (long) "sysfs", (long) "/sys", (long) "sysfs");
  syscall3 (SYS_mount, (long) "devtmpfs", (long) "/dev", (long) "devtmpfs");

  fd = syscall3 (SYS_openat, AT_FDCWD, (long) "/proc/sys/kernel/kptr_restrict", O_WRONLY);
  if (fd >= 0)
  {
    syscall3 (SYS_write, fd, (long) "0", 1);
    syscall1 (SYS_close, fd);
  }

  fd = syscall3 (SYS_openat, AT_FDCWD, (long) "/proc/kallsyms", O_RDONLY);
  if (fd >= 0)
  {
    long n;
    int len = 0;
    while ((n = syscall3 (SYS_read, fd, (long) (line + len), sizeof (line) - 1 - len)) > 0)
    {
      int start = 0;
      len += (int) n;
      line[len] = '\0';
      for (i = 0; i < len; i++)
      {
        if (line[i] != '\n')
          continue;
        line[i] = '\0';
        {
          const char * p = line + start;
          unsigned long addr = 0;
          while (*p != '\0' && *p != ' ')
          {
            char c = *p++;
            addr = addr * 16 + ((c <= '9') ? (c - '0') : (c - 'a' + 10));
          }
          if (ends_with (line, " T kallsyms_lookup_name"))
            lookup = addr;
          else if (ends_with (line, " T kallsyms_on_each_symbol"))
            each = addr;
        }
        start = i + 1;
      }
      if (start != 0)
      {
        int k;
        for (k = start; k < len; k++)
          line[k - start] = line[k];
        len -= start;
      }
    }
    syscall1 (SYS_close, fd);
  }

  puts_ ("init: lookup="); puthex_ (lookup);
  puts_ (" each="); puthex_ (each);
  puts_ ("\n");
  if (lookup == 0 || each == 0)
  {
    puts_ ("init: kallsyms not found, abort\n");
    goto done;
  }

  {
    char * p = params;
    const char * a = "lookup_name=";
    while (*a != '\0') *p++ = *a++;
    {
      int k;
      for (k = 15; k >= 0; k--)
      {
        unsigned int nib = (lookup >> (k * 4)) & 0xf;
        *p++ = (nib < 10) ? ('0' + nib) : ('a' + nib - 10);
      }
    }
    a = " each_symbol=";
    while (*a != '\0') *p++ = *a++;
    {
      int k;
      for (k = 15; k >= 0; k--)
      {
        unsigned int nib = (each >> (k * 4)) & 0xf;
        *p++ = (nib < 10) ? ('0' + nib) : ('a' + nib - 10);
      }
    }
    *p = '\0';
  }
  puts_ ("init: params="); puts_ (params); puts_ ("\n");

  res = load_ko ("/frida-agent.ko", params);
  puts_ ("init: finit_module = ");
  {
    char num[4];
    int neg = res < 0;
    unsigned int v = neg ? -res : res;
    num[0] = neg ? '-' : '+';
    num[1] = '0' + (v / 10) % 10;
    num[2] = '0' + v % 10;
    num[3] = '\0';
    puts_ (num);
  }
  puts_ ("\n");

  sleep_ (3);

  {
    long d = syscall3 (SYS_openat, AT_FDCWD, (long) "/dev/frida", O_RDONLY);
    if (d >= 0)
    {
      puts_ ("init: /dev/frida EXISTS\n");
      syscall1 (SYS_close, d);
    }
    else
      puts_ ("init: /dev/frida missing\n");
  }

done:
  sleep_ (1);
  syscall3 (SYS_reboot, 0xfee1dead, 0x28121969, 0x4321fedc);
  for (;;)
    ;
}

__asm__ (".global _start\n"
    "_start:\n"
    "  mov x29, #0\n"
    "  mov x30, #0\n"
    "  bl main\n"
    "1: b 1b\n");
