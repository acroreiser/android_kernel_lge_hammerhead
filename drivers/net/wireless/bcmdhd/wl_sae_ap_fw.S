/*
 * Source of wl_sae_ap_code[] in wl_sae_ap_fw.h, for BCM4339 firmware 6.37.39.113.
 * WPA3 (SAE) for the hotspot: hostapd does the authentication.
 *
 *   arm-none-eabi-gcc -c -mcpu=cortex-r4 -mthumb wl_sae_ap_fw.S -o h.o
 *   arm-none-eabi-ld -EL -Ttext=0x180600 -e 0 h.o -o h.elf
 *   arm-none-eabi-objcopy -O binary -j .text h.elf code.bin
 */
	.syntax unified
	.thumb
	.equ SUP, 0x180740	@ 1: do not send the answer of the firmware
	.equ CNT, 0x180744	@ frames in the ring
	.equ RSN, 0x180748	@ RSN element (and RSNXE) from hostapd
	.equ RSNLEN, 0x180794	@ length of both
	.equ BUSY, 0x180798	@ the sender is still associated with PMF
	.equ BUF, 0x180200	@ 4 slots of 256 bytes
	.global authhook, sendhook, akmhook, rsnhook, suitehook, againhook

	.thumb_func
authhook:	@ r7 = auth body, sl = header, r4 = protected bit
	ldrh.w	r8, [r7]
	ldrh.w	fp, [r7, #2]
	ldr	r2, =SUP
	movs	r3, #0
	str	r3, [r2]
	cmp	r4, #0
	bne	9f
	cmp.w	r8, #3
	bne	9f
	ldr	r3, [sp, #0x160]	@ body length
	cmp	r3, #6
	blt	6f
	ldr	r1, [r2, #4]
	cmp	r1, #4
	bhs	5f
	push	{r4, r5, r6}
	ldr	r0, =BUF
	add	r0, r0, r1, lsl #8
	cmp	r3, #228
	it	hi
	movhi	r3, #228
	add.w	r4, r3, #24
	strh	r4, [r0], #2
	mov	r5, sl
	movs	r6, #24
1:	ldrb	r4, [r5], #1
	strb	r4, [r0], #1
	subs	r6, #1
	bne	1b
	mov	r5, r7
2:	ldrb	r4, [r5], #1
	strb	r4, [r0], #1
	subs	r3, #1
	bne	2b
	pop	{r4, r5, r6}
	adds	r1, #1		@ publish the slot only when it is complete
	str	r1, [r2, #4]
5:	cmp.w	fp, #2		@ only a good Confirm goes on, as open auth
	bne	6f
	ldr	r3, [r2, #(BUSY - SUP)]	@ PMF: anybody can send this frame, so the
	cmp	r3, #0			@ association stays; SA Query decides
	bne	6f
	ldrh	r3, [r7, #4]
	cmp	r3, #0
	bne	6f
	mov.w	r8, #0
	mov.w	fp, #1
	movs	r3, #1
	str	r3, [r2]
9:	cmp	r4, #0		@ the flags that the next instruction needs
	bx	lr
6:	b.w	0x1a2ffe	@ return, without an answer

	.thumb_func
sendhook:
	push	{r0, r1}
	ldr	r0, =SUP
	ldr	r1, [r0]
	cmp	r1, #0
	pop	{r0, r1}
	it	ne
	bxne	lr
	b.w	0x194388

	.thumb_func
akmhook:	@ take SAE (8) like PSK-SHA256 (6)
	ldrb	r3, [r4, #0x13]
	cmp	r3, #8
	it	eq
	moveq	r3, #6
	cmp	r3, #1
	bx	lr

	.thumb_func
rsnhook:	@ (wlc, buf, space, ...) returns the end of the element
	ldr	r3, =RSN
	ldr.w	ip, [r3, #(RSNLEN - RSN)]
	cmp	r2, ip
	blt	2f
1:	ldrb	r2, [r3], #1
	strb	r2, [r1], #1
	subs.w	ip, ip, #1
	bne	1b
2:	mov	r0, r1
	bx	lr

	.thumb_func
suitehook:	@ (suite, &wpa_auth, 0): the ROM does not know SAE, say WPA2-PSK
	ldrb	r3, [r0, #3]
	cmp	r3, #8
	beq	1f
	b.w	0x13a7c
1:	movs	r3, #0x80
	str	r3, [r1]
	movs	r0, #1
	bx	lr

	.thumb_func
againhook:	@ sb = auth body, [sp, #0x4c] = scb or 0
	ldr	r3, [sp, #0x4c]
	movs	r2, #0
	cbz	r3, 1f
	ldr	r2, [r3, #8]
	ubfx	r2, r2, #9, #1		@ PMF
	ldrb	r6, [r3, #0x1e]
	ubfx	r6, r6, #1, #1		@ associated
	ands	r2, r2, r6
1:	ldr	r6, =BUSY
	str	r2, [r6]
	cbz	r3, 2f
	ldrh.w	r2, [sb]
	cmp	r2, #3
	beq	2f
	bx	lr			@ not SAE: as before
2:	b.w	0x19a0f4
	.ltorg
