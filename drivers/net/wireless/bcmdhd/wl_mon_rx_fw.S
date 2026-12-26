/*
	* BCM4339 monitor RX/Radiotap hook.
	* Runtime address: 0x180180
	* Replaces the BL wl_monitor call at 0x18ceb4.
	*
	* This source is a mnemonic reconstruction of wl_mon_rx_code. It assembles
	* byte-for-byte to the 424-byte payload currently used by wl_mon_rx_fw.h.
	* Literal pool is explicit at offsets 0x194..0x1a4; do not move it.
	*
	* Build (GNU toolchain):
	*   arm-none-eabi-gcc -c -mcpu=cortex-r4 -mthumb wl_mon_rx_fw.S -o wl_mon_rx_fw.o
	*   arm-none-eabi-ld -EL -Ttext=0x180180 -e wl_mon_rx_hook \
	*       wl_mon_rx_fw.o -o wl_mon_rx_fw.elf
	*   arm-none-eabi-objcopy -O binary -j .text wl_mon_rx_fw.elf wl_mon_rx_fw.bin
	*/
.syntax unified
.cpu cortex-r4
.thumb
.section .text, "ax", %progbits
.balign 4
.global wl_mon_rx_hook
.type wl_mon_rx_hook, %function
.thumb_func
wl_mon_rx_hook:
	push    {r4, r5, r6, r7, lr}       /* 0x000 */
	add     r7, sp, #12                /* 0x002 */
	push.w  {r8, r9, r11}              /* 0x004 */
	mov     r4, r0                     /* 0x008 */
	ldr     r0, .Lflag                 /* 0x00a */
	mov     r6, r2                     /* 0x00c */
	mov     r5, r1                     /* 0x00e */
	ldr     r0, [r0]                   /* 0x010 */
	cbz     r0, .Loriginal             /* 0x012 */
	cbz     r4, .Lreturn               /* 0x014 */
	cbz     r5, .Lreturn               /* 0x016 */
	cbz     r6, .Lreturn               /* 0x018 */
	ldr     r0, [r6, #0x10]            /* 0x01a */
	cbz     r0, .Lreturn               /* 0x01c */
	ldrh    r0, [r6, #0x14]            /* 0x01e */
	cmp     r0, #6                     /* 0x020 */
	blo     .Lreturn                   /* 0x022 */
	ldr     r1, [r4, #8]               /* 0x024 */
	cbz     r1, .Lreturn               /* 0x026 */
	ldr.w   r8, [r1, #4]               /* 0x028 */
	cmp.w   r8, #0                     /* 0x02c */
	beq     .Lreturn                   /* 0x030 */
	movw    r1, #0x7ce                 /* 0x032 */
	cmp     r0, r1                     /* 0x036 */
	bhi     .Lreturn                   /* 0x038 */
	add.w   r1, r0, #0x22              /* 0x03a */
	ldr     r0, .Lfree                 /* 0x03e */
	sub.w   r2, r0, #0x10              /* 0x042 */
	mov     r9, r0                     /* 0x046 */
	mov     r0, r8                     /* 0x048 */
	blx     r2                         /* 0x04a */
	cbz     r0, .Lreturn               /* 0x04c */
	mov     r12, r0                    /* 0x04e */
	ldr     r0, [r0, #0x10]            /* 0x050 */
	cmp     r0, #0                     /* 0x052 */
	beq.w   .Lfree_new                 /* 0x054 */
	movs    r1, #0                     /* 0x056 */
	movs    r3, #0                     /* 0x058 */
.Lzero_loop:
	cmp     r3, #0x22                  /* 0x05a */
	beq     .Lheader_init              /* 0x05c */
	strb    r1, [r0, r3]               /* 0x05e */
	adds    r3, #1                     /* 0x060 */
	b       .Lzero_loop                /* 0x062 */
.Lreturn:
	pop.w   {r8, r9, r11}              /* 0x064 */
	pop     {r4, r5, r6, r7, pc}       /* 0x068 */
.Loriginal:
	ldr     r3, .Lorig                 /* 0x06a */
	mov     r0, r4                     /* 0x06c */
	mov     r1, r5                     /* 0x06e */
	mov     r2, r6                     /* 0x070 */
.Ltail_call:
	pop.w   {r8, r9, r11}              /* 0x072 */
	pop.w   {r4, r5, r6, r7, lr}       /* 0x076 */
	bx      r3                         /* 0x07a */
.Lheader_init:
	ldr     r1, [r5]                   /* 0x07c */
	ldr     r2, [r5, #0x18]            /* 0x07e */
	lsls    r1, r1, #31                /* 0x080 */
	mov.w   r1, #0x50                  /* 0x082 */
	it      eq                         /* 0x086 */
	moveq   r1, #0x10                  /* 0x088 */
	strb    r1, [r0, #0x10]            /* 0x08a */
	movs    r1, #0                     /* 0x08c */
	str     r2, [r0, #8]               /* 0x08e */
	str     r1, [r0, #0xc]            /* 0x090 */
	ldr     r1, .Lpresent              /* 0x092 */
	str     r1, [r0, #4]               /* 0x094 */
	mov.w   r1, #0x280000              /* 0x096 */
	str     r1, [r0]                   /* 0x09a */
	ldrb    r1, [r5, #8]               /* 0x09c */
	ldrb    r2, [r5, #0xa]             /* 0x09e */
	cmp     r1, #0xe                   /* 0x0a0 */
	strb    r2, [r0, #0x11]            /* 0x0a2 */
	bne     .Lnot_ch14                 /* 0x0a4 */
	movs    r1, #0x80                  /* 0x0a6 */
	movw    r3, #0x9b4                 /* 0x0a8 */
	b       .Lstore_channel            /* 0x0ac */
.Lnot_ch14:
	subs    r2, r1, #1                 /* 0x0ae */
	cmp     r2, #0xc                   /* 0x0b0 */
	bhi     .Lcheck_49                 /* 0x0b2 */
	add.w   r1, r1, r1, lsl #2         /* 0x0b4 */
	addw    r3, r1, #0x967              /* 0x0b8 */
	movs    r1, #0x80                  /* 0x0bc */
	b       .Lstore_channel            /* 0x0be */
.Lcheck_49:
	sub.w   r2, r1, #0xb6              /* 0x0c0 */
	uxth    r3, r2                     /* 0x0c4 */
	lsls    r2, r2, #15                /* 0x0c6 */
	orr.w   r2, r2, r3, lsr #1         /* 0x0c8 */
	uxth    r3, r2                     /* 0x0cc */
	cmp     r3, #8                     /* 0x0ce */
	bhs     .Lcheck_5ghz               /* 0x0d0 */
	uxtb    r2, r2                     /* 0x0d2 */
	movs    r3, #0xab                  /* 0x0d4 */
	lsr.w   r2, r3, r2                /* 0x0d6 */
	lsls    r2, r2, #31                /* 0x0da */
	beq     .Lcheck_5ghz               /* 0x0dc */
	mov.w   r3, #0xfa0                 /* 0x0de */
	b       .Lstore_49                 /* 0x0e2 */
.Lcheck_5ghz:
	sub.w   r2, r1, #0x20              /* 0x0e4 */
	cmp     r2, #0x92                  /* 0x0e8 */
	bhs     .Lunknown_channel          /* 0x0ea */
	movw    r3, #0x1388                /* 0x0ec */
.Lstore_49:
	add.w   r1, r1, r1, lsl #2         /* 0x0f0 */
	add     r3, r1                     /* 0x0f4 */
	mov.w   r1, #0x100                 /* 0x0f6 */
	b       .Lstore_channel            /* 0x0fa */
.Lunknown_channel:
	movs    r3, #0                     /* 0x0fc */
	movs    r1, #0                     /* 0x0fe */
.Lstore_channel:
	strh    r3, [r0, #0x12]            /* 0x100 */
	ldr     r3, [r5, #0x2c]            /* 0x102 */
	strh    r1, [r0, #0x14]            /* 0x104 */
	cmp     r3, #2                     /* 0x106 */
	beq     .Lofdm                     /* 0x108 */
	cmp     r3, #1                     /* 0x10a */
	bne     .Lsignal                   /* 0x10c */
	movs    r2, #0x20                  /* 0x10e */
	b       .Lenc_flags                /* 0x110 */
.Lofdm:
	movs    r2, #0x40                  /* 0x112 */
.Lenc_flags:
	orrs    r1, r2                     /* 0x114 */
	strh    r1, [r0, #0x14]            /* 0x116 */
.Lsignal:
	ldrd    r1, r2, [r5, #0x20]        /* 0x118 */
	cmp     r3, #3                     /* 0x11c */
	strb    r1, [r0, #0x16]            /* 0x11e */
	strb    r2, [r0, #0x17]            /* 0x120 */
	bne     .Lcopy_frame               /* 0x122 */
	movs    r1, #0x3f                  /* 0x124 */
	strb    r1, [r0, #0x18]            /* 0x126 */
	ldrb    r1, [r5, #0xd]             /* 0x128 */
	subs    r2, r1, #1                 /* 0x12a */
	cmp     r2, #2                     /* 0x12c */
	blo     .Lht_width                 /* 0x12e */
	cmp     r1, #0x40                  /* 0x130 */
	beq     .Lldpc                     /* 0x132 */
	cmp     r1, #8                     /* 0x134 */
	beq     .Lsgi                      /* 0x136 */
	cmp     r1, #0x30                  /* 0x138 */
	beq     .Lstbc                     /* 0x13a */
	cmp     r1, #4                     /* 0x13c */
	bne     .Lcopy_mcs                 /* 0x13e */
	movs    r1, #3                     /* 0x140 */
	b       .Lset_mcs_flags            /* 0x142 */
.Lldpc:
	movs    r1, #0x10                  /* 0x144 */
	b       .Lset_mcs_flags            /* 0x146 */
.Lstbc:
	movs    r1, #0x60                  /* 0x148 */
	b       .Lset_mcs_flags            /* 0x14a */
.Lsgi:
	movs    r1, #4                     /* 0x14c */
.Lset_mcs_flags:
.Lht_width:
	ldrb    r2, [r0, #0x19]            /* 0x14e */
	orrs    r1, r2                     /* 0x150 */
	strb    r1, [r0, #0x19]            /* 0x152 */
.Lcopy_mcs:
	ldrb    r1, [r5, #0xc]             /* 0x154 */
	strb    r1, [r0, #0x1a]            /* 0x156 */
.Lcopy_frame:
	ldr     r1, .Lvendor               /* 0x158 */
	str     r1, [r0, #0x1c]            /* 0x15a */
	movs    r1, #6                     /* 0x15c */
	strh    r1, [r0, #0x20]            /* 0x15e */
	adds    r0, #0x22                  /* 0x160 */
	ldrh    r1, [r6, #0x14]            /* 0x162 */
	ldr     r3, [r6, #0x10]            /* 0x164 */
.Lcopy_loop_test:
	cbz     r1, .Lxmit                 /* 0x166 */
.Lcopy_loop:
	ldrb    r2, [r3], #1               /* 0x168 */
	subs    r1, #1                     /* 0x16c */
	strb    r2, [r0], #1               /* 0x16e */
	b       .Lcopy_loop_test           /* 0x172 */
.Lxmit:
	ldr     r0, [r4, #0x10]            /* 0x174 */
	cbz     r0, .Lfree_new             /* 0x176 */
	ldr     r1, [r0, #0x24]            /* 0x178 */
	cbz     r1, .Lfree_new             /* 0x17a */
	ldr     r2, [r1, #0x10]            /* 0x17c */
	cbz     r2, .Lfree_new             /* 0x17e */
	ldr     r3, [r2, #0xc]             /* 0x180 */
	cbz     r3, .Lfree_new             /* 0x182 */
	mov     r2, r12                    /* 0x184 */
	b       .Ltail_call                /* 0x186 */
.Lfree_new:
	mov     r0, r8                     /* 0x188 */
	mov     r1, r12                    /* 0x18a */
	movs    r2, #0                     /* 0x18c */
	mov     r3, r9                     /* 0x18e */
	b       .Ltail_call                /* 0x190 */
	nop                                /* 0x192 */
	.Lflag:
	.word   0x00180160
.Lfree:
	.word   0x0008c71d
.Lpresent:
	.word   0x4008006f
.Lvendor:
	.word   0x0058454e
.Lorig:
	.word   0x000270f1
.size wl_mon_rx_hook, .-wl_mon_rx_hook
