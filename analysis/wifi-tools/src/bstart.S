.globl _start
_start:
    ldr x0, [sp]          /* argc */
    add x1, sp, #8        /* argv */
    bl main
    mov x0, #0
    mov x8, #93           /* exit */
    svc #0
