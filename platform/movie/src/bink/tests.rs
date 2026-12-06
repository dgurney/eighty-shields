// Corrupt input must give errors, never a panic.
use std::io::Cursor;

use super::bits::tests::BitWriter;
use super::*;

// A fixed-seed xorshift, so a failure reproduces.
struct Rng(u64);

impl Rng {
	fn next(&mut self) -> u64 {
		self.0 ^= self.0 << 13;
		self.0 ^= self.0 >> 7;
		self.0 ^= self.0 << 17;
		self.0
	}

	fn below(&mut self, n: usize) -> usize {
		(self.next() % n.max(1) as u64) as usize
	}
}

// Flips a few bits, overwrites a few bytes, and sometimes truncates.
fn corrupt(rng: &mut Rng, data: &[u8]) -> Vec<u8> {
	let mut data = data.to_vec();
	for _ in 0..1 + rng.below(4) {
		if data.is_empty() {
			break;
		}
		let at = rng.below(data.len());
		if rng.below(2) == 0 {
			data[at] ^= 1 << rng.below(8);
		} else {
			data[at] = rng.next() as u8;
		}
	}
	if rng.below(4) == 0 {
		data.truncate(rng.below(data.len() + 1));
	}
	data
}

#[test]
fn corrupt_video_packets_fail_cleanly() {
	let mut rng = Rng(0x9e37_79b9_7f4a_7c15);
	let packets = [
		video::tests::fill_packet(b'i', (40, 24), [1, 2, 3]),
		video::tests::fill_packet(b'h', (16, 16), [200, 100, 50]),
		video::tests::mixed_packet(),
	];
	for iteration in 0..3000 {
		let (revision, size, packet) = match iteration % 3 {
			0 => (b'i', (40, 24), &packets[0]),
			1 => (b'h', (16, 16), &packets[1]),
			_ => (b'i', video::tests::MIXED_SIZE, &packets[2]),
		};
		let mut decoder = VideoDecoder::new(size.0, size.1, revision, 0).unwrap();
		decoder.decode(packet).unwrap();
		let _ = decoder.decode(&corrupt(&mut rng, packet));
		let _ = decoder.decode(packet);
	}
}

#[test]
fn corrupt_audio_packets_fail_cleanly() {
	let mut rng = Rng(0x2545_f491_4f6c_dd1d);
	let mut writer = BitWriter::default();
	for mantissa in [1, 1000, 77] {
		audio::tests::put_flat_block(&mut writer, mantissa);
	}
	let payload = writer.bytes;
	for iteration in 0..3000 {
		let (dct, channels) = [(true, 2), (false, 2), (true, 1)][iteration % 3];
		let mut decoder = AudioDecoder::new(44100, channels, dct).unwrap();
		let mut out = Vec::new();
		let payload = corrupt(&mut rng, &payload);
		let decoded_bytes = [7680 * 3, rng.next() as u32, 0, 1][rng.below(4)];
		let _ = decoder.decode(
			AudioPacket {
				decoded_bytes,
				payload: &payload,
			},
			&mut out,
		);
		assert!(out.len() <= 3 * 3840);
	}
}

#[test]
fn corrupt_files_fail_cleanly() {
	let mut rng = Rng(0x0123_4567_89ab_cdef);
	let mut frames = Vec::new();
	for colour in [10, 20, 30] {
		let mut writer = BitWriter::default();
		audio::tests::put_flat_block(&mut writer, colour as u32);
		let video = video::tests::fill_packet(b'i', (16, 16), [colour, colour, colour]);
		frames.push(container::tests::frame(Some((7680, &writer.bytes)), &video));
	}
	let file = container::tests::build(b"BIKi", (16, 16), &[0x7000_ac44], &frames);
	for _ in 0..3000 {
		let data = corrupt(&mut rng, &file);
		let Ok(mut reader) = Reader::open(Cursor::new(data)) else {
			continue;
		};
		let header = reader.header();
		let Ok(mut video) = VideoDecoder::new(
			header.width,
			header.height,
			header.revision,
			header.video_flags,
		) else {
			continue;
		};
		let mut audio = header
			.tracks
			.first()
			.filter(|track| track.playable())
			.and_then(|track| AudioDecoder::new(track.rate(), track.channels(), track.dct()).ok());
		let mut out = Vec::new();
		for number in 0..header.frames.min(8) {
			let Ok(frame) = reader.read_frame(number) else {
				break;
			};
			let Ok((packet, data)) = frame.split(0) else {
				continue;
			};
			if let (Some(audio), Some(packet)) = (&mut audio, packet) {
				let _ = audio.decode(packet, &mut out);
			}
			let _ = video.decode(data);
		}
	}
}
