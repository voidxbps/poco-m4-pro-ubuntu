.globl _start
_start:
    mov r0, sp
    ldr r0, [r0]        /* argc */
    add r1, sp, #4      /* argv */
    bl main
    mov r0, #0
    mov r7, #1          /* exit */
    svc #0
