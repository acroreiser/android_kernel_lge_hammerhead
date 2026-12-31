/*
 * Source of wl_sae_code[] in wl_sae_fw.h, for BCM4339 firmware 6.37.39.113.
 *
 * If assembled by hand:
 *   arm-none-eabi-gcc -c -mcpu=cortex-r4 -mthumb wl_sae_fw.S -o h.o
 *   arm-none-eabi-ld -EL -Ttext=0x180040 -e 0 h.o -o h.elf
 *   arm-none-eabi-objcopy -O binary -j .text h.elf code.bin
 */
	.syntax unified
	.thumb
	.equ FLAG, 0x180140
	.equ RXCNT, 0x180144
	.equ BUF, 0x180200
	.global txhook, rxhook, origtx, akmhook

	.thumb_func
txhook:	@ r1 = frame control. One armed action frame becomes an auth frame
	push	{r3, r4}
	ldr	r4, =FLAG
	ldr	r3, [r4]
	cmp	r3, #1
	bne	1f
	cmp	r1, #0xd0
	bne	1f
	movs	r1, #0xb0
	movs	r3, #2
	str	r3, [r4]
1:	pop	{r3, r4}
origtx:	.hword 0xf034, 0xb958	@ b.w 0x1b430a (target of replaced TX instruction)

	.thumb_func
rxhook:	@ (wlc, wrxh, p, wlcif): keep received auth frames in a small ring
	push	{r4, r5, r6, r7, lr}
	ldr	r4, [r2, #0x10]
	ldrh	r5, [r2, #0x14]
	ldrb	r6, [r4, #6]
	ldr	r7, =0x180150
	lsrs	r3, r6, #4
	add	r7, r7, r3, lsl #2
	ldr	r3, [r7]
	adds	r3, #1
	str	r3, [r7]
	cmp	r6, #0xb0
	bne	3f
	ldr	r6, =RXCNT
	ldr	r7, [r6]
	cmp	r7, #4
	bhs	3f
	ldr	r6, =BUF
	add	r6, r6, r7, lsl #8
	strh	r5, [r6], #2
	cmp	r5, #252
	it	hi
	movhi	r5, #252
2:	ldrb	r3, [r4], #1
	strb	r3, [r6], #1
	subs	r5, #1
	bne	2b
	adds	r7, #1		@ publish the slot only when it is complete
	ldr	r6, =RXCNT
	str	r7, [r6]
3:	pop	{r4, r5, r6, r7, pc}
	.ltorg			@ 4 pool words at 0x1800a0..0x1800ac

	.thumb_func
akmhook: @ 0x1800b0: map SAE (8) and OWE (18) to PSK (2) in Beacon RSN IE
	cmp	r3, #8
	beq.n	1f
	cmp	r3, #18
	bne.n	4f
1:	movs	r3, #2
	movs	r2, #1
4:	uxtb	r2, r2
	cmp	r2, #1
	.hword 0xf00c, 0xbc44	@ b.w 0x18c94c

/*
 * wl_sae_wait_code[], assembled on its own at 0x1800c8 (-Ttext=0x1800c8).
 * Runs at 0x1a97c8, in the function that the firmware calls when the time for
 * an authentication or association is over; r0 = the interface.
 */
	.section .wait, "ax"
	.global waithook
	.thumb_func
waithook:
	ldr	r5, [r0, #0]		@ the two replaced instructions
	sub	sp, #56
	ldr	r3, [r5, #0]
	ldrb.w	r3, [r3, #36]		@ Wi-Fi is on, as the function checks itself
	cbz	r3, 9f
	ldr.w	r1, [r0, #784]
	ldr	r3, [r1, #8]
	cmp	r3, #10			@ association request sent, no answer yet
	bne.n	9f
	ldr	r2, 8f
	ldr	r3, [r2, #0]
	cbz	r3, 9f
	subs	r3, #1
	str	r3, [r2, #0]
	ldr	r0, [r5, #8]		@ start the same timer again, as at 0x1a7574
	ldr	r1, [r1, #0]
	mov.w	r2, #310
	movs	r3, #0
	bl	0x26fa0
	b.w	0x1a98ca		@ end of the function
9:	b.w	0x1a97cc		@ go on as before
	.balign 4
8:	.word	0x0018013c
