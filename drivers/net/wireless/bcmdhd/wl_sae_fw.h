/*
 * Dongle patch for SAE frames, only for BCM4339 firmware 6.37.39.113.
 *
 * TX hook: while FLAG is 1, the next action frame leaves with the frame control
 * of an authentication frame, and FLAG becomes 2.
 * RX hook: received authentication frames go to a ring of slots, each with a
 * 16 bit length, the PLCP header, the frame and its FCS. RXCNT counts them.
 *
 * Generated from wl_sae_fw.S. Everything lives in an unused area of the RAM.
 */
#ifndef _wl_sae_fw_h_
#define _wl_sae_fw_h_

#define WL_SAE_CODE_ADDR	0x180040
#define WL_SAE_FLAG_ADDR	0x180140
#define WL_SAE_RXCNT_ADDR	0x180144
#define WL_SAE_RING_ADDR	0x180200
#define WL_SAE_SLOT_SIZE	256
#define WL_SAE_SLOTS		4

#define WL_SAE_TX_SITE		0x1892c0
#define WL_SAE_TX_ORIG		0xb823f02b
#define WL_SAE_TX_HOOK		0xbebef7f6
#define WL_SAE_RX_SITE		0x18cacc
#define WL_SAE_RX_ORIG		0x43f0e92d
#define WL_SAE_RX_HOOK		0xbac5f7f3

#define WL_SAE_AKM_SITE		0x18c948
#define WL_SAE_AKM_ORIG		0x2a01b2d2
#define WL_SAE_AKM_HOOK		0xbbb2f7f3

static const u32 wl_sae_code[] = {
	0x4c17b418, 0x2b016823, 0x29d0d104, 0x21b0d102,
	0x60232302, 0xf034bc18, 0xb5f0b958, 0x8a956914,
	0x4f1079a6, 0xeb070933, 0x683b0783, 0x603b3301,
	0xd1142eb0, 0x68374e0c, 0xd2102f04, 0xeb064e0b,
	0xf8262607, 0x2dfc5b02, 0x25fcbf88, 0x3b01f814,
	0x3b01f806, 0xd1f93d01, 0x4e033701, 0xbdf06037,
	0x00180140, 0x00180150, 0x00180144, 0x00180200,
	0xd0012b08, 0xd1012b12, 0x22012302, 0x2a01b2d2,
	0xbc44f00c,
};

/*
 * Optional second part, for OWE: wait longer for the association response.
 * WL_SAE_WAIT_CNT_ADDR holds how many more times 310 ms to wait. Source: waithook.
 */
#define WL_SAE_WAIT_CODE_ADDR	0x1800c8
#define WL_SAE_WAIT_CNT_ADDR	0x18013c
/* replaced instructions: ldr r5, [r0]; sub sp, #56 */
#define WL_SAE_WAIT_SITE	0x1a97c8
#define WL_SAE_WAIT_ORIG	0xb08e6805
#define WL_SAE_WAIT_HOOK	0xbc7ef7d6

static const u32 wl_sae_wait_code[] = {
	0xb08e6805, 0xf893682b, 0xb1933024, 0x1310f8d0,
	0x2b0a688b, 0x4a08d10d, 0xb1536813, 0x60133b01,
	0x680968a8, 0x729bf44f, 0xf6a62300, 0xf029ff55,
	0xf029bbe8, 0xbf00bb67, 0x0018013c,
};

#endif /* _wl_sae_fw_h_ */
