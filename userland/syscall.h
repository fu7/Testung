/* Glass 67 user-space syscall wrappers (int 0x80). */
#pragma once

static inline int sys2(int n, int a, int b)
{
    int r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "b"(a), "c"(b) : "memory");
    return r;
}

static inline int slen(const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}

static inline void print(const char *s) { sys2(1, (int)s, slen(s)); }
static inline void exit(int code)       { sys2(0, code, 0); }
static inline int  getpid(void)         { return sys2(2, 0, 0); }
static inline void sleep_ms(int ms)     { sys2(3, ms, 0); }
static inline int  ticks(void)          { return sys2(4, 0, 0); }

static inline void print_num(int v)
{
    char buf[12];
    int i = 11;
    buf[i--] = 0;
    if (v == 0)
        buf[i--] = '0';
    int neg = v < 0;
    if (neg)
        v = -v;
    while (v && i >= 0) {
        buf[i--] = '0' + v % 10;
        v /= 10;
    }
    if (neg && i >= 0)
        buf[i--] = '-';
    print(&buf[i + 1]);
}
