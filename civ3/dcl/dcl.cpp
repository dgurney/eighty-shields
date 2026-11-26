// PKWARE's DCL work buffers retain their original layout because the game
// frees them after compression or decompression and saves can contain stale
// bytes from those allocations (civ3/game/save.cpp, docs/re/heap.md).

#include "civ3/dcl/dcl.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

namespace {

using namespace civ3;

CIV3_GLOBAL(crc_table, dcl_crc_table, uint32_t[256]);

CIV3_LITERAL(implode_dist_bits, uint8_t[0x40], {
	0x02, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x06, 0x06,
	0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x07, 0x07,
	0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
	0x08, 0x08, 0x08, 0x08,
});
CIV3_LITERAL(implode_dist_codes, uint8_t[0x40], {
	0x03, 0x0d, 0x05, 0x19, 0x09, 0x11, 0x01, 0x3e, 0x1e, 0x2e, 0x0e, 0x36,
	0x16, 0x26, 0x06, 0x3a, 0x1a, 0x2a, 0x0a, 0x32, 0x12, 0x22, 0x42, 0x02,
	0x7c, 0x3c, 0x5c, 0x1c, 0x6c, 0x2c, 0x4c, 0x0c, 0x74, 0x34, 0x54, 0x14,
	0x64, 0x24, 0x44, 0x04, 0x78, 0x38, 0x58, 0x18, 0x68, 0x28, 0x48, 0x08,
	0xf0, 0x70, 0xb0, 0x30, 0xd0, 0x50, 0x90, 0x10, 0xe0, 0x60, 0xa0, 0x20,
	0xc0, 0x40, 0x80, 0x00,
});
CIV3_LITERAL(implode_ex_len_bits, uint8_t[0x10], {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04,
	0x05, 0x06, 0x07, 0x08,
});
CIV3_LITERAL(implode_len_bits, uint8_t[0x10], {
	0x03, 0x02, 0x03, 0x03, 0x04, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06,
	0x06, 0x06, 0x07, 0x07,
});
CIV3_LITERAL(implode_len_codes, uint8_t[0x10], {
	0x05, 0x03, 0x01, 0x06, 0x0a, 0x02, 0x0c, 0x14, 0x04, 0x18, 0x08, 0x30,
	0x10, 0x20, 0x40, 0x00,
});
CIV3_LITERAL(implode_ascii_bits, uint8_t[0x100], {
	0x0b, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x08, 0x07, 0x0c,
	0x0c, 0x07, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0d, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x04, 0x0a, 0x08, 0x0c,
	0x0a, 0x0c, 0x0a, 0x08, 0x07, 0x07, 0x08, 0x09, 0x07, 0x06, 0x07, 0x08,
	0x07, 0x06, 0x07, 0x07, 0x07, 0x07, 0x08, 0x07, 0x07, 0x08, 0x08, 0x0c,
	0x0b, 0x07, 0x09, 0x0b, 0x0c, 0x06, 0x07, 0x06, 0x06, 0x05, 0x07, 0x08,
	0x08, 0x06, 0x0b, 0x09, 0x06, 0x07, 0x06, 0x06, 0x07, 0x0b, 0x06, 0x06,
	0x06, 0x07, 0x09, 0x08, 0x09, 0x09, 0x0b, 0x08, 0x0b, 0x09, 0x0c, 0x08,
	0x0c, 0x05, 0x06, 0x06, 0x06, 0x05, 0x06, 0x06, 0x06, 0x05, 0x0b, 0x07,
	0x05, 0x06, 0x05, 0x05, 0x06, 0x0a, 0x05, 0x05, 0x05, 0x05, 0x08, 0x07,
	0x08, 0x08, 0x0a, 0x0b, 0x0b, 0x0c, 0x0c, 0x0c, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0d, 0x0c, 0x0d, 0x0d,
	0x0d, 0x0c, 0x0d, 0x0d, 0x0d, 0x0c, 0x0d, 0x0d, 0x0d, 0x0d, 0x0c, 0x0d,
	0x0d, 0x0d, 0x0c, 0x0c, 0x0c, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d,
});
CIV3_LITERAL(implode_ascii_codes, uint16_t[0x100], {
	0x0490, 0x0fe0, 0x07e0, 0x0be0, 0x03e0, 0x0de0, 0x05e0, 0x09e0, 0x01e0, 0x00b8, 0x0062, 0x0ee0,
	0x06e0, 0x0022, 0x0ae0, 0x02e0, 0x0ce0, 0x04e0, 0x08e0, 0x00e0, 0x0f60, 0x0760, 0x0b60, 0x0360,
	0x0d60, 0x0560, 0x1240, 0x0960, 0x0160, 0x0e60, 0x0660, 0x0a60, 0x000f, 0x0250, 0x0038, 0x0260,
	0x0050, 0x0c60, 0x0390, 0x00d8, 0x0042, 0x0002, 0x0058, 0x01b0, 0x007c, 0x0029, 0x003c, 0x0098,
	0x005c, 0x0009, 0x001c, 0x006c, 0x002c, 0x004c, 0x0018, 0x000c, 0x0074, 0x00e8, 0x0068, 0x0460,
	0x0090, 0x0034, 0x00b0, 0x0710, 0x0860, 0x0031, 0x0054, 0x0011, 0x0021, 0x0017, 0x0014, 0x00a8,
	0x0028, 0x0001, 0x0310, 0x0130, 0x003e, 0x0064, 0x001e, 0x002e, 0x0024, 0x0510, 0x000e, 0x0036,
	0x0016, 0x0044, 0x0030, 0x00c8, 0x01d0, 0x00d0, 0x0110, 0x0048, 0x0610, 0x0150, 0x0060, 0x0088,
	0x0fa0, 0x0007, 0x0026, 0x0006, 0x003a, 0x001b, 0x001a, 0x002a, 0x000a, 0x000b, 0x0210, 0x0004,
	0x0013, 0x0032, 0x0003, 0x001d, 0x0012, 0x0190, 0x000d, 0x0015, 0x0005, 0x0019, 0x0008, 0x0078,
	0x00f0, 0x0070, 0x0290, 0x0410, 0x0010, 0x07a0, 0x0ba0, 0x03a0, 0x0240, 0x1c40, 0x0c40, 0x1440,
	0x0440, 0x1840, 0x0840, 0x1040, 0x0040, 0x1f80, 0x0f80, 0x1780, 0x0780, 0x1b80, 0x0b80, 0x1380,
	0x0380, 0x1d80, 0x0d80, 0x1580, 0x0580, 0x1980, 0x0980, 0x1180, 0x0180, 0x1e80, 0x0e80, 0x1680,
	0x0680, 0x1a80, 0x0a80, 0x1280, 0x0280, 0x1c80, 0x0c80, 0x1480, 0x0480, 0x1880, 0x0880, 0x1080,
	0x0080, 0x1f00, 0x0f00, 0x1700, 0x0700, 0x1b00, 0x0b00, 0x1300, 0x0da0, 0x05a0, 0x09a0, 0x01a0,
	0x0ea0, 0x06a0, 0x0aa0, 0x02a0, 0x0ca0, 0x04a0, 0x08a0, 0x00a0, 0x0f20, 0x0720, 0x0b20, 0x0320,
	0x0d20, 0x0520, 0x0920, 0x0120, 0x0e20, 0x0620, 0x0a20, 0x0220, 0x0c20, 0x0420, 0x0820, 0x0020,
	0x0fc0, 0x07c0, 0x0bc0, 0x03c0, 0x0dc0, 0x05c0, 0x09c0, 0x01c0, 0x0ec0, 0x06c0, 0x0ac0, 0x02c0,
	0x0cc0, 0x04c0, 0x08c0, 0x00c0, 0x0f40, 0x0740, 0x0b40, 0x0340, 0x0300, 0x0d40, 0x1d00, 0x0d00,
	0x1500, 0x0540, 0x0500, 0x1900, 0x0900, 0x0940, 0x1100, 0x0100, 0x1e00, 0x0e00, 0x0140, 0x1600,
	0x0600, 0x1a00, 0x0e40, 0x0640, 0x0a40, 0x0a00, 0x1200, 0x0200, 0x1c00, 0x0c00, 0x1400, 0x0400,
	0x1800, 0x0800, 0x1000, 0x0000,
});
CIV3_LITERAL(explode_dist_bits, uint8_t[0x40], {
	0x02, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x06, 0x06,
	0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x07, 0x07,
	0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
	0x08, 0x08, 0x08, 0x08,
});
CIV3_LITERAL(explode_dist_codes, uint8_t[0x40], {
	0x03, 0x0d, 0x05, 0x19, 0x09, 0x11, 0x01, 0x3e, 0x1e, 0x2e, 0x0e, 0x36,
	0x16, 0x26, 0x06, 0x3a, 0x1a, 0x2a, 0x0a, 0x32, 0x12, 0x22, 0x42, 0x02,
	0x7c, 0x3c, 0x5c, 0x1c, 0x6c, 0x2c, 0x4c, 0x0c, 0x74, 0x34, 0x54, 0x14,
	0x64, 0x24, 0x44, 0x04, 0x78, 0x38, 0x58, 0x18, 0x68, 0x28, 0x48, 0x08,
	0xf0, 0x70, 0xb0, 0x30, 0xd0, 0x50, 0x90, 0x10, 0xe0, 0x60, 0xa0, 0x20,
	0xc0, 0x40, 0x80, 0x00,
});
CIV3_LITERAL(explode_ex_len_bits, uint8_t[0x10], {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04,
	0x05, 0x06, 0x07, 0x08,
});
CIV3_LITERAL(explode_len_base, uint16_t[0x10], {
	0x0000, 0x0001, 0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0007, 0x0008, 0x000a, 0x000e, 0x0016,
	0x0026, 0x0046, 0x0086, 0x0106,
});
CIV3_LITERAL(explode_len_bits, uint8_t[0x10], {
	0x03, 0x02, 0x03, 0x03, 0x04, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06,
	0x06, 0x06, 0x07, 0x07,
});
CIV3_LITERAL(explode_len_codes, uint8_t[0x10], {
	0x05, 0x03, 0x01, 0x06, 0x0a, 0x02, 0x0c, 0x14, 0x04, 0x18, 0x08, 0x30,
	0x10, 0x20, 0x40, 0x00,
});
CIV3_LITERAL(explode_ascii_bits, uint8_t[0x100], {
	0x0b, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x08, 0x07, 0x0c,
	0x0c, 0x07, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0d, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x04, 0x0a, 0x08, 0x0c,
	0x0a, 0x0c, 0x0a, 0x08, 0x07, 0x07, 0x08, 0x09, 0x07, 0x06, 0x07, 0x08,
	0x07, 0x06, 0x07, 0x07, 0x07, 0x07, 0x08, 0x07, 0x07, 0x08, 0x08, 0x0c,
	0x0b, 0x07, 0x09, 0x0b, 0x0c, 0x06, 0x07, 0x06, 0x06, 0x05, 0x07, 0x08,
	0x08, 0x06, 0x0b, 0x09, 0x06, 0x07, 0x06, 0x06, 0x07, 0x0b, 0x06, 0x06,
	0x06, 0x07, 0x09, 0x08, 0x09, 0x09, 0x0b, 0x08, 0x0b, 0x09, 0x0c, 0x08,
	0x0c, 0x05, 0x06, 0x06, 0x06, 0x05, 0x06, 0x06, 0x06, 0x05, 0x0b, 0x07,
	0x05, 0x06, 0x05, 0x05, 0x06, 0x0a, 0x05, 0x05, 0x05, 0x05, 0x08, 0x07,
	0x08, 0x08, 0x0a, 0x0b, 0x0b, 0x0c, 0x0c, 0x0c, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0d, 0x0c, 0x0d, 0x0d,
	0x0d, 0x0c, 0x0d, 0x0d, 0x0d, 0x0c, 0x0d, 0x0d, 0x0d, 0x0d, 0x0c, 0x0d,
	0x0d, 0x0d, 0x0c, 0x0c, 0x0c, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d,
});
CIV3_LITERAL(explode_ascii_codes, uint16_t[0x100], {
	0x0490, 0x0fe0, 0x07e0, 0x0be0, 0x03e0, 0x0de0, 0x05e0, 0x09e0, 0x01e0, 0x00b8, 0x0062, 0x0ee0,
	0x06e0, 0x0022, 0x0ae0, 0x02e0, 0x0ce0, 0x04e0, 0x08e0, 0x00e0, 0x0f60, 0x0760, 0x0b60, 0x0360,
	0x0d60, 0x0560, 0x1240, 0x0960, 0x0160, 0x0e60, 0x0660, 0x0a60, 0x000f, 0x0250, 0x0038, 0x0260,
	0x0050, 0x0c60, 0x0390, 0x00d8, 0x0042, 0x0002, 0x0058, 0x01b0, 0x007c, 0x0029, 0x003c, 0x0098,
	0x005c, 0x0009, 0x001c, 0x006c, 0x002c, 0x004c, 0x0018, 0x000c, 0x0074, 0x00e8, 0x0068, 0x0460,
	0x0090, 0x0034, 0x00b0, 0x0710, 0x0860, 0x0031, 0x0054, 0x0011, 0x0021, 0x0017, 0x0014, 0x00a8,
	0x0028, 0x0001, 0x0310, 0x0130, 0x003e, 0x0064, 0x001e, 0x002e, 0x0024, 0x0510, 0x000e, 0x0036,
	0x0016, 0x0044, 0x0030, 0x00c8, 0x01d0, 0x00d0, 0x0110, 0x0048, 0x0610, 0x0150, 0x0060, 0x0088,
	0x0fa0, 0x0007, 0x0026, 0x0006, 0x003a, 0x001b, 0x001a, 0x002a, 0x000a, 0x000b, 0x0210, 0x0004,
	0x0013, 0x0032, 0x0003, 0x001d, 0x0012, 0x0190, 0x000d, 0x0015, 0x0005, 0x0019, 0x0008, 0x0078,
	0x00f0, 0x0070, 0x0290, 0x0410, 0x0010, 0x07a0, 0x0ba0, 0x03a0, 0x0240, 0x1c40, 0x0c40, 0x1440,
	0x0440, 0x1840, 0x0840, 0x1040, 0x0040, 0x1f80, 0x0f80, 0x1780, 0x0780, 0x1b80, 0x0b80, 0x1380,
	0x0380, 0x1d80, 0x0d80, 0x1580, 0x0580, 0x1980, 0x0980, 0x1180, 0x0180, 0x1e80, 0x0e80, 0x1680,
	0x0680, 0x1a80, 0x0a80, 0x1280, 0x0280, 0x1c80, 0x0c80, 0x1480, 0x0480, 0x1880, 0x0880, 0x1080,
	0x0080, 0x1f00, 0x0f00, 0x1700, 0x0700, 0x1b00, 0x0b00, 0x1300, 0x0da0, 0x05a0, 0x09a0, 0x01a0,
	0x0ea0, 0x06a0, 0x0aa0, 0x02a0, 0x0ca0, 0x04a0, 0x08a0, 0x00a0, 0x0f20, 0x0720, 0x0b20, 0x0320,
	0x0d20, 0x0520, 0x0920, 0x0120, 0x0e20, 0x0620, 0x0a20, 0x0220, 0x0c20, 0x0420, 0x0820, 0x0020,
	0x0fc0, 0x07c0, 0x0bc0, 0x03c0, 0x0dc0, 0x05c0, 0x09c0, 0x01c0, 0x0ec0, 0x06c0, 0x0ac0, 0x02c0,
	0x0cc0, 0x04c0, 0x08c0, 0x00c0, 0x0f40, 0x0740, 0x0b40, 0x0340, 0x0300, 0x0d40, 0x1d00, 0x0d00,
	0x1500, 0x0540, 0x0500, 0x1900, 0x0900, 0x0940, 0x1100, 0x0100, 0x1e00, 0x0e00, 0x0140, 0x1600,
	0x0600, 0x1a00, 0x0e40, 0x0640, 0x0a40, 0x0a00, 0x1200, 0x0200, 0x1c00, 0x0c00, 0x1400, 0x0400,
	0x1800, 0x0800, 0x1000, 0x0000,
});

constexpr uint32_t length_code_base = 0xfe;
constexpr uint32_t max_rep = 0x204;

// x86 masks variable shift counts. Decoding can read stale table entries.
uint32_t shl(uint32_t value, uint32_t bits) { return value << (bits & 31); }
uint32_t shr(uint32_t value, uint32_t bits) { return value >> (bits & 31); }

// Original call depths from 0x648920 and 0x649400, including the helper's
// argument slots and return address where it passes on frame locals.
constexpr uint32_t compress_entry = 16 + 8;
constexpr uint32_t compress_calls = compress_entry + 0x14 + 16;
constexpr uint32_t expand_entry = 12 + 8;
constexpr uint32_t expand_calls = expand_entry + 8 + 16;

// Each pair is indexed by its hash. The counting sort leaves each bucket's
// offsets in ascending order so find_rep can advance past older candidates.
uint32_t hash_pair(const ImplodeWork& w, uint32_t pos) {
	return w.window()[pos] * 4 + w.window()[pos + 1] * 5;
}

void sort_buffer(rc::Cpu&, const ImplodeWork& w, uint32_t begin, uint32_t end) {
	const Array<Field<uint16_t>, 0x900> buckets = w.pair_index();
	civ3::bytes_of(buckets).fill(0, 0x900 * sizeof(uint16_t));
	uint32_t pos = begin;
	do {
		++buckets[hash_pair(w, pos++)];
	} while (pos < end);
	uint16_t sum = 0;
	for (uint32_t k = 0; k < buckets.count; ++k) {
		sum += buckets[k];
		buckets[k] = sum;
	}
	pos = end - 1;
	do {
		const uint32_t hash = hash_pair(w, pos);
		const uint16_t slot = buckets[hash] - 1;
		buckets[hash] = slot;
		w.pair_offsets()[slot] = pos;
	} while (pos-- > begin);
}

// find_rep(work, input): the length of the longest earlier repetition of the
// bytes at `input`, at least 2 (0 if there is none) and at most max_rep,
// and its distance less one in work->distance. The candidates are the
// earlier pairs of the same hash in the dictionary, nearest last; a
// repetition longer than 10 is extended with a search like Knuth, Morris
// and Pratt's through the later candidates, whose failure function is
// work->next.
uint32_t find_rep(const ImplodeWork& w, uint32_t input) {
	const Array<Field<uint8_t>, 0x2204> window = w.window();
	const Array<Field<uint16_t>, 0x2204> offsets = w.pair_offsets();
	const Array<Field<int16_t>, max_rep> next = w.next();
	const uint32_t before = input - 1;
	uint32_t best = 1;
	const Field<uint16_t> hash_slot = w.pair_index()[hash_pair(w, input)];
	// Candidates older than the dictionary are skipped for good.
	const uint32_t oldest = input + 1 - w.dict_size();
	uint32_t index = hash_slot;
	if (offsets[index] < oldest) {
		do ++index;
		while (offsets[index] < oldest);
		hash_slot.set(index);
	}

	uint32_t cand = offsets[index];
	if (before <= cand) return 0;
	for (;;) {
		if (window[cand + best - 1] == window[input + best - 1] && window[cand] == window[input]) {
			// The second byte is taken as equal: the pair's hash is.
			int32_t len = 2;
			while (window[cand + len] == window[input + len] && ++len < static_cast<int32_t>(max_rep)) {}
			if (len >= static_cast<int32_t>(best)) {
				w.distance() = input - cand - 1;
				best = static_cast<uint32_t>(len);
				if (len > 10) break;
			}
		}
		++index;
		cand = offsets[index];
		if (before <= cand) return static_cast<int32_t>(best) < 2 ? 0 : best;
	}
	// (The original stores one more for the longest and takes it off here.)
	if (best == max_rep) return best;
	if (offsets[index + 1] >= before) return best;

	// The failure function of the repetition's bytes, as far as it goes.
	int16_t prefix = 0;
	int16_t next_fill = 1;
	next[0] = -1;
	next[1] = 0;
	auto extend = [&](uint32_t len) {
		do {
			if (window[input + next_fill] == window[input + prefix] ||
			    (prefix = next[prefix]) == -1) {
				++next_fill;
				next[next_fill] = ++prefix;
			}
		} while (next_fill < static_cast<int32_t>(len));
	};
	extend(best);

	// How far the bytes of the current candidate are known to match.
	int32_t matched = static_cast<int32_t>(best);
	uint32_t cand_end = offsets[index] + best;
	uint32_t at = 0;
	for (;;) {
		matched = next[matched];
		if (matched == -1) matched = 0;
		// The next candidate that reaches past what is known to match.
		do {
			++index;
			at = offsets[index];
			if (at >= before) return best;
		} while (static_cast<uint32_t>(matched) + at < cand_end);
		const uint8_t last_byte = window[input + best - 2];
		if (window[best + at - 2] == last_byte) {
			if (static_cast<uint32_t>(matched) + at != cand_end) {
				matched = 0;
				cand_end = at;
			}
		} else {
			// One whose bytes match at the start and before the end.
			do {
				++index;
				at = offsets[index];
				if (at >= before) return best;
			} while (window[best + at - 2] != last_byte || window[input] != window[at]);
			matched = 2;
			cand_end = at + 2;
		}
		while (window[input + matched] == window[cand_end] && ++matched < static_cast<int32_t>(max_rep))
			++cand_end;
		if (matched < static_cast<int32_t>(best)) continue;
		w.distance() = input - at - 1;
		if (matched <= static_cast<int32_t>(best)) continue;
		best = static_cast<uint32_t>(matched);
		if (best == max_rep) return best;
		extend(best);
	}
}

void flush_buf(rc::Cpu& c, const ImplodeWork& w, uint32_t entry) {
	const Local<uint32_t> count = Frame(c).local<uint32_t>(entry + 4);
	count.set(0x800);
	w.write_buf().at(c, entry + 8 + 12, w.out_buf().ptr().as<const uint8_t>(), count.ptr().as<const uint32_t>(),
	                 w.param().get());
	const uint32_t bytes = w.out_bytes() - 0x800;
	const uint8_t first = w.out_buf()[0x800];
	const uint8_t partial = w.out_buf()[0x800 + bytes];
	w.out_bytes() = bytes;
	civ3::bytes_of(w.out_buf()).fill(0, 0x802);
	if (w.out_bytes()) w.out_buf()[0] = first;
	if (w.out_bits()) w.out_buf()[w.out_bytes()] = partial;
}

void output_bits(rc::Cpu& c, const ImplodeWork& w, uint32_t nbits, uint32_t code, uint32_t entry) {
	const uint32_t calls = entry + 16;
	if (nbits > 8) {
		output_bits(c, w, 8, code, calls + 16);
		nbits -= 8;
		code >>= 8;
	}
	const uint32_t old_bits = w.out_bits();
	const uint32_t pos = w.out_bytes();
	w.out_buf()[pos] |= shl(code & 0xff, old_bits);
	const uint32_t total = old_bits + nbits;
	w.out_bits() = total;
	if (total > 8) {
		const uint32_t next = w.out_bytes() + 1;
		w.out_bytes() = next;
		w.out_buf()[next] = shr(code, 8 - (old_bits & 0xff));
		w.out_bits() &= 7;
	} else {
		w.out_bits() = total & 7;
		if (!(total & 7)) ++w.out_bytes();
	}
	if (w.out_bytes() >= 0x800) flush_buf(c, w, calls + 8);
}

void output_code(rc::Cpu& c, const ImplodeWork& w, uint32_t code) {
	output_bits(c, w, w.code_bits()[code], w.codes()[code], compress_calls + 16);
}

void output_end(rc::Cpu& c, const ImplodeWork& w) {
	output_code(c, w, dcl::end_of_data);
	if (w.out_bits()) ++w.out_bytes();
	w.write_buf().at(c, compress_calls, w.out_buf().ptr().as<const uint8_t>(),
	                 w.out_bytes().ptr().as<const uint32_t>(), w.param().get());
}

void write_cmp_data(rc::Cpu& c, const ImplodeWork& w) {
	const Local<uint32_t> to_read = Frame(c).local<uint32_t>(compress_entry + 8);
	uint32_t phase = 0;
	bool ended = false;
	w.out_buf()[0] = w.mode();
	uint32_t pos = w.dict_size() + max_rep;
	w.out_buf()[1] = w.dict_bits();
	w.out_bytes() = 2;
	(civ3::bytes_of(w.out_buf()) + 2).fill(0, 0x800);
	w.out_bits() = 0;
	const Bytes window = civ3::bytes_of(w.window());
	for (;;) {
		uint32_t remaining = 0x1000;
		uint32_t read = 0;
		do {
			to_read.set(remaining);
			const uint32_t got = w.read_buf().at(c, compress_calls,
				(window + (w.dict_size() + read + max_rep)).ptr<uint8_t>(),
				to_read.ptr().as<const uint32_t>(), w.param().get());
			if (!got) {
				if (!read && !phase) return output_end(c, w);
				ended = true;
				break;
			}
			read += got;
			remaining -= got;
		} while (remaining);
		const uint32_t dict = w.dict_size();
		const uint32_t end = read + dict + (ended ? max_rep : 0);
		if (phase == 0) {
			sort_buffer(c, w, pos, end + 1);
			phase = w.dict_size() == 0x1000 ? 1 : 2;
		} else if (phase == 1) {
			sort_buffer(c, w, pos - dict + max_rep, end + 1);
			++phase;
		} else {
			sort_buffer(c, w, pos - dict, end + 1);
		}
		while (end > pos) {
			uint32_t len = find_rep(w, pos);
			bool literal = !len;
			while (!literal) {
				// At this distance two literals use fewer bits.
				if (len == 2 && w.distance() >= 0x100) {
					literal = true;
					break;
				}
				if (ended && pos + len > end) {
					len = end - pos;
					literal = len < 2 || (len == 2 && w.distance() >= 0x100);
					break;
				}
				if (len >= 8 || pos + 1 >= end) break;
				const uint32_t distance = w.distance();
				const uint32_t saved_len = len;
				len = find_rep(w, pos + 1);
				if (saved_len >= len || (saved_len + 1 >= len && distance <= 0x80)) {
					len = saved_len;
					w.distance() = distance;
					break;
				}
				output_code(c, w, w.window()[pos++]);
				literal = !len;
			}
			if (literal) {
				output_code(c, w, w.window()[pos++]);
				continue;
			}
			output_code(c, w, len + length_code_base);
			const uint32_t bits = len == 2 ? 2u : w.dict_bits();
			const uint32_t high = shr(w.distance(), bits);
			output_bits(c, w, w.dist_bits()[high], w.dist_codes()[high], compress_calls + 16);
			const uint32_t mask = len == 2 ? 3u : w.dict_mask();
			const uint32_t low_bits = len == 2 ? 2u : w.dict_bits();
			pos += len;
			output_bits(c, w, low_bits, mask & w.distance(), compress_calls + 16);
		}
		if (ended) break;
		pos -= 0x1000;
		window.copy(window + 0x1000, w.dict_size() + max_rep);
	}
	output_end(c, w);
}

bool waste_bits(rc::Cpu& c, const ExplodeWork& w, uint32_t nbits, uint32_t depth) {
	const uint32_t extra = w.extra_bits();
	if (extra >= nbits) {
		w.extra_bits() = extra - nbits;
		w.bit_buf() = shr(w.bit_buf(), nbits);
		return false;
	}
	w.bit_buf() = shr(w.bit_buf(), extra);
	if (w.in_pos() == w.in_bytes()) {
		w.in_pos() = 0x800;
		const uint32_t got = w.read_buf().at(c, depth + 12 + 12, w.in_buf().ptr().as<uint8_t>(),
		                                    w.in_pos().ptr().as<const uint32_t>(), w.param().get());
		w.in_bytes() = got;
		if (!got) return true;
		w.in_pos() = 0;
	}
	const uint32_t pos = w.in_pos();
	uint32_t bits = w.in_buf()[pos] << 8;
	w.in_pos() = pos + 1;
	bits |= w.bit_buf();
	const uint32_t now = w.extra_bits();
	w.bit_buf() = bits;
	w.bit_buf() = shr(bits, nbits - now);
	w.extra_bits() = now - nbits + 8;
	return false;
}

uint32_t decode_lit(rc::Cpu& c, const ExplodeWork& w) {
	constexpr uint32_t depth = expand_calls + 8 + 12;
	if (w.bit_buf() & 1) {
		if (waste_bits(c, w, 1, depth)) return dcl::decode_error;
		const uint32_t group = w.length_codes()[w.bit_buf() & 0xff];
		if (waste_bits(c, w, w.len_bits()[group], depth)) return dcl::decode_error;
		const uint32_t extra = w.ex_len_bits()[group];
		if (!extra) return group + 0x100;
		const uint32_t offset = (shl(1, extra) - 1) & w.bit_buf();
		// The input may end right after the end code's extra bits.
		if (waste_bits(c, w, extra, depth) && group + offset != 0x10e) return dcl::decode_error;
		return w.len_base()[group] + offset + 0x100;
	}
	if (waste_bits(c, w, 1, depth)) return dcl::decode_error;
	const uint32_t low = w.bit_buf() & 0xff;
	if (w.mode() == dcl::binary) return waste_bits(c, w, 8, depth) ? dcl::decode_error : low;
	uint32_t literal;
	if (!low) {
		if (waste_bits(c, w, 8, depth)) return dcl::decode_error;
		literal = w.ascii_codes_8()[w.bit_buf() & 0xff];
	} else {
		literal = w.ascii_codes()[low];
		if (literal == 0xff) {
			if (low & 0x3f) {
				if (waste_bits(c, w, 4, depth)) return dcl::decode_error;
				literal = w.ascii_codes_4()[w.bit_buf() & 0xff];
			} else {
				if (waste_bits(c, w, 6, depth)) return dcl::decode_error;
				literal = w.ascii_codes_6()[w.bit_buf() & 0x7f];
			}
		}
	}
	return waste_bits(c, w, w.ascii_bits()[literal], depth) ? dcl::decode_error : literal;
}

uint32_t decode_dist(rc::Cpu& c, const ExplodeWork& w, uint32_t length) {
	constexpr uint32_t depth = expand_calls + 12 + 8;
	const uint32_t high = w.dist_pos_codes()[w.bit_buf() & 0xff];
	if (waste_bits(c, w, w.dist_bits()[high], depth)) return 0;
	const uint32_t low_bits = length == 2 ? 2u : w.dict_bits();
	const uint32_t mask = length == 2 ? 3u : w.dict_mask();
	const uint32_t distance = shl(high, low_bits) | (w.bit_buf() & mask);
	return waste_bits(c, w, low_bits, depth) ? 0 : distance + 1;
}

uint32_t expand(rc::Cpu& c, const ExplodeWork& w) {
	const Frame frame(c);
	const Local<uint32_t> count = frame.local<uint32_t>(expand_entry + 8);
	const Local<uint32_t> last = frame.local<uint32_t>(expand_entry + 4);
	const Bytes output = civ3::bytes_of(w.out_buf());
	const Bytes block = output + 0x1000;
	w.out_pos() = 0x1000;
	uint32_t literal;
	for (;;) {
		literal = decode_lit(c, w);
		if (literal >= dcl::end_of_data) break;
		if (literal < 0x100) {
			w.out_buf()[w.out_pos()] = literal;
			++w.out_pos();
		} else {
			const uint32_t length = literal - length_code_base;
			const uint32_t distance = decode_dist(c, w, length);
			if (!distance) {
				literal = dcl::decode_error;
				break;
			}
			const uint32_t pos = w.out_pos();
			w.out_pos() = pos + length;
			// A repetition can be longer than its distance.
			for (uint32_t i = 0; i < length; ++i)
				w.out_buf()[pos + i] = w.out_buf()[pos + i - distance];
		}
		if (w.out_pos() >= 0x2000) {
			count.set(0x1000);
			w.write_buf().at(c, expand_calls, block.ptr<const uint8_t>(), count.ptr().as<const uint32_t>(),
			                 w.param().get());
			output.copy(block, w.out_pos() - 0x1000);
			w.out_pos() -= 0x1000;
		}
	}
	last.set(w.out_pos() - 0x1000);
	w.write_buf().at(c, expand_calls, block.ptr<const uint8_t>(), last.ptr().as<const uint32_t>(), w.param().get());
	return literal;
}

void fill_decode_table(const Bytes& table, uint32_t index, uint32_t end, uint32_t bits, uint8_t value) {
	const uint32_t step = shl(1, bits);
	do {
		table.at<uint8_t>(index) = value;
		index += step;
	} while (index < end);
}

template <size_t N>
void gen_decode_tabs(const Bytes& table, const uint8_t (&bits)[N], const uint8_t (&codes)[N]) {
	for (uint32_t i = N; i-- > 0;)
		fill_decode_table(table, codes[i], 0x100, bits[i], i);
}

void gen_asc_tabs(rc::Cpu&, const ExplodeWork& w) {
	for (uint32_t ch = 0x100; ch-- > 0;) {
		uint32_t bits = w.ascii_bits()[ch];
		const uint32_t code = explode_ascii_codes.get()[ch];
		if (bits <= 8) {
			fill_decode_table(civ3::bytes_of(w.ascii_codes()), code, 0x100, bits, ch);
		} else if (!(code & 0xff)) {
			bits -= 8;
			w.ascii_bits()[ch] = bits;
			fill_decode_table(civ3::bytes_of(w.ascii_codes_8()), code >> 8, 0x100, bits & 0xff, ch);
		} else {
			w.ascii_codes()[code & 0xff] = 0xff;
			if (code & 0x3f) {
				bits -= 4;
				w.ascii_bits()[ch] = bits;
				fill_decode_table(civ3::bytes_of(w.ascii_codes_4()), code >> 4, 0x100, bits & 0xff, ch);
			} else {
				bits -= 6;
				w.ascii_bits()[ch] = bits;
				fill_decode_table(civ3::bytes_of(w.ascii_codes_6()), code >> 6, 0x80, bits & 0xff, ch);
			}
		}
	}
}



} // namespace

// crc32(buffer, &size, &crc): the CRC-32 of the buffer's bytes, continued
// from *crc, by the reflected polynomial's table but without the usual
// inversions before and after. *crc is left alone: the result is returned.
uint32_t civ3::dcl::crc32(rc::Cpu& c, gaddr<const uint8_t> buffer, gaddr<const uint32_t> size, gaddr<const uint32_t> prior) {
	const uint32_t length = deref(c, size);
	uint32_t crc = deref(c, prior);
	const Bytes bytes(c, buffer);
	const auto table = crc_table(c);
	for (uint32_t k = 0; k < length; ++k)
		crc = table[(static_cast<uint8_t>(bytes.at<uint8_t>(k)) ^ crc) & 0xFF] ^ crc >> 8;
	return crc;
}

CIV3_ADAPTER(crc32, civ3::dcl::crc32);

uint32_t civ3::dcl::implode(rc::Cpu& c, Read read, Write write, ImplodeWork w, gaddr<Param> param,
                            gaddr<const uint32_t> mode, gaddr<const uint32_t> dict_size) {
	w.read_buf() = read;
	w.write_buf() = write;
	w.dict_size() = deref(c, dict_size);
	w.mode() = deref(c, mode);
	w.param().set(param);
	// The callback context can be a frame local. The next user of the freed
	// work buffer writes this slot before reading it (docs/re/heap.md).
	frame_pointer_left(c, w.param().ptr());
	w.dict_bits() = 4;
	w.dict_mask() = 0xf;
	switch (deref(c, dict_size)) {
	case 0x1000:
		++w.dict_bits();
		w.dict_mask() |= 0x20;
		[[fallthrough]];
	case 0x800:
		++w.dict_bits();
		w.dict_mask() |= 0x10;
		[[fallthrough]];
	case 0x400:
		break;
	default:
		return invalid_dictsize;
	}
	uint32_t i = 0;
	switch (deref(c, mode)) {
	case binary:
		for (; i < 0x100; ++i) {
			w.code_bits()[i] = 9;
			w.codes()[i] = 2 * i;
		}
		break;
	case ascii:
		for (; i < 0x100; ++i) {
			w.code_bits()[i] = implode_ascii_bits.get()[i] + 1;
			w.codes()[i] = 2 * implode_ascii_codes.get()[i];
		}
		break;
	default:
		return invalid_mode;
	}
	// A 1 bit introduces the group's length code and then the offset.
	for (uint32_t k = 0; k < 16; ++k) {
		const uint32_t extra = implode_ex_len_bits.get()[k];
		const uint32_t bits = implode_len_bits.get()[k] + 1;
		const uint32_t code = implode_len_codes.get()[k];
		const uint32_t group = shl(1, extra);
		for (uint32_t offset = 0; offset < group; ++offset, ++i) {
			w.code_bits()[i] = extra + bits;
			w.codes()[i] = shl(offset, bits & 0xff) | code << 1 | 1;
		}
	}
	civ3::bytes_of(w.dist_codes()).copy(implode_dist_codes.get(), sizeof(implode_dist_codes.get()));
	civ3::bytes_of(w.dist_bits()).copy(implode_dist_bits.get(), sizeof(implode_dist_bits.get()));
	write_cmp_data(c, w);
	return ok;
}

uint32_t civ3::dcl::explode(rc::Cpu& c, Read read, Write write, ExplodeWork w, gaddr<Param> param) {
	w.read_buf() = read;
	w.write_buf() = write;
	w.param().set(param);
	frame_pointer_left(c, w.param().ptr());
	w.in_pos() = 0x800;
	const uint32_t got = w.read_buf().at(c, 12, w.in_buf().ptr().as<uint8_t>(),
	                                    w.in_pos().ptr().as<const uint32_t>(), w.param().get());
	w.in_bytes() = got;
	if (got <= 4) return bad_data;
	w.mode() = w.in_buf()[0];
	w.dict_bits() = w.in_buf()[1];
	w.bit_buf() = w.in_buf()[2];
	w.extra_bits() = 0;
	w.in_pos() = 3;
	const uint32_t dict_bits = w.dict_bits();
	if (dict_bits < 4 || dict_bits > 6) return invalid_dictsize;
	w.dict_mask() = 0xffffu >> (16 - dict_bits);
	switch (w.mode()) {
	case binary:
		break;
	case ascii:
		civ3::bytes_of(w.ascii_bits()).copy(explode_ascii_bits.get(), sizeof(explode_ascii_bits.get()));
		gen_asc_tabs(c, w);
		break;
	default:
		return invalid_mode;
	}
	civ3::bytes_of(w.len_bits()).copy(explode_len_bits.get(), sizeof(explode_len_bits.get()));
	gen_decode_tabs(civ3::bytes_of(w.length_codes()), explode_len_bits.get(), explode_len_codes.get());
	civ3::bytes_of(w.ex_len_bits()).copy(explode_ex_len_bits.get(), sizeof(explode_ex_len_bits.get()));
	civ3::bytes_of(w.len_base()).copy(explode_len_base.get(), sizeof(explode_len_base.get()));
	civ3::bytes_of(w.dist_bits()).copy(explode_dist_bits.get(), sizeof(explode_dist_bits.get()));
	gen_decode_tabs(civ3::bytes_of(w.dist_pos_codes()), explode_dist_bits.get(), explode_dist_codes.get());
	return expand(c, w) == decode_error ? aborted : ok;
}

CIV3_ADAPTER(implode, civ3::dcl::implode);
CIV3_ADAPTER(explode, civ3::dcl::explode);
