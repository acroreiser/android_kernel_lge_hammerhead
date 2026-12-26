/*
 * Source of wl_mon_code[] in wl_mon_fw.h, for BCM4339 firmware 6.37.39.113.
 * Monitor mode TX: inject raw 802.11 frames (with a radiotap header) through
 * handle_sdio_xmit_request, in the way nexmon (seemoo-lab) does it.
 *
 * If assembled by hand:
 *   arm-none-eabi-gcc -c -mcpu=cortex-r4 -mthumb wl_mon_fw.S -o h.o
 *   arm-none-eabi-ld -EL -Ttext=0x180040 -e 0 h.o -o h.elf
 *   arm-none-eabi-objcopy -O binary -j .text h.elf code.bin
 *
 * The hook is installed at two places:
 *   WL_MON_CALL_SITE 0x182a9a  (b.w handle_sdio_xmit_request_ram inside
 *                               sdio_header_parsing_from_sk_buff)
 *   WL_MON_TABLE    0x180bcc  (RAM function table entry used by the ROM
 *                               handle_sdio_xmit_request stub)
 * The driver arms it with the flag at 0x180160 and must first take the SAE
 * hooks back, they share the RAM hole at 0x180040.
 *
 * Registers: r4 = sdio_hw, r5 = wlc, r6 = it_len + 4, r7 = p (sk_buff),
 *            r2 = p->data, r0 = rate (500 kbit/s units, 0 = hwrs_scb rate).
 * r3 in the prologue push only keeps the stack 8-byte aligned at calls.
 */
        .syntax unified
        .thumb
        .equ FLAG, 0x180160
        .equ D11HDRS, 0x8C97C         @ ROM: wlc_d11hdrs_ext
        .equ PRECENQ, 0x8C8EC         @ ROM: wlc_prec_enq
        .equ SENDQ, 0x8CA4C           @ ROM: wlc_send_q
        .equ FREESKB, 0x8C71C         @ ROM: pkt_buf_free_skb
        .equ ORIG, 0x183788           @ RAM: handle_sdio_xmit_request_ram
        .global monhook

        .thumb_func
monhook:                        @ (sdio_hw, p): every host data frame
        push    {r3, r4, r5, r6, r7, lr}
        mov     r4, r0
        mov     r7, r1
        ldr     r5, =FLAG
        ldr     r5, [r5]
        cmp     r5, #0
        beq     Lnormal                 @ not armed: firmware default path

        ldr     r5, [r4, #0x3c]         @ sdio_hw->primary dev
        ldr     r5, [r5, #0x18]         @ dev->softc = wl
        ldr     r5, [r5, #8]            @ wl->wlc

        ldr     r2, [r7, #0x10]         @ p->data: [BDC(4)][radiotap][802.11]
        cmp     r2, #0
        beq     Lnormal
        ldrh    r6, [r7, #0x14]         @ p->len
        cmp     r6, #12
        blo     Lnormal
        ldrh    r3, [r2, #4]            @ it_version | it_pad << 8
        cmp     r3, #0
        bne     Lnormal                 @ not a radiotap frame
        ldrh    r3, [r2, #6]            @ it_len
        cmp     r3, #8
        blo     Lfree                   @ malformed: drop
        cmp     r3, #0x100
        bhi     Lfree
        adds    r3, #4
        cmp     r3, r6
        bhi     Lfree
        mov     r6, r3                  @ bytes to strip (BDC + radiotap)

        ldr     r3, [r5, #0x10]         @ wlc->hw
        ldrb    r3, [r3, #0xa8]         @ hw->up
        cmp     r3, #0
        beq     Lfree

        ldr     r3, [r2, #8]            @ it_present
        movs    r4, #12                 @ first field offset from p->data
        tst     r3, #1
        beq     1f
        adds    r4, #8                  @ TSFT
1:      tst     r3, #2
        beq     2f
        adds    r4, #1                  @ FLAGS
2:      movs    r0, #0                  @ rate 0: take the hwrs_scb rateset
        tst     r3, #4
        beq     3f
        ldrb    r0, [r2, r4]            @ RATE
3:      adds    r2, r6                  @ p->data += it_len + 4
        str     r2, [r7, #0x10]
        ldrh    r3, [r7, #0x14]
        subs    r3, r6
        strh    r3, [r7, #0x14]         @ p->len -= it_len + 4

        ldr     r2, [r5, #0x20]         @ wlc->band
        ldr     r2, [r2, #0x18]         @ band->hwrs_scb
        str     r2, [r7, #0x30]         @ p->scb

        @ wlc_d11hdrs_ext(wlc, p, scb, 0, 0, 1, 1, 0, 0, rate, 0)
        movs    r3, #0
        push    {r3}                    @ (align pad) txh_off = 0
        push    {r3}                    @ txh_off = 0
        push    {r0}                    @ rspec_override = rate
        push    {r3}                    @ key = 0
        push    {r3}                    @ next_frag_len = 0
        movs    r4, #1
        push    {r4}                    @ queue = 1
        push    {r4}                    @ nfrag = 1
        push    {r3}                    @ frag = 0
        mov     r0, r5
        mov     r1, r7
        ldr     r6, =D11HDRS + 1
        blx     r6
        add     sp, #32

        ldr     r3, [r7, #0x20]         @ p->flags
        tst     r3, #0x80               @ WLF_TXHDR: the d11 header is built
        beq     Lfree

        ldr     r2, [r5, #0x5e8]        @ wlc->active_queue
        movs    r3, #5
        adds    r1, r2, #4
        mov     r0, r5
        mov     r2, r7
        ldr     r6, =PRECENQ + 1        @ wlc_prec_enq(wlc, qi + 4, p, 5)
        blx     r6
        cmp     r0, #0
        beq     Lfree

        ldr     r1, [r5, #0x5e4]
        mov     r0, r5
        ldr     r6, =SENDQ + 1          @ wlc_send_q(wlc, qi)
        blx     r6
        movs    r0, #0
        pop     {r3, r4, r5, r6, r7, pc}

Lfree:  ldr     r0, [r5, #4]            @ wlc->osh
        mov     r1, r7
        movs    r2, #0
        ldr     r6, =FREESKB + 1        @ pkt_buf_free_skb(osh, p, 0)
        blx     r6
        movs    r0, #0
        pop     {r3, r4, r5, r6, r7, pc}

Lnormal:
        mov     r0, r4
        mov     r1, r7
        pop     {r3, r4, r5, r6, r7, lr}
        ldr     r6, =ORIG + 1           @ handle_sdio_xmit_request_ram
        bx      r6
        .ltorg                          @ 0x180132..0x18013a (6 pool words)
