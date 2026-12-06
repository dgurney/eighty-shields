use super::super::bits::tests::BitWriter;
use super::*;

// Builds a plane's bits with every tree left as tree 0, whose symbols are
// their own 4-bit codes.
pub(crate) struct PlaneWriter {
	pub bits: BitWriter,
	width: usize,
}

// What one row's refill writes for a bundle: nothing (`Skip`, for a
// bundle that still has values or is finished), a zero count (`Finish`),
// `count` copies of one value (`Same`), or a list of values.
pub(crate) enum Fill<'a> {
	Finish,
	Skip,
	Same(i16, usize),
	Values(&'a [i16]),
}

impl PlaneWriter {
	pub fn new(width: usize) -> Self {
		let mut bits = BitWriter::default();
		for _ in 0..23 {
			bits.put(4, 0);
		}
		Self { bits, width }
	}

	fn count(&mut self, kind: Kind, count: usize) {
		let width = Bundle::new(kind, self.width).length_width;
		self.bits.put(width, count as u32);
	}

	// One row's refill of the nine bundles, in their order.
	pub fn row(&mut self, fills: [Fill<'_>; 9]) -> &mut Self {
		for (kind, fill) in KINDS.into_iter().zip(fills) {
			let values: Vec<i16> = match fill {
				Fill::Skip => continue,
				Fill::Finish => {
					self.count(kind, 0);
					continue;
				}
				Fill::Same(value, count)
					if !matches!(kind, Kind::Patterns | Kind::IntraDc | Kind::InterDc) =>
				{
					self.count(kind, count);
					self.same(kind, value);
					continue;
				}
				Fill::Same(value, count) => vec![value; count],
				Fill::Values(values) => values.to_vec(),
			};
			self.count(kind, values.len());
			let bits = &mut self.bits;
			match kind {
				Kind::BlockTypes | Kind::SubBlockTypes | Kind::Runs => {
					bits.bit(false);
					for &value in &values {
						bits.put(4, value as u32);
					}
				}
				Kind::Colours => {
					bits.bit(false);
					for &value in &values {
						bits.put(4, value as u32 >> 4).put(4, value as u32 & 15);
					}
				}
				Kind::Patterns => {
					for &value in &values {
						bits.put(4, value as u32 & 15).put(4, value as u32 >> 4);
					}
				}
				Kind::XMotion | Kind::YMotion => {
					bits.bit(false);
					for &value in &values {
						put_signed(bits, 4, value);
					}
				}
				Kind::IntraDc | Kind::InterDc => {
					if matches!(kind, Kind::IntraDc) {
						bits.put(11, values[0] as u32);
					} else {
						put_signed(bits, 10, values[0]);
					}
					let mut last = values[0];
					for group in values[1..].chunks(8) {
						bits.put(4, 15);
						for &value in group {
							put_signed(bits, 15, value.wrapping_sub(last));
							last = value;
						}
					}
				}
			}
		}
		self
	}

	fn same(&mut self, kind: Kind, value: i16) {
		let bits = &mut self.bits;
		bits.bit(true);
		match kind {
			Kind::Colours => {
				bits.put(4, value as u32 >> 4).put(4, value as u32 & 15);
			}
			Kind::XMotion | Kind::YMotion => put_signed(bits, 4, value),
			_ => {
				bits.put(4, value as u32);
			}
		}
	}

	pub fn bytes(&mut self) -> Vec<u8> {
		self.bits.align32();
		self.bits.bytes.clone()
	}
}

fn put_signed(bits: &mut BitWriter, width: u32, value: i16) {
	bits.put(width, u32::from(value.unsigned_abs()));
	if value != 0 {
		bits.bit(value < 0);
	}
}

fn buffers(width: usize, height: usize, previous: u8) -> Buffers {
	let mut buffers = Buffers::new((width, height), 0).unwrap();
	buffers.previous.fill(previous);
	buffers
}

fn finish_except<'a, const N: usize>(fills: [(Kind, Fill<'a>); N]) -> [Fill<'a>; 9] {
	let mut all = std::array::from_fn(|_| Fill::Finish);
	for (kind, fill) in fills {
		all[kind as usize] = fill;
	}
	all
}

fn decode(writer: &mut PlaneWriter, buffers: &mut Buffers) -> Result<usize> {
	decode_plane(&writer.bytes(), buffers, false)
}

#[test]
fn fill_raw_and_pattern_blocks() {
	let mut plane = buffers(24, 8, 0);
	let raw: Vec<i16> = (0..64).collect();
	let mut colours = vec![200];
	colours.extend(&raw);
	colours.extend([10, 20]);
	let mut writer = PlaneWriter::new(24);
	writer.row(finish_except([
		(Kind::BlockTypes, Fill::Values(&[6, 9, 8])),
		(Kind::Colours, Fill::Values(&colours)),
		(
			Kind::Patterns,
			Fill::Values(&[0x01, 0x80, 0xff, 0, 0x0f, 0xf0, 0x55, 0xaa]),
		),
	]));
	let used = decode(&mut writer, &mut plane).unwrap();
	assert_eq!(used, writer.bits.bytes.len());
	for row in 0..8 {
		let pixels = &plane.current[row * 24..][..24];
		assert!(pixels[..8].iter().all(|&p| p == 200));
		assert_eq!(
			&pixels[8..16],
			&(row as u8 * 8..row as u8 * 8 + 8).collect::<Vec<_>>()[..]
		);
	}
	let pattern_row = |row: usize| &plane.current[row * 24 + 16..][..8];
	assert_eq!(pattern_row(0), [20, 10, 10, 10, 10, 10, 10, 10]);
	assert_eq!(pattern_row(1), [10, 10, 10, 10, 10, 10, 10, 20]);
	assert_eq!(pattern_row(2), [20; 8]);
	assert_eq!(pattern_row(3), [10; 8]);
	assert_eq!(pattern_row(4), [20, 20, 20, 20, 10, 10, 10, 10]);
	assert_eq!(pattern_row(6), [20, 10, 20, 10, 20, 10, 20, 10]);
}

#[test]
fn skip_and_motion_blocks_copy_the_previous_frame() {
	let mut plane = buffers(16, 16, 0);
	for (i, pixel) in plane.previous.iter_mut().enumerate() {
		*pixel = i as u8;
	}
	let mut writer = PlaneWriter::new(16);
	// Row 0: a skip, then motion from (0, 8). Row 1: motion from (0, 0),
	// then a skip.
	writer.row(finish_except([
		(Kind::BlockTypes, Fill::Values(&[0, 2, 2, 0])),
		(Kind::XMotion, Fill::Values(&[-8, 0])),
		(Kind::YMotion, Fill::Values(&[8, -8])),
	]));
	// The type and motion bundles still hold values for row 1.
	writer.row(std::array::from_fn(|_| Fill::Skip));
	decode(&mut writer, &mut plane).unwrap();
	let at = |x: usize, y: usize| plane.current[y * 16 + x];
	let previous = |x: usize, y: usize| (y * 16 + x) as u8;
	for y in 0..8 {
		for x in 0..8 {
			assert_eq!(at(x, y), previous(x, y));
			assert_eq!(at(x + 8, y), previous(x, y + 8));
			assert_eq!(at(x, y + 8), previous(x, y));
			assert_eq!(at(x + 8, y + 8), previous(x + 8, y + 8));
		}
	}
}

#[test]
fn rejects_motion_from_outside_the_plane() {
	for (dx, dy) in [(8, 0), (0, -1), (-9, 0), (0, 1)] {
		let mut plane = buffers(16, 8, 0);
		let mut writer = PlaneWriter::new(16);
		writer.row(finish_except([
			(Kind::BlockTypes, Fill::Values(&[0, 2])),
			(Kind::XMotion, Fill::Values(&[dx])),
			(Kind::YMotion, Fill::Values(&[dy])),
		]));
		assert!(decode(&mut writer, &mut plane).is_err(), "({dx}, {dy})");
	}
}

#[test]
fn run_fill_follows_its_pattern() {
	let mut plane = buffers(8, 8, 0);
	let mut writer = PlaneWriter::new(8);
	let singles: Vec<i16> = (100..116).collect();
	let mut colours = vec![1];
	colours.extend(&singles);
	colours.extend([2, 3, 4]);
	writer.row(finish_except([
		(Kind::BlockTypes, Fill::Values(&[3])),
		(Kind::Colours, Fill::Values(&colours)),
		(Kind::Runs, Fill::Values(&[15, 15, 15, 14])),
	]));
	// Run fill reads its pattern and mode bits from the plane's stream,
	// after the bundles.
	writer.bits.put(4, 5);
	writer.bits.bit(true).bit(false).bit(true).bit(true);
	decode(&mut writer, &mut plane).unwrap();
	let order = &RUN_PATTERNS[5];
	let mut expected = [0u8; 64];
	for (i, &position) in order.iter().enumerate() {
		expected[usize::from(position)] = match i {
			0..16 => 1,
			16..32 => 100 + (i - 16) as u8,
			32..48 => 2,
			48..63 => 3,
			_ => 4,
		};
	}
	assert_eq!(plane.current, expected);
}

#[test]
fn rejects_a_run_past_the_block() {
	let mut plane = buffers(8, 8, 0);
	let mut writer = PlaneWriter::new(8);
	writer.row(finish_except([
		(Kind::BlockTypes, Fill::Values(&[3])),
		(Kind::Colours, Fill::Values(&[1, 2, 3, 4, 5])),
		(Kind::Runs, Fill::Values(&[15, 15, 15, 7, 15])),
	]));
	writer.bits.put(4, 0);
	for _ in 0..5 {
		writer.bits.bit(true);
	}
	assert!(decode(&mut writer, &mut plane).is_err());
}

#[test]
fn scaled_blocks_draw_twice_the_size_and_skip_the_next_row() {
	let mut plane = buffers(16, 16, 0);
	let raw: Vec<i16> = (0..64).collect();
	let mut writer = PlaneWriter::new(16);
	writer.row(finish_except([
		(Kind::BlockTypes, Fill::Values(&[1, 1])),
		(Kind::SubBlockTypes, Fill::Values(&[9])),
		(Kind::Colours, Fill::Values(&raw)),
	]));
	let mut next = std::array::from_fn(|_| Fill::Skip);
	next[Kind::SubBlockTypes as usize] = Fill::Finish;
	next[Kind::Colours as usize] = Fill::Finish;
	writer.row(next);
	decode(&mut writer, &mut plane).unwrap();
	for y in 0..16 {
		for x in 0..16 {
			assert_eq!(plane.current[y * 16 + x], ((y / 2) * 8 + x / 2) as u8);
		}
	}
}

#[test]
fn rejects_scaled_blocks_that_do_not_fit_or_have_a_bad_sub_type() {
	for (width, height, sub) in [(16, 8, 6), (24, 16, 6), (16, 16, 2)] {
		let mut plane = buffers(width, height, 0);
		let mut writer = PlaneWriter::new(width);
		let types: &[i16] = if width == 24 { &[0, 0, 1] } else { &[1] };
		writer.row(finish_except([
			(Kind::BlockTypes, Fill::Values(types)),
			(Kind::SubBlockTypes, Fill::Values(&[sub])),
			(Kind::Colours, Fill::Values(&[9])),
			(Kind::XMotion, Fill::Values(&[0])),
			(Kind::YMotion, Fill::Values(&[0])),
		]));
		assert!(
			decode(&mut writer, &mut plane).is_err(),
			"{width}x{height} {sub}"
		);
	}
}

#[test]
fn intra_dct_block_of_a_dc_alone_is_flat() {
	let mut plane = buffers(8, 8, 0);
	let mut writer = PlaneWriter::new(8);
	writer.row(finish_except([
		(Kind::BlockTypes, Fill::Values(&[5])),
		(Kind::IntraDc, Fill::Values(&[1000])),
	]));
	// No AC coefficients, quantiser 3.
	writer.bits.put(4, 0).put(4, 3);
	decode(&mut writer, &mut plane).unwrap();
	let expected = ((((1000 * INTRA_QUANT[3][0]) >> 11) + 127) >> 8) as u8;
	assert!(plane.current.iter().all(|&p| p == expected));
}

#[test]
fn rejects_block_types_above_nine_and_exhausted_bundles() {
	let mut plane = buffers(8, 8, 0);
	let mut writer = PlaneWriter::new(8);
	writer.row(finish_except([(Kind::BlockTypes, Fill::Values(&[10]))]));
	assert!(decode(&mut writer, &mut plane).is_err());

	let mut writer = PlaneWriter::new(8);
	writer.row(finish_except([(Kind::BlockTypes, Fill::Values(&[6]))]));
	assert!(decode(&mut writer, &mut plane).is_err());
}

// A packet of one fill colour per plane, in the stored order.
pub(crate) fn fill_packet(
	revision: u8,
	(width, height): (usize, usize),
	colours: [i16; 3],
) -> Vec<u8> {
	let chroma = (
		width.div_ceil(2).next_multiple_of(8),
		height.div_ceil(2).next_multiple_of(8),
	);
	let plane = |(width, height): (usize, usize), colour: i16| {
		let blocks = (width / 8) * (height / 8);
		let mut writer = PlaneWriter::new(width);
		writer.row(finish_except([
			(Kind::BlockTypes, Fill::Same(6, blocks)),
			(Kind::Colours, Fill::Same(colour, blocks)),
		]));
		for _ in 1..height / 8 {
			writer.row(std::array::from_fn(|_| Fill::Skip));
		}
		writer.bytes()
	};
	let luma = plane(
		(width.next_multiple_of(8), height.next_multiple_of(8)),
		colours[0],
	);
	let mut packet = Vec::new();
	if revision == b'i' {
		packet.extend((luma.len() as u32 + 4).to_le_bytes());
	}
	packet.extend(luma);
	packet.extend(plane(chroma, colours[1]));
	packet.extend(plane(chroma, colours[2]));
	packet
}

fn assert_planes(decoder: &VideoDecoder, [y, u, v]: [u8; 3]) {
	for (plane, value) in [(decoder.y(), y), (decoder.u(), u), (decoder.v(), v)] {
		for row in 0..plane.height {
			assert!(
				plane.row(row).iter().all(|&p| p == value),
				"{:?} {value}",
				plane.row(row)
			);
		}
	}
}

#[test]
fn decodes_whole_packets_in_each_chroma_order() {
	let mut decoder = VideoDecoder::new(20, 12, b'i', 0).unwrap();
	assert_eq!((decoder.y().width, decoder.y().height), (20, 12));
	assert_eq!((decoder.u().width, decoder.u().height), (10, 6));
	decoder
		.decode(&fill_packet(b'i', (20, 12), [50, 60, 70]))
		.unwrap();
	// Revision i stores V before U.
	assert_planes(&decoder, [50, 70, 60]);

	let mut decoder = VideoDecoder::new(20, 12, b'g', 0).unwrap();
	// Old colours: 0x10 is stored for 0x90, 0x85 for 0x7b.
	decoder
		.decode(&fill_packet(b'g', (20, 12), [0x10, 0x85, 0x01]))
		.unwrap();
	assert_planes(&decoder, [0x90, 0x7b, 0x81]);
}

#[test]
fn a_broken_frame_keeps_the_last_picture() {
	let mut decoder = VideoDecoder::new(16, 16, b'i', 0).unwrap();
	let good = fill_packet(b'i', (16, 16), [50, 60, 70]);
	decoder.decode(&good).unwrap();
	assert!(decoder.decode(&good[..good.len() - 4]).is_err());
	assert_planes(&decoder, [50, 70, 60]);
	assert!(decoder.decode(&[]).is_err());
	assert!(decoder.decode(&[3, 0, 0, 0]).is_err());
	assert!(decoder.decode(&[0xff, 0, 0, 0, 0]).is_err());
	assert_planes(&decoder, [50, 70, 60]);
	decoder
		.decode(&fill_packet(b'i', (16, 16), [1, 2, 3]))
		.unwrap();
	assert_planes(&decoder, [1, 3, 2]);
}

#[test]
fn skips_alpha_and_fills_grayscale_chroma() {
	let mut decoder = VideoDecoder::new(16, 16, b'i', ALPHA_FLAG | GRAYSCALE_FLAG).unwrap();
	assert_planes(&decoder, [0, 128, 128]);
	let full = fill_packet(b'i', (16, 16), [50, 60, 70]);
	let luma_size = u32::from_le_bytes(full[..4].try_into().unwrap()) as usize;
	let mut packet = Vec::new();
	packet.extend(12u32.to_le_bytes());
	packet.extend([0xee; 8]);
	packet.extend(&full[..luma_size]);
	decoder.decode(&packet).unwrap();
	assert_planes(&decoder, [50, 128, 128]);
}

pub(crate) const MIXED_SIZE: (u32, u32) = (32, 16);

// A revision i packet of MIXED_SIZE with a block of most types: scaled
// DCT, motion with residue, inter DCT, run fill, pattern, raw, and motion.
pub(crate) fn mixed_packet() -> Vec<u8> {
	let mut luma = PlaneWriter::new(32);
	luma.row([
		Fill::Values(&[1, 4, 7, 1, 3, 8]),
		Fill::Values(&[5]),
		Fill::Values(&[10, 20, 30, 40, 50, 60]),
		Fill::Values(&[0x0f; 8]),
		Fill::Values(&[0, -8]),
		Fill::Values(&[0, 8]),
		Fill::Values(&[500]),
		Fill::Values(&[-30]),
		Fill::Values(&[15; 4]),
	]);
	let bits = &mut luma.bits;
	// Scaled intra DCT: AC width 2, index 1 set to 2 at width 1; quantiser 5.
	bits.put(4, 2);
	bits.put(3, 0).bit(true).put(1, 0).bit(false).put(2, 0);
	bits.put(5, 0);
	bits.put(4, 5);
	// Motion with residue: 11 events allowed, top shift 2. Index 4's group
	// sets 4, 6, 7 and defers 5; the next pass refines 4 and sets 5; the
	// last pass reads only zeros.
	bits.put(7, 10).put(3, 2);
	bits.bit(true);
	bits.bit(false)
		.bit(false)
		.bit(true)
		.bit(false)
		.bit(true)
		.bit(false)
		.bit(false);
	bits.bit(false).put(3, 0);
	bits.bit(true).put(2, 0);
	bits.bit(true).bit(false);
	bits.put(4, 0);
	bits.put(4, 0).put(4, 0);
	// Inter DCT: no AC coefficients, quantiser 3.
	bits.put(4, 0).put(4, 3);
	let mut next = std::array::from_fn(|_| Fill::Skip);
	for kind in [
		Kind::SubBlockTypes,
		Kind::XMotion,
		Kind::YMotion,
		Kind::IntraDc,
		Kind::InterDc,
	] {
		next[kind as usize] = Fill::Finish;
	}
	luma.row(next);
	// Run fill with pattern 7: four runs of 16, each of one colour.
	luma.bits.put(4, 7).put(4, 0b1111);
	let luma = luma.bytes();

	let raw: Vec<i16> = (0..64).map(|i| i * 3).collect();
	let chroma = |colours: &[i16]| {
		let mut writer = PlaneWriter::new(16);
		writer.row(finish_except([
			(Kind::BlockTypes, Fill::Values(&[9, 2])),
			(Kind::Colours, Fill::Values(colours)),
			(Kind::XMotion, Fill::Values(&[-8])),
			(Kind::YMotion, Fill::Values(&[0])),
		]));
		writer.bytes()
	};
	let chroma = chroma(&raw);
	let mut packet = Vec::new();
	packet.extend((luma.len() as u32 + 4).to_le_bytes());
	packet.extend(luma);
	packet.extend(&chroma);
	packet.extend(&chroma);
	packet
}

#[test]
fn decodes_a_packet_of_mixed_blocks() {
	let mut decoder = VideoDecoder::new(MIXED_SIZE.0, MIXED_SIZE.1, b'i', 0).unwrap();
	decoder.decode(&mixed_packet()).unwrap();
	let y = decoder.y();
	// The pattern block: 0x0f puts the second colour on the left half.
	assert_eq!(y.row(8)[24..], [60, 60, 60, 60, 50, 50, 50, 50]);
	// The chroma planes' raw blocks, and the motion copy of the previous
	// (blank) frame.
	assert_eq!(decoder.u().row(1)[..8], [24, 27, 30, 33, 36, 39, 42, 45]);
	assert_eq!(decoder.v().row(1)[8..], [0; 8]);
}
