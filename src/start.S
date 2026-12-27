.syntax unified
.cpu arm926ej-s
.arm
.section .entry,"ax"
.global _start
_start:
    b enter
#ifdef RAM_TRIAL
    .word 0x31525942
    .word 0x4259570e
    .space 24
#else
    .space 32
#endif
    .word 0x016f2818
    .word _start
    .word image_end
enter:
    msr cpsr_c, #0xd3
    ldr sp, =stack_top
    ldr r9, =0x8001c0c0
    ldr r9, [r9]
    mov r6, r0
    mov r7, r1
    mov r8, r2
    // The loader leaves caches off. Copy immutable code below the audio scratch stack.
    ldr r3, =fast_load
    ldr r4, =fast_start
    ldr r5, =fast_end
3:  ldmia r3!, {r0,r1}
    stmia r4!, {r0,r1}
    cmp r4, r5
    blo 3b
    mov r0, #0
    mcr p15, 0, r0, c7, c10, 4
    mov r0, r6
    mov r1, r7
    mov r2, r8
    // Keep U-Boot's cache state throughout this diagnostic build.
    ldr r3, =bss_start
    ldr r4, =bss_end
    mov r5, #0
    mov r6, #0
    mov r7, #0
    mov r8, #0
1:  cmp r3, r4
    stmialo r3!, {r5-r8}
    blo 1b
    mov r3, r9
    bl brain_main
2:  b 2b

#ifdef RAM_TRIAL
// Execute from OCRAM while replacing the old image at its link address.
// The new entry sets up its own stack before relocating its fast section.
.section .text.live_trial_jump,"ax"
.global trial_jump
trial_jump:
    mov r7, r2
    mov r2, r1
    mov r3, #0x42000000
    add r4, r3, #0x400000
    mov r5, r3
1:  ldr r6, [r4], #4
    str r6, [r5], #4
    subs r0, r0, #4
    bne 1b
    mcr p15, 0, r0, c7, c10, 4
    mcr p15, 0, r0, c7, c5, 0
    mov r1, r7
    bx r3
#endif

// No interrupts or recursive DMA service in render. All three arguments
// fit in registers. Preserve AAPCS alignment on both stacks.
.section .text.render_dma,"ax"
.global render_dma
.type render_dma,%function
render_dma:
    push {r4,lr}
    mov r4,sp
    ldr sp,=audio_stack_top
    bl render
    mov sp,r4
    pop {r4,pc}
.size render_dma,.-render_dma
