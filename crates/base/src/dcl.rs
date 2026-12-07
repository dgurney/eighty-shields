//! PKWARE's Data Compression Library, which compresses saved games:
//! `crc32`, `implode` and `explode`, byte for byte as the original's.
//!
//! The work buffers hold all of their state, as the original's do, at the
//! original's offsets: their reads past one table land in the next, as the
//! original's do where a match runs past the window or a repetition past
//! the output buffer, so the buffers are their bytes, read and written at
//! those offsets. The original's callbacks and their parameter, which the
//! buffers also hold, are the `Io` passed alongside.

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
const MAX_REP: u32 = 0x204;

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
#[allow(non_upper_case_globals)]
pub const dcl_crc_table: [u32; 0x100] = [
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
#[allow(non_upper_case_globals)]
const implode_dist_bits: [u8; 0x40] = [
	0x02, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06,
	0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
];
#[allow(non_upper_case_globals)]
const implode_dist_codes: [u8; 0x40] = [
	0x03, 0x0d, 0x05, 0x19, 0x09, 0x11, 0x01, 0x3e, 0x1e, 0x2e, 0x0e, 0x36, 0x16, 0x26, 0x06, 0x3a,
	0x1a, 0x2a, 0x0a, 0x32, 0x12, 0x22, 0x42, 0x02, 0x7c, 0x3c, 0x5c, 0x1c, 0x6c, 0x2c, 0x4c, 0x0c,
	0x74, 0x34, 0x54, 0x14, 0x64, 0x24, 0x44, 0x04, 0x78, 0x38, 0x58, 0x18, 0x68, 0x28, 0x48, 0x08,
	0xf0, 0x70, 0xb0, 0x30, 0xd0, 0x50, 0x90, 0x10, 0xe0, 0x60, 0xa0, 0x20, 0xc0, 0x40, 0x80, 0x00,
];
#[allow(non_upper_case_globals)]
const implode_ex_len_bits: [u8; 0x10] = [
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
];
#[allow(non_upper_case_globals)]
const implode_len_bits: [u8; 0x10] = [
	0x03, 0x02, 0x03, 0x03, 0x04, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x07, 0x07,
];
#[allow(non_upper_case_globals)]
const implode_len_codes: [u8; 0x10] = [
	0x05, 0x03, 0x01, 0x06, 0x0a, 0x02, 0x0c, 0x14, 0x04, 0x18, 0x08, 0x30, 0x10, 0x20, 0x40, 0x00,
];
#[allow(non_upper_case_globals)]
const implode_ascii_bits: [u8; 0x100] = [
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
#[allow(non_upper_case_globals)]
const implode_ascii_codes: [u16; 0x100] = [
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
#[allow(non_upper_case_globals)]
const explode_dist_bits: [u8; 0x40] = [
	0x02, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06,
	0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
	0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
];
#[allow(non_upper_case_globals)]
const explode_dist_codes: [u8; 0x40] = [
	0x03, 0x0d, 0x05, 0x19, 0x09, 0x11, 0x01, 0x3e, 0x1e, 0x2e, 0x0e, 0x36, 0x16, 0x26, 0x06, 0x3a,
	0x1a, 0x2a, 0x0a, 0x32, 0x12, 0x22, 0x42, 0x02, 0x7c, 0x3c, 0x5c, 0x1c, 0x6c, 0x2c, 0x4c, 0x0c,
	0x74, 0x34, 0x54, 0x14, 0x64, 0x24, 0x44, 0x04, 0x78, 0x38, 0x58, 0x18, 0x68, 0x28, 0x48, 0x08,
	0xf0, 0x70, 0xb0, 0x30, 0xd0, 0x50, 0x90, 0x10, 0xe0, 0x60, 0xa0, 0x20, 0xc0, 0x40, 0x80, 0x00,
];
#[allow(non_upper_case_globals)]
const explode_ex_len_bits: [u8; 0x10] = [
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
];
#[allow(non_upper_case_globals)]
const explode_len_base: [u16; 0x10] = [
	0x0000, 0x0001, 0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0007, 0x0008, 0x000a, 0x000e, 0x0016,
	0x0026, 0x0046, 0x0086, 0x0106,
];
#[allow(non_upper_case_globals)]
const explode_len_bits: [u8; 0x10] = [
	0x03, 0x02, 0x03, 0x03, 0x04, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x07, 0x07,
];
#[allow(non_upper_case_globals)]
const explode_len_codes: [u8; 0x10] = [
	0x05, 0x03, 0x01, 0x06, 0x0a, 0x02, 0x0c, 0x14, 0x04, 0x18, 0x08, 0x30, 0x10, 0x20, 0x40, 0x00,
];
#[allow(non_upper_case_globals)]
const explode_ascii_bits: [u8; 0x100] = [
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
#[allow(non_upper_case_globals)]
const explode_ascii_codes: [u16; 0x100] = [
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
	let table = &dcl_crc_table;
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
	fn fill(&mut self, at: u32, len: u32, value: u8) {
		self.slice_mut(at, len).fill(value);
	}
	// memmove, reading past the buffer's end as zero.
	fn copy(&mut self, to: u32, from: u32, len: u32) {
		let bytes: Vec<u8> = (from..from + len).map(|at| self.u8(at) as u8).collect();
		self.slice_mut(to, len).copy_from_slice(&bytes);
	}
}

// implode's work buffer, 0x8dd8 bytes. The data to compress is read into
// the window 0x1000 bytes at a time, behind the dictionary of the bytes
// before it, and the matches are found through a hash of each pair of
// bytes: pair_offsets holds the window offsets of the pairs, grouped by
// hash, and pair_index the start of each hash's group.
const I_DISTANCE: u32 = 0x0000; // of find_rep's match, less one
const I_OUT_BYTES: u32 = 0x0004; // the whole bytes in out_buf
const I_OUT_BITS: u32 = 0x0008; // the bits in the byte after them
const I_DICT_BITS: u32 = 0x000c; // 4, 5 or 6: a distance's low bits
const I_DICT_MASK: u32 = 0x0010; // 0xf, 0x1f or 0x3f
const I_MODE: u32 = 0x0014; // BINARY or ASCII
const I_DICT_SIZE: u32 = 0x0018; // 0x400, 0x800 or 0x1000 bytes
const I_DIST_BITS: u32 = 0x001c; // [u8; 0x40], the distance codes' lengths
const I_DIST_CODES: u32 = 0x005c; // [u8; 0x40]
const I_CODE_BITS: u32 = 0x009c; // [u8; 0x306], of the literals, the lengths and the end
const I_CODES: u32 = 0x03a2; // [u16; 0x306], with the length codes' extra bits
const I_NEXT: u32 = 0x09bc; // [i16; 0x204], find_rep's: where a mismatch goes on in the match
const I_PAIR_INDEX: u32 = 0x0dc8; // [u16; 0x900], by hash
const I_OUT_BUF: u32 = 0x1fca; // [u8; 0x802]
const I_WINDOW: u32 = 0x27cc; // [u8; 0x2204], the dictionary, then the data read
const I_PAIR_OFFSETS: u32 = 0x49d0; // [u16; 0x2204], window offsets

/// implode's work buffer.
pub struct ImplodeWork {
	m: Memory,
}

impl Default for ImplodeWork {
	fn default() -> Self {
		Self::new()
	}
}

impl ImplodeWork {
	pub const SIZE: usize = 0x8dd8;

	/// Zeroed, as the game's allocation leaves it.
	pub fn new() -> Self {
		Self {
			m: Memory::zeroed(Self::SIZE),
		}
	}

	/// The buffer's bytes.
	pub fn bytes(&self) -> &[u8] {
		&self.m.bytes
	}

	fn get(&self, field: u32) -> u32 {
		self.m.u32(field)
	}
	fn set(&mut self, field: u32, value: u32) {
		self.m.set_u32(field, value);
	}
	fn window(&self, at: u32) -> u32 {
		self.m.u8(I_WINDOW + at)
	}
	fn offset(&self, index: u32) -> u32 {
		self.m.u16(I_PAIR_OFFSETS + 2 * index)
	}
	fn pair_index(&self, hash: u32) -> u32 {
		self.m.u16(I_PAIR_INDEX + 2 * hash)
	}
	fn next(&self, at: i32) -> i32 {
		self.m.u16(I_NEXT.wrapping_add(2 * at as u32)) as i16 as i32
	}
	fn set_next(&mut self, at: i32, value: i32) {
		self.m
			.set_u16(I_NEXT.wrapping_add(2 * at as u32), value as u32);
	}
	fn out_buf(&self, at: u32) -> u32 {
		self.m.u8(I_OUT_BUF + at)
	}
	fn set_out_buf(&mut self, at: u32, value: u32) {
		self.m.set_u8(I_OUT_BUF + at, value);
	}

	// Each pair is indexed by its hash.
	fn hash_pair(&self, pos: u32) -> u32 {
		self.window(pos) * 4 + self.window(pos + 1) * 5
	}

	// The counting sort leaves each bucket's offsets in ascending order so
	// find_rep can advance past older candidates.
	fn sort_buffer(&mut self, begin: u32, end: u32) {
		self.m.fill(I_PAIR_INDEX, 0x900 * 2, 0);
		let mut pos = begin;
		loop {
			let at = I_PAIR_INDEX + 2 * self.hash_pair(pos);
			self.m.set_u16(at, self.m.u16(at) + 1);
			pos += 1;
			if pos >= end {
				break;
			}
		}
		let mut sum = 0u32;
		for k in 0..0x900 {
			sum = (sum + self.pair_index(k)) & 0xffff;
			self.m.set_u16(I_PAIR_INDEX + 2 * k, sum);
		}
		let mut pos = end - 1;
		loop {
			let hash = self.hash_pair(pos);
			let slot = self.pair_index(hash).wrapping_sub(1) & 0xffff;
			self.m.set_u16(I_PAIR_INDEX + 2 * hash, slot);
			self.m.set_u16(I_PAIR_OFFSETS + 2 * slot, pos);
			let more = pos > begin;
			pos = pos.wrapping_sub(1);
			if !more {
				break;
			}
		}
	}

	// The failure function of the repetition's bytes, as far as `len`.
	fn extend(&mut self, input: u32, prefix: &mut i32, next_fill: &mut i32, len: u32) {
		loop {
			let equal = self.window(input.wrapping_add(*next_fill as u32))
				== self.window(input.wrapping_add(*prefix as u32));
			if equal || {
				*prefix = self.next(*prefix);
				*prefix == -1
			} {
				*next_fill += 1;
				*prefix += 1;
				self.set_next(*next_fill, *prefix);
			}
			if *next_fill >= len as i32 {
				break;
			}
		}
	}

	// The longest earlier match in [2, MAX_REP] (0 for none), with
	// `distance` its distance less one. Matches longer than 10 are extended
	// across later candidates by the failure links in `next`.
	fn find_rep(&mut self, input: u32) -> u32 {
		let before = input.wrapping_sub(1);
		let mut best = 1u32;
		let hash_at = I_PAIR_INDEX + 2 * self.hash_pair(input);
		// Candidates older than the dictionary are skipped for good.
		let oldest = input.wrapping_add(1).wrapping_sub(self.get(I_DICT_SIZE));
		let mut index = self.m.u16(hash_at);
		if self.offset(index) < oldest {
			loop {
				index += 1;
				if self.offset(index) >= oldest {
					break;
				}
			}
			self.m.set_u16(hash_at, index);
		}

		let mut cand = self.offset(index);
		if before <= cand {
			return 0;
		}
		loop {
			if self.window(cand + best - 1) == self.window(input + best - 1)
				&& self.window(cand) == self.window(input)
			{
				// The second byte is taken as equal: the pair's hash is.
				let mut len = 2u32;
				while self.window(cand + len) == self.window(input + len) && {
					len += 1;
					len < MAX_REP
				} {}
				if len >= best {
					self.set(I_DISTANCE, input - cand - 1);
					best = len;
					if len > 10 {
						break;
					}
				}
			}
			index += 1;
			cand = self.offset(index);
			if before <= cand {
				return if best < 2 { 0 } else { best };
			}
		}
		// (The original stores one more for the longest and takes it off here.)
		if best == MAX_REP || self.offset(index + 1) >= before {
			return best;
		}

		let mut prefix = 0i32;
		let mut next_fill = 1i32;
		self.set_next(0, -1);
		self.set_next(1, 0);
		self.extend(input, &mut prefix, &mut next_fill, best);

		// How far the bytes of the current candidate are known to match.
		let mut matched = best as i32;
		let mut cand_end = self.offset(index) + best;
		loop {
			matched = self.next(matched);
			if matched == -1 {
				matched = 0;
			}
			// The next candidate that reaches past what is known to match.
			let mut at;
			loop {
				index += 1;
				at = self.offset(index);
				if at >= before {
					return best;
				}
				if (matched as u32).wrapping_add(at) >= cand_end {
					break;
				}
			}
			let last_byte = self.window(input + best - 2);
			if self.window(best + at - 2) == last_byte {
				if (matched as u32).wrapping_add(at) != cand_end {
					matched = 0;
					cand_end = at;
				}
			} else {
				// One whose bytes match at the start and before the end.
				loop {
					index += 1;
					at = self.offset(index);
					if at >= before {
						return best;
					}
					if self.window(best + at - 2) == last_byte
						&& self.window(input) == self.window(at)
					{
						break;
					}
				}
				matched = 2;
				cand_end = at + 2;
			}
			while self.window(input.wrapping_add(matched as u32)) == self.window(cand_end) && {
				matched += 1;
				matched < MAX_REP as i32
			} {
				cand_end += 1;
			}
			if matched < best as i32 {
				continue;
			}
			self.set(I_DISTANCE, input - at - 1);
			if matched <= best as i32 {
				continue;
			}
			best = matched as u32;
			if best == MAX_REP {
				return best;
			}
			self.extend(input, &mut prefix, &mut next_fill, best);
		}
	}

	fn flush_buf(&mut self, io: &mut dyn Io) {
		io.write(self.m.slice(I_OUT_BUF, 0x800));
		let bytes = self.get(I_OUT_BYTES) - 0x800;
		let first = self.out_buf(0x800);
		let partial = self.out_buf(0x800 + bytes);
		self.set(I_OUT_BYTES, bytes);
		self.m.fill(I_OUT_BUF, 0x802, 0);
		if bytes != 0 {
			self.set_out_buf(0, first);
		}
		if self.get(I_OUT_BITS) != 0 {
			self.set_out_buf(bytes, partial);
		}
	}

	fn output_bits(&mut self, io: &mut dyn Io, mut nbits: u32, mut code: u32) {
		if nbits > 8 {
			self.output_bits(io, 8, code);
			nbits -= 8;
			code >>= 8;
		}
		let old_bits = self.get(I_OUT_BITS);
		let pos = self.get(I_OUT_BYTES);
		self.set_out_buf(pos, self.out_buf(pos) | shl(code & 0xff, old_bits));
		let total = old_bits + nbits;
		self.set(I_OUT_BITS, total);
		if total > 8 {
			let next = self.get(I_OUT_BYTES) + 1;
			self.set(I_OUT_BYTES, next);
			self.set_out_buf(next, shr(code, 8 - (old_bits & 0xff)));
			self.set(I_OUT_BITS, total & 7);
		} else {
			self.set(I_OUT_BITS, total & 7);
			if total & 7 == 0 {
				self.set(I_OUT_BYTES, self.get(I_OUT_BYTES) + 1);
			}
		}
		if self.get(I_OUT_BYTES) >= 0x800 {
			self.flush_buf(io);
		}
	}

	fn output_code(&mut self, io: &mut dyn Io, code: u32) {
		let bits = self.m.u8(I_CODE_BITS + code);
		let value = self.m.u16(I_CODES + 2 * code);
		self.output_bits(io, bits, value);
	}

	fn output_end(&mut self, io: &mut dyn Io) {
		self.output_code(io, END_OF_DATA);
		if self.get(I_OUT_BITS) != 0 {
			self.set(I_OUT_BYTES, self.get(I_OUT_BYTES) + 1);
		}
		let n = self.get(I_OUT_BYTES);
		io.write(self.m.slice(I_OUT_BUF, n));
	}

	fn write_cmp_data(&mut self, io: &mut dyn Io) {
		let mut phase = 0;
		let mut ended = false;
		self.set_out_buf(0, self.get(I_MODE));
		let mut pos = self.get(I_DICT_SIZE) + MAX_REP;
		self.set_out_buf(1, self.get(I_DICT_BITS));
		self.set(I_OUT_BYTES, 2);
		self.m.fill(I_OUT_BUF + 2, 0x800, 0);
		self.set(I_OUT_BITS, 0);
		loop {
			let mut remaining = 0x1000u32;
			let mut read = 0u32;
			loop {
				let start = I_WINDOW + self.get(I_DICT_SIZE) + read + MAX_REP;
				let got = io.read(self.m.slice_mut(start, remaining));
				if got == 0 {
					if read == 0 && phase == 0 {
						return self.output_end(io);
					}
					ended = true;
					break;
				}
				read += got;
				remaining -= got;
				if remaining == 0 {
					break;
				}
			}
			let dict = self.get(I_DICT_SIZE);
			let end = read + dict + if ended { MAX_REP } else { 0 };
			if phase == 0 {
				self.sort_buffer(pos, end + 1);
				phase = if dict == 0x1000 { 1 } else { 2 };
			} else if phase == 1 {
				self.sort_buffer(pos - dict + MAX_REP, end + 1);
				phase += 1;
			} else {
				self.sort_buffer(pos - dict, end + 1);
			}
			while end > pos {
				let mut len = self.find_rep(pos);
				let mut literal = len == 0;
				while !literal {
					// At this distance two literals use fewer bits.
					if len == 2 && self.get(I_DISTANCE) >= 0x100 {
						literal = true;
						break;
					}
					if ended && pos + len > end {
						len = end - pos;
						literal = len < 2 || (len == 2 && self.get(I_DISTANCE) >= 0x100);
						break;
					}
					if len >= 8 || pos + 1 >= end {
						break;
					}
					let distance = self.get(I_DISTANCE);
					let saved_len = len;
					len = self.find_rep(pos + 1);
					if saved_len >= len || (saved_len + 1 >= len && distance <= 0x80) {
						len = saved_len;
						self.set(I_DISTANCE, distance);
						break;
					}
					let byte = self.window(pos);
					self.output_code(io, byte);
					pos += 1;
					literal = len == 0;
				}
				if literal {
					let byte = self.window(pos);
					self.output_code(io, byte);
					pos += 1;
					continue;
				}
				self.output_code(io, len + LENGTH_CODE_BASE);
				let short = len == 2;
				let bits = if short { 2 } else { self.get(I_DICT_BITS) };
				let high = shr(self.get(I_DISTANCE), bits);
				let (dist_bits, dist_code) = (
					self.m.u8(I_DIST_BITS + high),
					self.m.u8(I_DIST_CODES + high),
				);
				self.output_bits(io, dist_bits, dist_code);
				let mask = if short { 3 } else { self.get(I_DICT_MASK) };
				pos += len;
				let distance = self.get(I_DISTANCE);
				self.output_bits(io, bits, mask & distance);
			}
			if ended {
				break;
			}
			pos -= 0x1000;
			let keep = self.get(I_DICT_SIZE) + MAX_REP;
			self.m.copy(I_WINDOW, I_WINDOW + 0x1000, keep);
		}
		self.output_end(io);
	}
}

/// implode(read, write, work, param, &mode, &dict_size): the data that `io`
/// reads, compressed, to `io`'s writes.
pub fn implode(io: &mut dyn Io, work: &mut ImplodeWork, mode: u32, dict_size: u32) -> u32 {
	let w = work;
	w.set(I_DICT_SIZE, dict_size);
	w.set(I_MODE, mode);
	w.set(I_DICT_BITS, 4);
	w.set(I_DICT_MASK, 0xf);
	match dict_size {
		0x1000 => {
			w.set(I_DICT_BITS, 6);
			w.set(I_DICT_MASK, 0x3f);
		}
		0x800 => {
			w.set(I_DICT_BITS, 5);
			w.set(I_DICT_MASK, 0x1f);
		}
		0x400 => {}
		_ => return INVALID_DICTSIZE,
	}
	let mut i = 0u32;
	match mode {
		BINARY => {
			while i < 0x100 {
				w.m.set_u8(I_CODE_BITS + i, 9);
				w.m.set_u16(I_CODES + 2 * i, 2 * i);
				i += 1;
			}
		}
		ASCII => {
			while i < 0x100 {
				w.m.set_u8(
					I_CODE_BITS + i,
					u32::from(implode_ascii_bits[i as usize]) + 1,
				);
				w.m.set_u16(
					I_CODES + 2 * i,
					2 * u32::from(implode_ascii_codes[i as usize]),
				);
				i += 1;
			}
		}
		_ => return INVALID_MODE,
	}
	// A 1 bit introduces the group's length code and then the offset.
	for k in 0..16 {
		let extra = u32::from(implode_ex_len_bits[k]);
		let bits = u32::from(implode_len_bits[k]) + 1;
		let code = u32::from(implode_len_codes[k]);
		for offset in 0..shl(1, extra) {
			w.m.set_u8(I_CODE_BITS + i, extra + bits);
			w.m.set_u16(I_CODES + 2 * i, shl(offset, bits & 0xff) | code << 1 | 1);
			i += 1;
		}
	}
	w.m.slice_mut(I_DIST_CODES, 0x40)
		.copy_from_slice(&implode_dist_codes);
	w.m.slice_mut(I_DIST_BITS, 0x40)
		.copy_from_slice(&implode_dist_bits);
	w.write_cmp_data(io);
	OK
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

	pub fn bytes(&self) -> &[u8] {
		&self.m.bytes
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
		let literal;
		if low == 0 {
			if self.waste_bits(io, 8) {
				return DECODE_ERROR;
			}
			literal = self.m.u8(E_ASCII_CODES_8 + (self.get(E_BIT_BUF) & 0xff));
		} else {
			let code = self.m.u8(E_ASCII_CODES + low);
			if code == 0xff {
				if low & 0x3f != 0 {
					if self.waste_bits(io, 4) {
						return DECODE_ERROR;
					}
					literal = self.m.u8(E_ASCII_CODES_4 + (self.get(E_BIT_BUF) & 0xff));
				} else {
					if self.waste_bits(io, 6) {
						return DECODE_ERROR;
					}
					literal = self.m.u8(E_ASCII_CODES_6 + (self.get(E_BIT_BUF) & 0x7f));
				}
			} else {
				literal = code;
			}
		}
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
		let low_bits = if length == 2 {
			2
		} else {
			self.get(E_DICT_BITS)
		};
		let mask = if length == 2 {
			3
		} else {
			self.get(E_DICT_MASK)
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
		let mut literal;
		loop {
			literal = self.decode_lit(io);
			if literal >= END_OF_DATA {
				break;
			}
			if literal < 0x100 {
				let pos = self.get(E_OUT_POS);
				self.m.set_u8(E_OUT_BUF + pos, literal);
				self.set(E_OUT_POS, pos + 1);
			} else {
				let length = literal - LENGTH_CODE_BASE;
				let distance = self.decode_dist(io, length);
				if distance == 0 {
					literal = DECODE_ERROR;
					break;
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
		}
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
		for i in (0..bits.len()).rev() {
			self.fill_decode_table(
				table,
				u32::from(codes[i]),
				0x100,
				u32::from(bits[i]),
				i as u32,
			);
		}
	}

	fn gen_asc_tabs(&mut self) {
		for ch in (0..0x100u32).rev() {
			let mut bits = self.m.u8(E_ASCII_BITS + ch);
			let code = u32::from(explode_ascii_codes[ch as usize]);
			if bits <= 8 {
				self.fill_decode_table(E_ASCII_CODES, code, 0x100, bits, ch);
			} else if code & 0xff == 0 {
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
				.copy_from_slice(&explode_ascii_bits);
			w.gen_asc_tabs();
		}
		_ => return INVALID_MODE,
	}
	w.m.slice_mut(E_LEN_BITS, 0x10)
		.copy_from_slice(&explode_len_bits);
	w.gen_decode_tabs(E_LENGTH_CODES, &explode_len_bits, &explode_len_codes);
	w.m.slice_mut(E_EX_LEN_BITS, 0x10)
		.copy_from_slice(&explode_ex_len_bits);
	for (k, base) in explode_len_base.iter().enumerate() {
		w.m.set_u16(E_LEN_BASE + 2 * k as u32, u32::from(*base));
	}
	w.m.slice_mut(E_DIST_BITS, 0x40)
		.copy_from_slice(&explode_dist_bits);
	w.gen_decode_tabs(E_DIST_POS_CODES, &explode_dist_bits, &explode_dist_codes);
	if w.expand(io) == DECODE_ERROR {
		ABORTED
	} else {
		OK
	}
}

#[cfg(test)]
mod tests;
