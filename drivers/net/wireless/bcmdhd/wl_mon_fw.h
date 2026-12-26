/*
 * Dongle patch for monitor-mode frame injection, only for BCM4339 firmware
 * 6.37.39.113 (r722271 CY). Generated from wl_mon_fw.S.
 *
 * The hook replaces handle_sdio_xmit_request: at the direct call site
 * WL_MON_CALL_SITE (inside sdio_header_parsing_from_sk_buff) and at the RAM
 * function table entry WL_MON_TABLE. Packets whose payload, behind the 4 byte
 * BDC header, starts with a radiotap header (it_version = it_pad = 0) are
 * stripped of BDC and radiotap and pushed out raw:
 *   wlc_d11hdrs_ext(wlc, p, wlc->band->hwrs_scb, 0, 0, 1, 1, 0, 0, rate, 0)
 *   wlc_prec_enq(wlc, wlc->active_queue + 4, p, 5)
 *   wlc_send_q(wlc, wlc->active_queue)
 * The ROM functions of the BCM4339 are used directly; wlc_info/wlcband
 * offsets were verified against this exact build. The SAE dongle hooks share
 * the same RAM hole (0x180040), the driver must take them back first.
 *
 * The dongle membytes iovar aligns every address down to 4 bytes: the call
 * site 0x182a9a is at a 2 mod 4 address, so the driver never reads or writes
 * it directly. It goes through the two aligned words around it, halfword by
 * halfword (wl_mon_callsite_read/write in wl_cfg80211.c).
 */
#ifndef _wl_mon_fw_h_
#define _wl_mon_fw_h_

#define WL_MON_CODE_ADDR	0x180040
#define WL_MON_FLAG_ADDR	0x180160	/* u32, 1 = inject radiotap frames */

#define WL_MON_CALL_SITE	0x182a9a	/* b.w handle_sdio_xmit_request_ram */
#define WL_MON_CALL_ORIG		0xbe75f000	/* f000 be75: hw1 | hw2 << 16 */
#define WL_MON_CALL_HOOK		0xbad1f7fd	/* f7fd bad1: b.w 0x180040 */

/* aligned word pair that contains the branch (0x182a98 and 0x182a9c) and
 * the branch halfwords: hw1 sits at the site (high half of word 0), hw2 at
 * the site + 2 (low half of word 1). The neighbour halfwords belong to the
 * surrounding firmware code and are preserved on write. */
#define WL_MON_CALL_W0		(WL_MON_CALL_SITE & ~3u)
#define WL_MON_CALL_HW1_ORIG	((WL_MON_CALL_ORIG >> 0) & 0xffffu)
#define WL_MON_CALL_HW1_HOOK	((WL_MON_CALL_HOOK >> 0) & 0xffffu)
#define WL_MON_CALL_HW2_ORIG	((WL_MON_CALL_ORIG >> 16) & 0xffffu)
#define WL_MON_CALL_HW2_HOOK	((WL_MON_CALL_HOOK >> 16) & 0xffffu)

#define WL_MON_TABLE		0x180bcc	/* RAM fn table: handle_sdio_xmit_request */
#define WL_MON_TABLE_ORIG	0x00183789
#define WL_MON_TABLE_HOOK	0x00180041	/* wl_mon_hook | 1 (thumb) */

static const u32 wl_mon_code[] = {
	0x4604b5f8, 0xf240460f, 0xf2c01560, 0x682d0518, 0xd06a2d00, 0x69ad6be5,
	0x693a68ad, 0xd0642a00, 0x2e0c8abe, 0x8893d361, 0xd15e2b00, 0x2b0888d3,
	0xf5b3d351, 0xd84e7f80, 0x42b33304, 0x461ed84b, 0xf893692b, 0x2b0030a8,
	0x6893d045, 0xf013240c, 0xd0000f01, 0xf0133408, 0xd0000f02, 0x20003401,
	0x0f04f013, 0x5d10d000, 0x0206eb12, 0x8abb613a, 0x0306ebb3, 0x6a2a82bb,
	0x633a6992, 0xb4082300, 0xb401b408, 0xb408b408, 0xb4102401, 0xb408b410,
	0x46394628, 0x167df64c, 0x0608f2c0, 0xb00847b0, 0xf0136a3b, 0xd0160f80,
	0x25e8f8d5, 0x1d112305, 0x463a4628, 0x06edf64c, 0x0608f2c0, 0x280047b0,
	0xf8d5d009, 0x462815e4, 0x264df64c, 0x0608f2c0, 0x200047b0, 0x6868bdf8,
	0x22004639, 0x761df24c, 0x0608f2c0, 0x200047b0, 0x4620bdf8, 0xe8bd4639,
	0xf24340f8, 0xf2c07689, 0x47300618
};

#endif /* _wl_mon_fw_h_ */
