// Decodes the game's movies when CIV3_DIR names an install. The pictures'
// hash is the CRC-32 of every frame's visible Y, U, and V planes in order,
// the same bytes as ffmpeg's yuv420p output, which the decoder matched when
// it was recorded; the sample counts are the decoded sizes the packets give.
use std::fs::File;
use std::path::PathBuf;

use civ3_movie::bink::{AudioDecoder, Reader, VideoDecoder};

fn install() -> Option<PathBuf> {
	std::env::var_os("CIV3_DIR")
		.map(PathBuf::from)
		.filter(|path| path.is_dir())
}

struct Decoded {
	frames: u32,
	pictures: u32,
	samples: usize,
}

fn decode(path: &PathBuf) -> Decoded {
	let mut reader = Reader::open(File::open(path).unwrap()).unwrap();
	let header = reader.header();
	let frames = header.frames;
	let mut video = VideoDecoder::new(
		header.width,
		header.height,
		header.revision,
		header.video_flags,
	)
	.unwrap();
	let track = header.tracks[0];
	let mut audio = AudioDecoder::new(track.rate(), track.channels(), track.dct()).unwrap();
	let mut hash = crc32fast::Hasher::new();
	let mut out = Vec::new();
	for number in 0..frames {
		let frame = reader.read_frame(number).unwrap();
		let (packet, data) = frame.split(0).unwrap();
		if let Some(packet) = packet {
			audio.decode(packet, &mut out).unwrap();
		}
		video.decode(data).unwrap();
		for plane in [video.y(), video.u(), video.v()] {
			for row in 0..plane.height {
				hash.update(plane.row(row));
			}
		}
	}
	Decoded {
		frames,
		pictures: hash.finalize(),
		samples: out.len(),
	}
}

#[test]
fn decodes_every_movie_as_recorded() {
	let Some(root) = install() else {
		return;
	};
	// The other five movies in the install are copies of CivComplete.bik.
	for (path, frames, pictures, samples) in [
		("Art/Movies/security_briefing.bik", 316, 0xc9a44c48, 929970),
		("Art/Movies/race.bik", 2541, 0x09afe29e, 7470540),
		("Art/Movies/CivComplete.bik", 2824, 0x686e751d, 8310872),
		(
			"Conquests/Art/Movies/victory_movie.bik",
			1067,
			0x0fe2aaec,
			3136980,
		),
		("intro.bik", 2824, 0xc8188659, 8310872),
	] {
		let decoded = decode(&root.join(path));
		assert_eq!(
			(decoded.frames, decoded.pictures, decoded.samples),
			(frames, pictures, samples),
			"{path}: pictures {:#010x}",
			decoded.pictures
		);
	}
}

#[test]
fn corrupt_movie_frames_fail_cleanly() {
	let Some(root) = install() else {
		return;
	};
	let mut reader = Reader::open(File::open(root.join("Art/Movies/race.bik")).unwrap()).unwrap();
	let header = reader.header();
	let mut video = VideoDecoder::new(
		header.width,
		header.height,
		header.revision,
		header.video_flags,
	)
	.unwrap();
	let track = header.tracks[0];
	let mut audio = AudioDecoder::new(track.rate(), track.channels(), track.dct()).unwrap();
	let mut seed = 0x5851_f42d_4c95_7f2du64;
	let mut random = move || {
		seed ^= seed << 13;
		seed ^= seed >> 7;
		seed ^= seed << 17;
		seed
	};
	let mut out = Vec::new();
	for number in 0..40 {
		let frame = reader.read_frame(number).unwrap();
		let (packet, data) = frame.split(0).unwrap();
		if let Some(packet) = packet {
			for _ in 0..20 {
				let mut payload = packet.payload.to_vec();
				let at = random() as usize % payload.len().max(1);
				if let Some(byte) = payload.get_mut(at) {
					*byte ^= 1 << (random() % 8);
				}
				payload.truncate(payload.len() - random() as usize % 3 * at / 2);
				let mut copy = packet;
				copy.payload = &payload;
				let _ = audio.decode(copy, &mut out);
			}
		}
		// Each frame is decoded corrupt several ways, then intact, so later
		// frames still have a sensible previous picture to refer to.
		for _ in 0..20 {
			let mut data = data.to_vec();
			for _ in 0..1 + random() % 4 {
				let at = random() as usize % data.len().max(1);
				if let Some(byte) = data.get_mut(at) {
					*byte = random() as u8;
				}
			}
			if random() % 4 == 0 {
				data.truncate(random() as usize % (data.len() + 1));
			}
			let _ = video.decode(&data);
		}
		video.decode(data).unwrap();
	}
}
