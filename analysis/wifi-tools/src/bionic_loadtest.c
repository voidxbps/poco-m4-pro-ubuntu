/* Test: load the vendor Mali blob via Bionic dlopen; raw-syscall output. */
#include <dlfcn.h>
#include <stdint.h>

static long sys_write(long fd, const char *s, long n) {
    register long x0 asm("x0") = fd;
    register const char *x1 asm("x1") = s;
    register long x2 asm("x2") = n;
    register long x8 asm("x8") = 64;
    asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    return x0;
}
static void puts_(const char *s) {
    long n=0; while (s[n]) n++;
    sys_write(1, s, n);
}
static void putp_(const char *tag, void *p) {
    puts_(tag);
    char buf[32]; int i=0;
    uint64_t v=(uint64_t)p;
    if(!v){buf[i++]='0';} else {
      char tmp[16]; int j=0;
      while(v){tmp[j++]="0123456789abcdef"[v&15]; v>>=4;}
      while(j) buf[i++]=tmp[--j];
    }
    buf[i++]='\n';
    sys_write(1, buf, i);
}

int main(void)
{
    void *h = dlopen("/var/tmp/mali-libs/libGLES_mali.so", RTLD_NOW);
    if (!h) { puts_("dlopen FAIL\n"); const char *e=dlerror(); if(e) puts_(e); return 1; }
    puts_("dlopen OK\n");
    putp_("handle=", h);
    putp_("eglInitialize=", dlsym(h, "eglInitialize"));
    putp_("glGetString=", dlsym(h, "glGetString"));
    return 0;
}
