/* Puts Kobo's kernel and the board description where Kobo's boot loader puts them, then starts it. */
.syntax unified
.arm
.section .text,"ax"
.globl _start
_start: ldr r4,=image; ldr r5,=image_end; ldr r6,=0x40008000
1: ldmia r4!,{r0-r3}; stmia r6!,{r0-r3}; cmp r4,r5; blo 1b
 mov r0,#0; mvn r1,#0; ldr r2,=0x44000000; ldr r3,=0x40008000; bx r3
.ltorg
.balign 16
image: .incbin "Image"
.balign 16
image_end:
