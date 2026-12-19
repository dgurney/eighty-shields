//! PKWARE's Data Compression Library, which compresses saved games:
//! `crc32`, `implode` and `explode`, byte for byte as the original's.
//!
//! The decoder keeps the original table offsets so that a read beyond
//! one table reaches the next. The encoder reproduces the bytes DCL can
//! compare beyond its window when choosing the last match.

use civ3_core::log::fatal;

/// The library's results: implode's and explode's return values.
pub const OK: u32 = 0;
/// Not 1, 2 or 4 KiB (explode: the header's 4 to 6 bits).
pub const INVALID_DICTSIZE: u32 = 1;
/// Neither binary nor ASCII.
pub const INVALID_MODE: u32 = 2;
/// Explode: the first read gave 4 bytes or fewer.
pub const BAD_DATA: u32 = 3;
/// Explode: the data ended early or is corrupt.
pub const ABORTED: u32 = 4;
/// The compression types.
pub const BINARY: u32 = 0;
pub const ASCII: u32 = 1;
/// Explode's literals: below 0x100 a byte, then the repetition lengths
/// (literal - 0xfe), the end of the data and an error.
pub const END_OF_DATA: u32 = 0x305;
pub const DECODE_ERROR: u32 = 0x306;

const LENGTH_CODE_BASE: u32 = 0xfe;

/// The callbacks: the game's read and write of the files it compresses.
pub trait Io {
	/// Up to `buffer.len()` bytes (the size the original passes) into
	/// `buffer`: how many it read, 0 at the end.
	fn read(&mut self, buffer: &mut [u8]) -> u32;
	/// The bytes out. The library does not read the callback's result.
	fn write(&mut self, buffer: &[u8]);
}

/// The CRC-32 table of the reflected polynomial 0xedb88320. The image
/// keeps it writable, but nothing writes it.
pub const DCL_CRC_TABLE: [u32; 0x100] = [
	0x00000000, 0x77073096, 0xee0e612c, 0x990951ba, 0x076dc419, 0x706af48f, 0xe963a535, 0x9e6495a3,
	0x0edb8832, 0x79dcb8a4, 0xe0d5e91e, 0x97d2d988, 0x09b64c2b, 0x7eb17cbd, 0xe7b82d07, 0x90bf1d91,
	0x1db71064, 0x6ab020f2, 0xf3b97148, 0x84be41de, 0x1adad47d, 0x6ddde4eb, 0xf4d4b551, 0x83d385c7,
	0x136c9856, 0x646ba8c0, 0xfd62f97a, 0x8a65c9ec, 0x14015c4f, 0x63066cd9, 0xfa0f3d63, 0x8d080df5,
	0x3b6e20c8, 0x4c69105e, 0xd56041e4, 0xa2677172, 0x3c03e4d1, 0x4b04d447, 0xd20d85fd, 0xa50ab56b,
	0x35b5a8fa, 0x42b2986c, 0xdbbbc9d6, 0xacbcf940, 0x32d86ce3, 0x45df5c75, 0xdcd60dcf, 0xabd13d59,
	0x26d930ac, 0x51de003a, 0xc8d75180, 0xbfd06116, 0x21b4f4b5, 0x56b3c423, 0xcfba9599, 0xb8bda50f,
	0x2802b89e, 0x5f058808, 0xc60cd9b2, 0xb10be924, 0x2f6f7c87, 0x58684c11, 0xc1611dab, 0xb6662d3d,
	0x76dc4190, 0x01db7106, 0x98d220bc, 0xefd5102a, 0x71b18589, 0x06b6b51f, 0x9fbfe4a5, 0xe8b8d433,
	0x7807c9a2, 0x0f00f934, 0x9609a88e, 0xe10e9818, 0x7f6a0dbb, 0x086d3d2d, 0x91646c97, 0xe6635c01,
	0x6b6b51f4, 0x1c6c6162, 0x856530d8, 0xf262004e, 0x6c0695ed, 0x1b01a57b, 0x8208f4c1, 0xf50fc457,
	0x65b0d9c6, 0x12b7e950, 0x8bbeb8ea, 0xfcb9887c, 0x62dd1ddf, 0x15da2d49, 0x8cd37cf3, 0xfbd44c65,
	0x4db26158, 0x3ab551ce, 0xa3bc0074, 0xd4bb30e2, 0x4adfa541, 0x3dd895d7, 0xa4d1c46d, 0xd3d6f4fb,
	0x4369e96a, 0x346ed9fc, 0xad678846, 0xda60b8d0, 0x44042d73, 0x33031de5, 0xaa0a4c5f, 0xdd0d7cc9,
	0x5005713c, 0x270241aa, 0xbe0b1010, 0xc90c2086, 0x5768b525, 0x206f85b3, 0xb966d409, 0xce61e49f,
	0x5edef90e, 0x29d9c998, 0xb0d09822, 0xc7d7a8b4, 0x59b33d17, 0x2eb40d81, 0xb7bd5c3b, 0xc0ba6cad,
	0xedb88320, 0x9abfb3b6, 0x03b6e20c, 0x74b1d29a, 0xead54739, 0x9dd277af, 0x04db2615, 0x73dc1683,
	0xe3630b12, 0x94643b84, 0x0d6d6a3e, 0x7a6a5aa8, 0xe40ecf0b, 0x9309ff9d, 0x0a00ae27, 0x7d079eb1,
	0xf00f9344, 0x8708a3d2, 0x1e01f268, 0x6906c2fe, 0xf762575d, 0x806567cb, 0x196c3671, 0x6e6b06e7,
	0xfed41b76, 0x89d32be0, 0x10da7a5a, 0x67dd4acc, 0xf9b9df6f, 0x8ebeeff9, 0x17b7be43, 0x60b08ed5,
	0xd6d6a3e8, 0xa1d1937e, 0x38d8c2c4, 0x4fdff252, 0xd1bb67f1, 0xa6bc5767, 0x3fb506dd, 0x48b2364b,
	0xd80d2bda, 0xaf0a1b4c, 0x36034af6, 0x41047a60, 0xdf60efc3, 0xa867df55, 0x316e8eef, 0x4669be79,
	0xcb61b38c, 0xbc66831a, 0x256fd2a0, 0x5268e236, 0xcc0c7795, 0xbb0b4703, 0x220216b9, 0x5505262f,
	0xc5ba3bbe, 0xb2bd0b28, 0x2bb45a92, 0x5cb36a04, 0xc2d7ffa7, 0xb5d0cf31, 0x2cd99e8b, 0x5bdeae1d,
	0x9b64c2b0, 0xec63f226, 0x756aa39c, 0x026d930a, 0x9c0906a9, 0xeb0e363f, 0x72076785, 0x05005713,
	0x95bf4a82, 0xe2b87a14, 0x7bb12bae, 0x0cb61b38, 0x92d28e9b, 0xe5d5be0d, 0x7cdcefb7, 0x0bdbdf21,
	0x86d3d2d4, 0xf1d4e242, 0x68ddb3f8, 0x1fda836e, 0x81be16cd, 0xf6b9265b, 0x6fb077e1, 0x18b74777,
	0x88085ae6, 0xff0f6a70, 0x66063bca, 0x11010b5c, 0x8f659eff, 0xf862ae69, 0x616bffd3, 0x166ccf45,
	0xa00ae278, 0xd70dd2ee, 0x4e048354, 0x3903b3c2, 0xa7672661, 0xd06016f7, 0x4969474d, 0x3e6e77db,
	0xaed16a4a, 0xd9d65adc, 0x40df0b66, 0x37d83bf0, 0xa9bcae53, 0xdebb9ec5, 0x47b2cf7f, 0x30b5ffe9,
	0xbdbdf21c, 0xcabac28a, 0x53b39330, 0x24b4a3a6, 0xbad03605, 0xcdd70693, 0x54de5729, 0x23d967bf,
	0xb3667a2e, 0xc4614ab8, 0x5d681b02, 0x2a6f2b94, 0xb40bbe37, 0xc30c8ea1, 0x5a05df1b, 0x2d02ef8d,
];
const IMPLODE_DIST_BITS: [u8; 0x40] = [
	0x02, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06,
	0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
];
const IMPLODE_DIST_CODES: [u8; 0x40] = [
	0x03, 0x0d, 0x05, 0x19, 0x09, 0x11, 0x01, 0x3e, 0x1e, 0x2e, 0x0e, 0x36, 0x16, 0x26, 0x06, 0x3a,
	0x1a, 0x2a, 0x0a, 0x32, 0x12, 0x22, 0x42, 0x02, 0x7c, 0x3c, 0x5c, 0x1c, 0x6c, 0x2c, 0x4c, 0x0c,
	0x74, 0x34, 0x54, 0x14, 0x64, 0x24, 0x44, 0x04, 0x78, 0x38, 0x58, 0x18, 0x68, 0x28, 0x48, 0x08,
	0xf0, 0x70, 0xb0, 0x30, 0xd0, 0x50, 0x90, 0x10, 0xe0, 0x60, 0xa0, 0x20, 0xc0, 0x40, 0x80, 0x00,
];
const IMPLODE_EX_LEN_BITS: [u8; 0x10] = [
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
];
const IMPLODE_LEN_BITS: [u8; 0x10] = [
	0x03, 0x02, 0x03, 0x03, 0x04, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x07, 0x07,
];
const IMPLODE_LEN_CODES: [u8; 0x10] = [
	0x05, 0x03, 0x01, 0x06, 0x0a, 0x02, 0x0c, 0x14, 0x04, 0x18, 0x08, 0x30, 0x10, 0x20, 0x40, 0x00,
];
const IMPLODE_ASCII_BITS: [u8; 0x100] = [
	0x0b, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x08, 0x07, 0x0c, 0x0c, 0x07, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0d, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x04, 0x0a, 0x08, 0x0c, 0x0a, 0x0c, 0x0a, 0x08, 0x07, 0x07, 0x08, 0x09, 0x07, 0x06, 0x07, 0x08,
	0x07, 0x06, 0x07, 0x07, 0x07, 0x07, 0x08, 0x07, 0x07, 0x08, 0x08, 0x0c, 0x0b, 0x07, 0x09, 0x0b,
	0x0c, 0x06, 0x07, 0x06, 0x06, 0x05, 0x07, 0x08, 0x08, 0x06, 0x0b, 0x09, 0x06, 0x07, 0x06, 0x06,
	0x07, 0x0b, 0x06, 0x06, 0x06, 0x07, 0x09, 0x08, 0x09, 0x09, 0x0b, 0x08, 0x0b, 0x09, 0x0c, 0x08,
	0x0c, 0x05, 0x06, 0x06, 0x06, 0x05, 0x06, 0x06, 0x06, 0x05, 0x0b, 0x07, 0x05, 0x06, 0x05, 0x05,
	0x06, 0x0a, 0x05, 0x05, 0x05, 0x05, 0x08, 0x07, 0x08, 0x08, 0x0a, 0x0b, 0x0b, 0x0c, 0x0c, 0x0c,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0d, 0x0c, 0x0d, 0x0d, 0x0d, 0x0c, 0x0d, 0x0d, 0x0d, 0x0c, 0x0d, 0x0d, 0x0d, 0x0d, 0x0c, 0x0d,
	0x0d, 0x0d, 0x0c, 0x0c, 0x0c, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
];
const IMPLODE_ASCII_CODES: [u16; 0x100] = [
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
];
const EXPLODE_DIST_BITS: [u8; 0x40] = [
	0x02, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06,
	0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
];
const EXPLODE_DIST_CODES: [u8; 0x40] = [
	0x03, 0x0d, 0x05, 0x19, 0x09, 0x11, 0x01, 0x3e, 0x1e, 0x2e, 0x0e, 0x36, 0x16, 0x26, 0x06, 0x3a,
	0x1a, 0x2a, 0x0a, 0x32, 0x12, 0x22, 0x42, 0x02, 0x7c, 0x3c, 0x5c, 0x1c, 0x6c, 0x2c, 0x4c, 0x0c,
	0x74, 0x34, 0x54, 0x14, 0x64, 0x24, 0x44, 0x04, 0x78, 0x38, 0x58, 0x18, 0x68, 0x28, 0x48, 0x08,
	0xf0, 0x70, 0xb0, 0x30, 0xd0, 0x50, 0x90, 0x10, 0xe0, 0x60, 0xa0, 0x20, 0xc0, 0x40, 0x80, 0x00,
];
const EXPLODE_EX_LEN_BITS: [u8; 0x10] = [
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
];
const EXPLODE_LEN_BASE: [u16; 0x10] = [
	0x0000, 0x0001, 0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0007, 0x0008, 0x000a, 0x000e, 0x0016,
	0x0026, 0x0046, 0x0086, 0x0106,
];
const EXPLODE_LEN_BITS: [u8; 0x10] = [
	0x03, 0x02, 0x03, 0x03, 0x04, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x07, 0x07,
];
const EXPLODE_LEN_CODES: [u8; 0x10] = [
	0x05, 0x03, 0x01, 0x06, 0x0a, 0x02, 0x0c, 0x14, 0x04, 0x18, 0x08, 0x30, 0x10, 0x20, 0x40, 0x00,
];
const EXPLODE_ASCII_BITS: [u8; 0x100] = [
	0x0b, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x08, 0x07, 0x0c, 0x0c, 0x07, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0d, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x04, 0x0a, 0x08, 0x0c, 0x0a, 0x0c, 0x0a, 0x08, 0x07, 0x07, 0x08, 0x09, 0x07, 0x06, 0x07, 0x08,
	0x07, 0x06, 0x07, 0x07, 0x07, 0x07, 0x08, 0x07, 0x07, 0x08, 0x08, 0x0c, 0x0b, 0x07, 0x09, 0x0b,
	0x0c, 0x06, 0x07, 0x06, 0x06, 0x05, 0x07, 0x08, 0x08, 0x06, 0x0b, 0x09, 0x06, 0x07, 0x06, 0x06,
	0x07, 0x0b, 0x06, 0x06, 0x06, 0x07, 0x09, 0x08, 0x09, 0x09, 0x0b, 0x08, 0x0b, 0x09, 0x0c, 0x08,
	0x0c, 0x05, 0x06, 0x06, 0x06, 0x05, 0x06, 0x06, 0x06, 0x05, 0x0b, 0x07, 0x05, 0x06, 0x05, 0x05,
	0x06, 0x0a, 0x05, 0x05, 0x05, 0x05, 0x08, 0x07, 0x08, 0x08, 0x0a, 0x0b, 0x0b, 0x0c, 0x0c, 0x0c,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c,
	0x0d, 0x0c, 0x0d, 0x0d, 0x0d, 0x0c, 0x0d, 0x0d, 0x0d, 0x0c, 0x0d, 0x0d, 0x0d, 0x0d, 0x0c, 0x0d,
	0x0d, 0x0d, 0x0c, 0x0c, 0x0c, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
];
const EXPLODE_ASCII_CODES: [u16; 0x100] = [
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
];

// x86 masks variable shift counts. Decoding can read stale table entries.
fn shl(value: u32, bits: u32) -> u32 {
	value << (bits & 31)
}
fn shr(value: u32, bits: u32) -> u32 {
	value >> (bits & 31)
}

/// crc32(buffer, &size, &crc): the CRC-32 of the buffer's bytes, continued
/// from `prior`, by the reflected polynomial's table but without the usual
/// inversions before and after.
pub fn crc32(buffer: &[u8], prior: u32) -> u32 {
	let table = &DCL_CRC_TABLE;
	buffer.iter().fold(prior, |crc, &b| {
		table[((u32::from(b) ^ crc) & 0xff) as usize] ^ crc >> 8
	})
}

/// A work buffer's bytes, read and written by value at original offsets.
struct Memory {
	bytes: Box<[u8]>,
}

impl Memory {
	fn zeroed(size: usize) -> Self {
		Self {
			bytes: vec![0; size].into_boxed_slice(),
		}
	}
	// Past the buffer is the heap's next block, which nothing the library
	// does reaches; it reads as zero.
	fn u8(&self, at: u32) -> u32 {
		u32::from(self.bytes.get(at as usize).copied().unwrap_or(0))
	}
	fn u16(&self, at: u32) -> u32 {
		self.u8(at) | self.u8(at + 1) << 8
	}
	fn u32(&self, at: u32) -> u32 {
		self.u16(at) | self.u16(at + 2) << 16
	}
	fn set_u8(&mut self, at: u32, value: u32) {
		match self.bytes.get_mut(at as usize) {
			Some(b) => *b = value as u8,
			None => fatal(format_args!("DCL writes past its work buffer at {at:#x}")),
		}
	}
	fn set_u16(&mut self, at: u32, value: u32) {
		self.set_u8(at, value);
		self.set_u8(at + 1, value >> 8);
	}
	fn set_u32(&mut self, at: u32, value: u32) {
		self.set_u16(at, value);
		self.set_u16(at + 2, value >> 16);
	}
	fn slice(&self, at: u32, len: u32) -> &[u8] {
		&self.bytes[at as usize..(at + len) as usize]
	}
	fn slice_mut(&mut self, at: u32, len: u32) -> &mut [u8] {
		&mut self.bytes[at as usize..(at + len) as usize]
	}
	// memmove, reading past the buffer's end as zero.
	fn copy(&mut self, to: u32, from: u32, len: u32) {
		let bytes: Vec<u8> = (from..from + len).map(|at| self.u8(at) as u8).collect();
		self.slice_mut(to, len).copy_from_slice(&bytes);
	}
}

const BLOCK: usize = 0x1000;
const MAX_REP: usize = 0x204;
const WINDOW: usize = BLOCK + MAX_REP + BLOCK;
const PADDED: usize = WINDOW + MAX_REP;

/// The encoder's dictionary, lookahead and index of earlier byte pairs.
pub struct ImplodeWork {
	window: Box<[u8; PADDED]>,
	heads: Box<[u16; 0xa00]>,
	previous: Box<[u16; PADDED]>,
	run_start: Box<[u16; PADDED]>,
	indexed: usize,
}

impl Default for ImplodeWork {
	fn default() -> Self {
		Self::new()
	}
}

impl ImplodeWork {
	/// Size of the original DCL work buffer.
	pub const SIZE: usize = 0x8dd8;

	pub fn new() -> Self {
		Self {
			window: Box::new([0; PADDED]),
			heads: Box::new([0; 0xa00]),
			previous: Box::new([0; PADDED]),
			run_start: Box::new([0; PADDED]),
			indexed: 0,
		}
	}

	// Slide the index with the dictionary. Zero ends a chain, since DCL
	// never searches as far back as offset zero. The last retained byte
	// gets its partner on the next read.
	fn advance(&mut self, keep: usize) {
		self.window.copy_within(BLOCK..BLOCK + keep, 0);
		self.indexed = keep - 1;
		for head in self.heads.iter_mut() {
			*head = head.saturating_sub(BLOCK as u16);
		}
		for table in [&mut self.previous, &mut self.run_start] {
			for i in 0..self.indexed {
				table[i] = table[BLOCK + i].saturating_sub(BLOCK as u16);
			}
		}
	}

	// At EOF DCL chooses a match before shortening it to the bytes left.
	// A nearly full final read can compare through the end of the window
	// into the list of pair offsets, stably sorted by DCL's hash.
	fn pad_window(&mut self, begin: usize, end: usize) {
		let hash = |i: usize| self.window[i] as usize * 4 + self.window[i + 1] as usize * 5;
		if end + MAX_REP > WINDOW {
			let mut offsets: Vec<_> = (begin..=end).collect();
			offsets.sort_by_key(|&i| hash(i));
			let (padding, _) = self.window[WINDOW..].as_chunks_mut::<2>();
			for (bytes, i) in padding.iter_mut().zip(offsets) {
				*bytes = (i as u16).to_le_bytes();
			}
		} else if end + MAX_REP == WINDOW {
			// The next sort's last pair may include the first byte of this one.
			let mut first = begin;
			for i in begin + 1..=end {
				if hash(first) == 0 {
					break;
				}
				if hash(i) < hash(first) {
					first = i;
				}
			}
			self.window[WINDOW] = first as u8;
		}
	}

	fn index(&mut self, begin: usize, end: usize) {
		self.pad_window(begin, end);
		let from = self.indexed.max(begin);
		let mut start = from;
		if from > begin && self.window[from] == self.window[from - 1] {
			start = self.run_start[from - 1] as usize;
		}
		// Give each repeated byte a bucket of its own. All other pairs can
		// share buckets because the match checks their bytes.
		for i in from..end + MAX_REP - 1 {
			let a = self.window[i] as usize;
			let b = self.window[i + 1] as usize;
			let key = if a == b { a } else { 256 + 4 * a + 5 * b };
			self.previous[i] = std::mem::replace(&mut self.heads[key], i as u16);
			self.run_start[i] = start as u16;
			if a != b {
				start = i + 1;
			}
		}
	}

	// Count each run once. A save has thousands of overlapping pairs of
	// zeros in a single dictionary. The rightmost match in a run ends at
	// its last byte, except that a match can overlap the input itself.
	fn match_run(&self, pos: usize, oldest: usize, run: usize) -> (usize, usize) {
		let mut best = (1, 0);
		let mut last = self.previous[pos] as usize;
		if last == pos - 1 {
			last = self.previous[last] as usize;
		}
		while last >= oldest {
			let first = oldest.max(self.run_start[last] as usize);
			let overlap = last == pos - 2;
			let len = if overlap {
				run
			} else {
				(last + 2 - first).min(run)
			};
			if len == run && len < MAX_REP {
				return (len, if overlap { last } else { last + 2 - len });
			}
			if len > best.0 || len == MAX_REP {
				best = (len, first);
			}
			last = self.previous[first] as usize;
		}
		best
	}

	// A literal has length one. A repetition's distance is encoded less
	// one. DCL skips distance one, prefers the nearest equal match, and
	// stops at the *first* (oldest) match that reaches the length limit.
	fn find(&self, pos: usize, oldest: usize) -> (usize, usize) {
		let needle = &self.window[pos..pos + MAX_REP];
		let (mut length, mut found) = (1, 0);
		if needle[0] == needle[1] {
			let run = common_prefix(&needle[1..], needle) + 1;
			(length, found) = self.match_run(pos, oldest, run);
			if length < run || length == MAX_REP {
				return (length, pos - found - 1);
			}
		}
		// To beat a run the match must also contain the pair straddling
		// its end. For other inputs this is just the first pair.
		let offset = length - 1;
		let mut at = self.previous[pos + offset] as usize;
		while at >= oldest + offset {
			let candidate = at - offset;
			if candidate + 1 < pos
				&& self.window[candidate + length] == needle[length]
				&& self.window[candidate] == needle[0]
			{
				let n = common_prefix(needle, &self.window[candidate..]);
				if n == MAX_REP {
					let first = self.window[oldest..candidate + MAX_REP]
						.windows(MAX_REP)
						.position(|w| {
							w[offset..offset + 2] == needle[offset..offset + 2] && w == needle
						})
						.unwrap();
					return (n, pos - (oldest + first) - 1);
				}
				if n > length {
					(length, found) = (n, candidate);
				}
			}
			at = self.previous[at] as usize;
		}
		(length, pos - found - 1)
	}
}

// Compare a word at a time. Little endian puts the first differing byte
// at the low end on every host.
fn common_prefix(a: &[u8], b: &[u8]) -> usize {
	let mut n = 0;
	while n + 8 <= a.len() {
		let word = |s: &[u8]| u64::from_le_bytes(s[n..n + 8].try_into().unwrap());
		let diff = word(a) ^ word(b);
		if diff != 0 {
			return n + diff.trailing_zeros() as usize / 8;
		}
		n += 8;
	}
	while n < a.len() && a[n] == b[n] {
		n += 1;
	}
	n
}

// Flush whole words so that parts can be joined without padding a
// partially written byte. Only the end marker gets byte alignment.
#[derive(Default)]
struct Bits {
	bytes: Vec<u8>,
	pending: u64,
	count: u32,
}

impl Bits {
	fn push(&mut self, code: u32, width: u32) {
		self.pending |= u64::from(code) << self.count;
		self.count += width;
		if self.count >= 32 {
			self.bytes
				.extend_from_slice(&(self.pending as u32).to_le_bytes());
			self.pending >>= 32;
			self.count -= 32;
		}
	}

	fn append(&mut self, other: Self) {
		self.bytes.reserve(other.bytes.len());
		for word in other.bytes.as_chunks::<4>().0 {
			self.push(u32::from_le_bytes(*word), 32);
		}
		self.push(other.pending as u32, other.count);
	}

	fn finish(mut self) -> Vec<u8> {
		let size = self.count.div_ceil(8) as usize;
		self.bytes
			.extend_from_slice(&self.pending.to_le_bytes()[..size]);
		self.bytes
	}
}

// A leading one introduces the length code and its extra bits. The last
// code ends the stream.
const END_LENGTH: usize = (END_OF_DATA - LENGTH_CODE_BASE) as usize;
const LENGTHS: [(u32, u32); END_LENGTH + 1] = {
	let mut lengths = [(0, 0); END_LENGTH + 1];
	let mut n = 2;
	let mut k = 0;
	while k < IMPLODE_LEN_BITS.len() {
		let extra = IMPLODE_EX_LEN_BITS[k] as u32;
		let width = IMPLODE_LEN_BITS[k] as u32 + 1;
		let code = (IMPLODE_LEN_CODES[k] as u32) << 1 | 1;
		let mut offset = 0;
		while offset < 1 << extra {
			lengths[n] = (offset << width | code, width + extra);
			n += 1;
			offset += 1;
		}
		k += 1;
	}
	lengths
};

struct Encoder {
	dict: usize,
	mode: u32,
	pos: usize,
	block: usize,
	out: Bits,
}

impl Encoder {
	fn new(mode: u32, dict: usize, start: usize) -> Self {
		// Each full read holds back MAX_REP bytes for the next block.
		let block = (start + MAX_REP) / BLOCK;
		let pos = start + dict + MAX_REP - block * BLOCK;
		let mut out = Bits::default();
		if start == 0 {
			out.push(mode | ((dict.trailing_zeros() - 6) << 8), 16);
		}
		Self {
			mode,
			dict,
			block,
			pos,
			out,
		}
	}

	fn literal(&mut self, byte: u8) {
		if self.mode == BINARY {
			self.out.push(u32::from(byte) << 1, 9);
		} else {
			self.out.push(
				u32::from(IMPLODE_ASCII_CODES[byte as usize]) << 1,
				u32::from(IMPLODE_ASCII_BITS[byte as usize]) + 1,
			);
		}
	}

	fn repeat(&mut self, len: usize, distance: usize) {
		let (code, width) = LENGTHS[len];
		let bits = if len == 2 {
			2
		} else {
			self.dict.trailing_zeros() - 6
		};
		let high = distance >> bits;
		let dist_code = u32::from(IMPLODE_DIST_CODES[high]);
		let dist_width = u32::from(IMPLODE_DIST_BITS[high]);
		let low = distance as u32 & ((1 << bits) - 1);
		self.out.push(
			code | ((dist_code | low << dist_width) << width),
			width + dist_width + bits,
		);
	}

	// The first two windows start with less than a full dictionary. The
	// original excludes as many bytes from the second one as the last
	// match of the first extended into the lookahead.
	fn encode_block(&mut self, work: &mut ImplodeWork, read: usize, limit: usize) -> bool {
		let dict = self.dict;
		let ended = read < BLOCK;
		let end = read + dict + if ended { MAX_REP } else { 0 };
		let mut pos = self.pos;
		let begin = match self.block {
			0 => pos,
			1 if dict == BLOCK => pos - dict + MAX_REP,
			_ => pos - dict,
		};
		work.index(begin, end);
		let find = |i: usize| work.find(i, begin.max(i + 1 - dict));
		let limit = limit.saturating_add(dict + MAX_REP) - self.block * BLOCK;
		while pos < end.min(limit) {
			let (mut len, mut distance) = find(pos);
			loop {
				let clipped = ended && pos + len > end;
				if clipped {
					len = end - pos;
				}
				if len == 1 || (len == 2 && distance >= 0x100) {
					self.literal(work.window[pos]);
					pos += 1;
					break;
				}
				// For short matches DCL may send a literal to reach a
				// longer match one byte later.
				if !clipped && len < 8 && pos + 1 < end {
					let (next, back) = find(pos + 1);
					if next > len + usize::from(distance <= 0x80) {
						self.literal(work.window[pos]);
						pos += 1;
						(len, distance) = (next, back);
						continue;
					}
				}
				self.repeat(len, distance);
				pos += len;
				break;
			}
		}
		if ended {
			let (code, width) = LENGTHS[END_LENGTH];
			self.out.push(code, width);
			return true;
		}
		if pos >= limit {
			return true;
		}
		self.block += 1;
		self.pos = pos - BLOCK;
		work.advance(dict + MAX_REP);
		false
	}
}

/// Compress a stream with DCL's 4 KiB input and 2 KiB output callbacks.
pub fn implode(io: &mut dyn Io, work: &mut ImplodeWork, mode: u32, dict_size: u32) -> u32 {
	if !matches!(dict_size, 0x400 | 0x800 | 0x1000) {
		return INVALID_DICTSIZE;
	}
	if !matches!(mode, BINARY | ASCII) {
		return INVALID_MODE;
	}
	work.heads.fill(0);
	work.indexed = 0;
	let mut encoder = Encoder::new(mode, dict_size as usize, 0);
	let start = encoder.dict + MAX_REP;
	loop {
		let mut read = 0;
		while read < BLOCK {
			let got = io.read(&mut work.window[start + read..start + BLOCK]);
			if got == 0 {
				break;
			}
			read += got as usize;
		}
		let done = encoder.encode_block(work, read, usize::MAX);
		let out = &mut encoder.out;
		let full = out.bytes.len() / 0x800 * 0x800;
		for bytes in out.bytes[..full].chunks(0x800) {
			io.write(bytes);
		}
		out.bytes.drain(..full);
		if done {
			io.write(&encoder.out.finish());
			return OK;
		}
	}
}

fn encode_part(input: &[u8], start: usize, limit: usize) -> Bits {
	let mut encoder = Encoder::new(BINARY, BLOCK, start);
	let mut work = ImplodeWork::new();
	let begin = BLOCK + MAX_REP;
	let offset = encoder.block * BLOCK;
	if offset != 0 {
		work.window[..begin].copy_from_slice(&input[offset - begin..offset]);
	}
	loop {
		let from = encoder.block * BLOCK;
		let read = (input.len() - from).min(BLOCK);
		work.window[begin..begin + read].copy_from_slice(&input[from..from + read]);
		if encoder.encode_block(&mut work, read, limit) {
			return encoder.out;
		}
	}
}

// A match crossing a cut would have to repeat the two bytes straddling
// it. If that pair is absent from the whole dictionary, the cut is a
// token boundary regardless of earlier choices. Keep the original block
// alignment and history on both sides so lookahead is unchanged.
fn split_point(input: &[u8], at: usize) -> Option<usize> {
	let mut seen = [false; 65536];
	let begin = at - BLOCK;
	for (i, pair) in input[begin..at + BLOCK].windows(2).enumerate() {
		let key = u16::from_le_bytes(pair.try_into().unwrap()) as usize;
		if i >= BLOCK && !seen[key] {
			return Some(begin + i + 1);
		}
		seen[key] = true;
	}
	None
}

/// A saved game uses binary literals and the 4 KiB dictionary. Large
/// saves can be encoded in parallel without changing the token stream.
pub fn implode_binary(input: &[u8]) -> Vec<u8> {
	const MIN_PART: usize = 256 * 1024;
	let parts = input.len() / MIN_PART;
	if parts < 2 || cfg!(target_arch = "wasm32") {
		return encode_part(input, 0, input.len()).finish();
	}
	let parts = parts.min(std::thread::available_parallelism().map_or(1, usize::from));
	let chunk = input.len() / parts;
	std::thread::scope(|scope| {
		let mut workers = Vec::new();
		// Work backwards so that the calling thread can start the output
		// and append each part in order. A missed cut just makes the next
		// part larger, including when a worker cannot be started.
		let mut limit = input.len();
		for i in (1..parts).rev() {
			if let Some(start) = split_point(input, i * chunk)
				&& let Ok(worker) = std::thread::Builder::new()
					.spawn_scoped(scope, move || encode_part(input, start, limit))
			{
				workers.push(worker);
				limit = start;
			}
		}
		let mut bits = encode_part(input, 0, limit);
		for worker in workers.into_iter().rev() {
			bits.append(worker.join().unwrap());
		}
		bits.finish()
	})
}

// explode's work buffer, 0x3134 bytes. The decoding tables take the low
// bits of the bit buffer (the next bits of the input, least significant
// first) to the code they start.
const E_MODE: u32 = 0x0004; // BINARY or ASCII
const E_OUT_POS: u32 = 0x0008; // in out_buf
const E_DICT_BITS: u32 = 0x000c; // 4, 5 or 6
const E_DICT_MASK: u32 = 0x0010;
const E_BIT_BUF: u32 = 0x0014; // the next bits of the input
const E_EXTRA_BITS: u32 = 0x0018; // in bit_buf beyond its low 8
const E_IN_POS: u32 = 0x001c; // in in_buf
const E_IN_BYTES: u32 = 0x0020; // in in_buf
const E_OUT_BUF: u32 = 0x0030; // [u8; 0x2204], 0x1000 bytes of dictionary, then the output
const E_IN_BUF: u32 = 0x2234; // [u8; 0x800]
const E_DIST_POS_CODES: u32 = 0x2a34; // a distance code by its low 8 bits
const E_LENGTH_CODES: u32 = 0x2b34;
const E_ASCII_CODES: u32 = 0x2c34; // ASCII literals by their low 8 bits, 0xff: longer
const E_ASCII_CODES_4: u32 = 0x2d34; // the rest: the 8 bits after 4
const E_ASCII_CODES_6: u32 = 0x2e34; // [u8; 0x80], the 7 bits after 6
const E_ASCII_CODES_8: u32 = 0x2eb4; // the 8 bits after 8 zero bits
const E_ASCII_BITS: u32 = 0x2fb4; // each literal's code length (less the bits above)
const E_DIST_BITS: u32 = 0x30b4; // [u8; 0x40]
const E_LEN_BITS: u32 = 0x30f4; // [u8; 0x10]
const E_EX_LEN_BITS: u32 = 0x3104; // [u8; 0x10], the extra bits of each length code
const E_LEN_BASE: u32 = 0x3114; // [u16; 0x10]

/// explode's work buffer.
pub struct ExplodeWork {
	m: Memory,
}

impl Default for ExplodeWork {
	fn default() -> Self {
		Self::new()
	}
}

impl ExplodeWork {
	pub const SIZE: usize = 0x3134;

	/// Zeroed, as the game's allocation leaves it.
	pub fn new() -> Self {
		Self {
			m: Memory::zeroed(Self::SIZE),
		}
	}

	fn get(&self, field: u32) -> u32 {
		self.m.u32(field)
	}
	fn set(&mut self, field: u32, value: u32) {
		self.m.set_u32(field, value);
	}

	// The input's next `nbits` bits dropped: true where the input ended.
	fn waste_bits(&mut self, io: &mut dyn Io, nbits: u32) -> bool {
		let extra = self.get(E_EXTRA_BITS);
		if extra >= nbits {
			self.set(E_EXTRA_BITS, extra - nbits);
			self.set(E_BIT_BUF, shr(self.get(E_BIT_BUF), nbits));
			return false;
		}
		self.set(E_BIT_BUF, shr(self.get(E_BIT_BUF), extra));
		if self.get(E_IN_POS) == self.get(E_IN_BYTES) {
			self.set(E_IN_POS, 0x800);
			let got = io.read(self.m.slice_mut(E_IN_BUF, 0x800));
			self.set(E_IN_BYTES, got);
			if got == 0 {
				return true;
			}
			self.set(E_IN_POS, 0);
		}
		let pos = self.get(E_IN_POS);
		let bits = self.m.u8(E_IN_BUF + pos) << 8 | self.get(E_BIT_BUF);
		self.set(E_IN_POS, pos + 1);
		let now = self.get(E_EXTRA_BITS);
		self.set(E_BIT_BUF, shr(bits, nbits.wrapping_sub(now)));
		self.set(E_EXTRA_BITS, now.wrapping_sub(nbits).wrapping_add(8));
		false
	}

	fn decode_lit(&mut self, io: &mut dyn Io) -> u32 {
		if self.get(E_BIT_BUF) & 1 != 0 {
			if self.waste_bits(io, 1) {
				return DECODE_ERROR;
			}
			let group = self.m.u8(E_LENGTH_CODES + (self.get(E_BIT_BUF) & 0xff));
			if self.waste_bits(io, self.m.u8(E_LEN_BITS + group)) {
				return DECODE_ERROR;
			}
			let extra = self.m.u8(E_EX_LEN_BITS + group);
			if extra == 0 {
				return group + 0x100;
			}
			let offset = (shl(1, extra) - 1) & self.get(E_BIT_BUF);
			// The input may end right after the end code's extra bits.
			if self.waste_bits(io, extra) && group + offset != 0x10e {
				return DECODE_ERROR;
			}
			return self.m.u16(E_LEN_BASE + 2 * group) + offset + 0x100;
		}
		if self.waste_bits(io, 1) {
			return DECODE_ERROR;
		}
		let low = self.get(E_BIT_BUF) & 0xff;
		if self.get(E_MODE) == BINARY {
			return if self.waste_bits(io, 8) {
				DECODE_ERROR
			} else {
				low
			};
		}
		let literal = if low == 0 {
			if self.waste_bits(io, 8) {
				return DECODE_ERROR;
			}
			self.m.u8(E_ASCII_CODES_8 + (self.get(E_BIT_BUF) & 0xff))
		} else {
			match self.m.u8(E_ASCII_CODES + low) {
				0xff if low & 0x3f != 0 => {
					if self.waste_bits(io, 4) {
						return DECODE_ERROR;
					}
					self.m.u8(E_ASCII_CODES_4 + (self.get(E_BIT_BUF) & 0xff))
				}
				0xff => {
					if self.waste_bits(io, 6) {
						return DECODE_ERROR;
					}
					self.m.u8(E_ASCII_CODES_6 + (self.get(E_BIT_BUF) & 0x7f))
				}
				code => code,
			}
		};
		if self.waste_bits(io, self.m.u8(E_ASCII_BITS + literal)) {
			DECODE_ERROR
		} else {
			literal
		}
	}

	// A repetition's distance, 0 where the input ended.
	fn decode_dist(&mut self, io: &mut dyn Io, length: u32) -> u32 {
		let high = self.m.u8(E_DIST_POS_CODES + (self.get(E_BIT_BUF) & 0xff));
		if self.waste_bits(io, self.m.u8(E_DIST_BITS + high)) {
			return 0;
		}
		let (low_bits, mask) = if length == 2 {
			(2, 3)
		} else {
			(self.get(E_DICT_BITS), self.get(E_DICT_MASK))
		};
		let distance = shl(high, low_bits) | (self.get(E_BIT_BUF) & mask);
		if self.waste_bits(io, low_bits) {
			0
		} else {
			distance + 1
		}
	}

	fn expand(&mut self, io: &mut dyn Io) -> u32 {
		self.set(E_OUT_POS, 0x1000);
		let literal = loop {
			let literal = self.decode_lit(io);
			if literal >= END_OF_DATA {
				break literal;
			}
			if literal < 0x100 {
				let pos = self.get(E_OUT_POS);
				self.m.set_u8(E_OUT_BUF + pos, literal);
				self.set(E_OUT_POS, pos + 1);
			} else {
				let length = literal - LENGTH_CODE_BASE;
				let distance = self.decode_dist(io, length);
				if distance == 0 {
					break DECODE_ERROR;
				}
				let pos = self.get(E_OUT_POS);
				self.set(E_OUT_POS, pos + length);
				// A repetition can be longer than its distance.
				for i in 0..length {
					let byte = self.m.u8(E_OUT_BUF + pos + i - distance);
					self.m.set_u8(E_OUT_BUF + pos + i, byte);
				}
			}
			let out_pos = self.get(E_OUT_POS);
			if out_pos >= 0x2000 {
				io.write(self.m.slice(E_OUT_BUF + 0x1000, 0x1000));
				self.m.copy(E_OUT_BUF, E_OUT_BUF + 0x1000, out_pos - 0x1000);
				self.set(E_OUT_POS, out_pos - 0x1000);
			}
		};
		let last = self.get(E_OUT_POS) - 0x1000;
		io.write(self.m.slice(E_OUT_BUF + 0x1000, last));
		literal
	}

	fn fill_decode_table(&mut self, table: u32, mut index: u32, end: u32, bits: u32, value: u32) {
		let step = shl(1, bits);
		loop {
			self.m.set_u8(table + index, value);
			index += step;
			if index >= end {
				break;
			}
		}
	}

	fn gen_decode_tabs(&mut self, table: u32, bits: &[u8], codes: &[u8]) {
		for (i, (&bits, &code)) in bits.iter().zip(codes).enumerate().rev() {
			self.fill_decode_table(table, u32::from(code), 0x100, u32::from(bits), i as u32);
		}
	}

	fn gen_asc_tabs(&mut self) {
		for ch in (0..0x100u32).rev() {
			let mut bits = self.m.u8(E_ASCII_BITS + ch);
			let code = u32::from(EXPLODE_ASCII_CODES[ch as usize]);
			if bits <= 8 {
				self.fill_decode_table(E_ASCII_CODES, code, 0x100, bits, ch);
			} else if code.trailing_zeros() >= 8 {
				bits -= 8;
				self.m.set_u8(E_ASCII_BITS + ch, bits);
				self.fill_decode_table(E_ASCII_CODES_8, code >> 8, 0x100, bits & 0xff, ch);
			} else {
				self.m.set_u8(E_ASCII_CODES + (code & 0xff), 0xff);
				if code & 0x3f != 0 {
					bits -= 4;
					self.m.set_u8(E_ASCII_BITS + ch, bits);
					self.fill_decode_table(E_ASCII_CODES_4, code >> 4, 0x100, bits & 0xff, ch);
				} else {
					bits -= 6;
					self.m.set_u8(E_ASCII_BITS + ch, bits);
					self.fill_decode_table(E_ASCII_CODES_6, code >> 6, 0x80, bits & 0xff, ch);
				}
			}
		}
	}
}

/// explode(read, write, work, param): the data that `io` reads,
/// decompressed, to `io`'s writes.
pub fn explode(io: &mut dyn Io, work: &mut ExplodeWork) -> u32 {
	let w = work;
	w.set(E_IN_POS, 0x800);
	let got = io.read(w.m.slice_mut(E_IN_BUF, 0x800));
	w.set(E_IN_BYTES, got);
	if got <= 4 {
		return BAD_DATA;
	}
	w.set(E_MODE, w.m.u8(E_IN_BUF));
	w.set(E_DICT_BITS, w.m.u8(E_IN_BUF + 1));
	w.set(E_BIT_BUF, w.m.u8(E_IN_BUF + 2));
	w.set(E_EXTRA_BITS, 0);
	w.set(E_IN_POS, 3);
	let dict_bits = w.get(E_DICT_BITS);
	if !(4..=6).contains(&dict_bits) {
		return INVALID_DICTSIZE;
	}
	w.set(E_DICT_MASK, 0xffff >> (16 - dict_bits));
	match w.get(E_MODE) {
		BINARY => {}
		ASCII => {
			w.m.slice_mut(E_ASCII_BITS, 0x100)
				.copy_from_slice(&EXPLODE_ASCII_BITS);
			w.gen_asc_tabs();
		}
		_ => return INVALID_MODE,
	}
	w.m.slice_mut(E_LEN_BITS, 0x10)
		.copy_from_slice(&EXPLODE_LEN_BITS);
	w.gen_decode_tabs(E_LENGTH_CODES, &EXPLODE_LEN_BITS, &EXPLODE_LEN_CODES);
	w.m.slice_mut(E_EX_LEN_BITS, 0x10)
		.copy_from_slice(&EXPLODE_EX_LEN_BITS);
	for (k, base) in EXPLODE_LEN_BASE.iter().enumerate() {
		w.m.set_u16(E_LEN_BASE + 2 * k as u32, u32::from(*base));
	}
	w.m.slice_mut(E_DIST_BITS, 0x40)
		.copy_from_slice(&EXPLODE_DIST_BITS);
	w.gen_decode_tabs(E_DIST_POS_CODES, &EXPLODE_DIST_BITS, &EXPLODE_DIST_CODES);
	if w.expand(io) == DECODE_ERROR {
		ABORTED
	} else {
		OK
	}
}

#[cfg(test)]
mod tests;
