/*
 * RX monitor-mode RSSI hook for BCM4339 firmware 6.37.39.113
 * (r722271 CY).
 *
 * Replaces the call to wl_monitor() inside wlc_monitor() at 0x18ceb4.
 * Receives:
 *   r0 = wl_info
 *   r1 = wl_rxsts
 *   r2 = sk_buff
 *
 * Extracts RSSI and other reception metadata from wl_rxsts, builds
 * a Radiotap header, and delivers a copy of the received 802.11 frame
 * with Radiotap metadata to the monitor interface.
 *
 * The original RX packet is left untouched.
 *
 * RX payload location: 0x180180.
 * Original wl_monitor() entry point: 0x270f0.
 *
 * Uses the common WL_MON_FLAG_ADDR shared with the TX injection hook:
 *   0 = use the original wl_monitor() handler
 *   1 = enable RX Radiotap processing
 *
 * All addresses and structure offsets are specific to this firmware
 * revision and must not be assumed valid for other BCM4339 builds.
 */
#ifndef _wl_mon_rx_h_
#define _wl_mon_rx_h_

#define WL_MON_RX_SITE       0x18ceb4
#define WL_MON_RX_ORIG       0xf91cf69a
#define WL_MON_RX_HOOK       0xf964f7f3

#define WL_MON_RX_CODE_ADDR 0x180180
#define WL_MON_RX_CODE_SIZE 424

static const u32 wl_mon_rx_code[] = {
	0xaf03b5f0, 0x0b00e92d, 0x48624604, 0x460d4616,
	0xb3506800, 0xb32db334, 0x6930b326, 0x8ab0b310,
	0xd31f2806, 0xb1e968a1, 0x8004f8d1, 0x0f00f1b8,
	0xf240d018, 0x428871ce, 0xf100d814, 0x48560122,
	0x0210f1a0, 0x46404681, 0xb1584790, 0x69004684,
	0xf0002800, 0x21008099, 0x2b222300, 0x54c1d00e,
	0xe7fa3301, 0x0b00e8bd, 0x4b4ebdf0, 0x46294620,
	0xe8bd4632, 0xe8bd0b00, 0x471840f0, 0x69aa6829,
	0xf04f07c9, 0xbf080150, 0x74012110, 0x60822100,
	0x494260c1, 0xf44f6041, 0x60011120, 0x7aaa7a29,
	0x7442290e, 0x2180d103, 0x13b4f640, 0x1e4ae028,
	0xd8052a0c, 0x0181eb01, 0x1367f601, 0xe01f2180,
	0x02b6f1a1, 0x03d2b293, 0x0253ea42, 0x2b08b293,
	0xb2d2d208, 0xfa2323ab, 0x07d2f202, 0xf44fd002,
	0xe005637a, 0x0220f1a1, 0xd2072a92, 0x3388f241,
	0x0181eb01, 0xf44f440b, 0xe0017180, 0x21002300,
	0x6aeb8243, 0x2b028281, 0x2b01d003, 0x2220d104,
	0x2240e000, 0x82814311, 0x1208e9d5, 0x75812b03,
	0xd11975c2, 0x7601213f, 0x1e4a7b69, 0xd30e2a02,
	0xd0072940, 0xd0092908, 0xd0052930, 0xd1092904,
	0xe0042103, 0xe0022110, 0xe0002160, 0x7e422104,
	0x76414311, 0x76817b29, 0x61c14911, 0x84012106,
	0x8ab13022, 0xb1296933, 0x2b01f813, 0xf8003901,
	0xe7f82b01, 0xb1386920, 0xb1296a41, 0xb11a690a,
	0xb10b68d3, 0xe7744662, 0x46614640, 0x464b2200,
	0xbf00e76f, 0x00180160, 0x0008c71d, 0x4008006f,
	0x0058454e, 0x000270f1,
};

#endif /* _wl_mon_fw_h_ */
