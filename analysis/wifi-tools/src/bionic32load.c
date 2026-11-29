/* 32-bit ARM: load vendor Mali blob via Bionic dlopen; raw syscalls. */
#include <dlfcn.h>
#include <stdint.h>

static long sys_write(long fd, const char *s, long n) {
    register long r0 asm("r0") = fd;
    register const char *r1 asm("r1") = s;
    register long r2 asm("r2") = n;
    register long r7 asm("r7") = 4;  /* write */
    asm volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
    return r0;
}
static void puts_(const char *s) {
    long n=0; while (s[n]) n++;
    sys_write(1, s, n);
}
static void putp_(const char *tag, void *p) {
    puts_(tag);
    char buf[24]; int i=0;
    uint32_t v=(uint32_t)(uintptr_t)p;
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
    void *h = dlopen("/var/tmp/mali-libs32/libGLES_mali.so", RTLD_NOW);
    if (!h) { puts_("dlopen FAIL\n"); const char *e=dlerror(); if(e) puts_(e); return 1; }
    puts_("dlopen OK\n");
    putp_("handle=", h);
    putp_("eglInitialize=", dlsym(h, "eglInitialize"));
    putp_("glGetString=", dlsym(h, "glGetString"));
    return 0;
}
