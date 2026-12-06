// The Bink 1 file: a header, audio track tables, a frame index, and frames
// that each hold one packet per audio track followed by the video packet.
use std::io::{Read, Seek, SeekFrom};

use super::{Error, Result};

const HEADER_SIZE: u64 = 44;
const MAX_DIMENSION: u32 = 32767;
const MAX_TRACKS: u32 = 256;

const DCT_FLAG: u32 = 0x1000_0000;
const STEREO_FLAG: u32 = 0x2000_0000;
const RDFT_FLAG: u32 = 0x8000_0000;

#[derive(Clone, Copy, Debug)]
pub struct Track {
	pub rate_flags: u32,
	pub id: u32,
}

impl Track {
	pub fn rate(&self) -> u32 {
		self.rate_flags & 0xffff
	}

	pub fn channels(&self) -> u16 {
		if self.rate_flags & STEREO_FLAG != 0 {
			2
		} else {
			1
		}
	}

	// The RDFT flag wins over the DCT flag.
	pub fn dct(&self) -> bool {
		self.rate_flags & (DCT_FLAG | RDFT_FLAG) == DCT_FLAG
	}

	// Whether the track is Bink Audio at a usable rate.
	pub fn playable(&self) -> bool {
		self.rate_flags & (DCT_FLAG | RDFT_FLAG) != 0 && self.rate() != 0
	}
}

#[derive(Debug)]
pub struct Header {
	pub revision: u8,
	pub frames: u32,
	pub width: u32,
	pub height: u32,
	pub fps_num: u32,
	pub fps_den: u32,
	pub video_flags: u32,
	pub tracks: Vec<Track>,
}

pub struct Reader<R> {
	input: R,
	header: Header,
	// Frame n spans entries n and n + 1; bit 0 marks a keyframe.
	index: Vec<u32>,
	buffer: Vec<u8>,
}

fn invalid(message: &'static str) -> Error {
	Error::new(message)
}

fn words(bytes: &[u8]) -> impl Iterator<Item = u32> + '_ {
	bytes
		.as_chunks::<4>()
		.0
		.iter()
		.map(|&word| u32::from_le_bytes(word))
}

impl<R: Read + Seek> Reader<R> {
	pub fn open(mut input: R) -> Result<Self> {
		let file_size = input.seek(SeekFrom::End(0))?;
		input.seek(SeekFrom::Start(0))?;
		if file_size < HEADER_SIZE {
			return Err(invalid("file too short for a Bink header"));
		}
		let mut bytes = [0; HEADER_SIZE as usize];
		input.read_exact(&mut bytes)?;
		let mut fields = [0; 11];
		for (field, word) in fields.iter_mut().zip(words(&bytes)) {
			*field = word;
		}
		let [
			_,
			_,
			frames,
			_,
			frames_again,
			width,
			height,
			fps_num,
			fps_den,
			video_flags,
			tracks,
		] = fields;
		let revision = bytes[3];
		if &bytes[..3] != b"BIK" || !matches!(revision, b'f'..=b'i') {
			return Err(Error::new(format!(
				"not a supported Bink file (signature {})",
				bytes[..4].escape_ascii()
			)));
		}
		if frames == 0 {
			return Err(invalid("no frames"));
		}
		if frames != frames_again {
			return Err(invalid("the header's two frame counts differ"));
		}
		if !(1..=MAX_DIMENSION).contains(&width) || !(1..=MAX_DIMENSION).contains(&height) {
			return Err(invalid("bad picture size"));
		}
		if fps_num == 0 || fps_den == 0 {
			return Err(invalid("bad frame rate"));
		}
		if tracks > MAX_TRACKS {
			return Err(invalid("too many audio tracks"));
		}
		let tables_size = 12 * u64::from(tracks) + 4 * (u64::from(frames) + 1);
		let index_end = HEADER_SIZE + tables_size;
		if index_end > file_size {
			return Err(invalid("frame index past the end of the file"));
		}
		let mut tables = vec![0; tables_size as usize];
		input.read_exact(&mut tables)?;
		let track_count = tracks as usize;
		let (track_tables, index) = tables.split_at(12 * track_count);
		let rate_flags = words(&track_tables[4 * track_count..8 * track_count]);
		let ids = words(&track_tables[8 * track_count..]);
		let tracks = rate_flags
			.zip(ids)
			.map(|(rate_flags, id)| Track { rate_flags, id })
			.collect();
		let index: Vec<u32> = words(index).collect();

		let mut last = index_end;
		for &entry in &index {
			let offset = u64::from(entry & !1);
			if offset < last {
				return Err(invalid("frame offsets out of order"));
			}
			last = offset;
		}
		if last > file_size {
			return Err(invalid("frame past the end of the file"));
		}
		Ok(Self {
			input,
			header: Header {
				revision,
				frames,
				width,
				height,
				fps_num,
				fps_den,
				video_flags,
				tracks,
			},
			index,
			buffer: Vec::new(),
		})
	}

	pub fn header(&self) -> &Header {
		&self.header
	}

	// Frame `number` (from 0) of the file.
	pub fn read_frame(&mut self, number: u32) -> Result<Frame<'_>> {
		let number = number as usize;
		let (Some(&entry), Some(&end)) = (self.index.get(number), self.index.get(number + 1))
		else {
			return Err(invalid("no such frame"));
		};
		let start = entry & !1;
		// The index was checked to be in order when opened.
		let size = ((end & !1) - start) as usize;
		self.input.seek(SeekFrom::Start(u64::from(start)))?;
		self.buffer.resize(size, 0);
		self.input.read_exact(&mut self.buffer)?;
		Ok(Frame {
			keyframe: entry & 1 != 0,
			data: &self.buffer,
			tracks: self.header.tracks.len(),
		})
	}
}

pub struct Frame<'a> {
	pub keyframe: bool,
	data: &'a [u8],
	tracks: usize,
}

#[derive(Clone, Copy, Debug)]
pub struct AudioPacket<'a> {
	// The sound the packet decodes to, in bytes of 16-bit samples.
	pub decoded_bytes: u32,
	pub payload: &'a [u8],
}

impl<'a> Frame<'a> {
	// The packet of audio track `track` (by its place in the header), if
	// the frame has one, and the video packet.
	pub fn split(&self, track: usize) -> Result<(Option<AudioPacket<'a>>, &'a [u8])> {
		let mut rest = self.data;
		let mut packet = None;
		for number in 0..self.tracks {
			let (length, after) = rest
				.split_first_chunk::<4>()
				.ok_or_else(|| invalid("audio packet length missing"))?;
			let length = u32::from_le_bytes(*length) as usize;
			if length == 0 {
				rest = after;
				continue;
			}
			if length < 4 || length > after.len() {
				return Err(invalid("audio packet length out of range"));
			}
			let (record, after) = after.split_at(length);
			if number == track {
				let (decoded, payload) = record.split_at(4);
				packet = Some(AudioPacket {
					decoded_bytes: u32::from_le_bytes(decoded.try_into().unwrap()),
					payload,
				});
			}
			rest = after;
		}
		Ok((packet, rest))
	}
}

#[cfg(test)]
pub(crate) mod tests {
	use std::io::Cursor;

	use super::*;

	pub struct TestFrame {
		pub keyframe: bool,
		// Per track: none, or the decoded size and payload.
		pub audio: Vec<Option<(u32, Vec<u8>)>>,
		pub video: Vec<u8>,
	}

	pub fn frame(audio: Option<(u32, &[u8])>, video: &[u8]) -> TestFrame {
		TestFrame {
			keyframe: false,
			audio: vec![audio.map(|(decoded, payload)| (decoded, payload.to_vec()))],
			video: video.to_vec(),
		}
	}

	// A file of the given signature, picture size, and track rate words.
	pub fn build(
		signature: &[u8; 4],
		size: (u32, u32),
		tracks: &[u32],
		frames: &[TestFrame],
	) -> Vec<u8> {
		let count = frames.len() as u32;
		let header_size = 44 + 12 * tracks.len() + 4 * (frames.len() + 1);
		let mut data: Vec<u8> = signature.to_vec();
		for word in [
			0,
			count,
			0,
			count,
			size.0,
			size.1,
			30,
			1,
			0,
			tracks.len() as u32,
		] {
			data.extend(word.to_le_bytes());
		}
		for _ in tracks {
			data.extend(0u32.to_le_bytes());
		}
		for &rate_flags in tracks {
			data.extend(rate_flags.to_le_bytes());
		}
		for id in 0..tracks.len() as u32 {
			data.extend(id.to_le_bytes());
		}
		let mut body = Vec::new();
		let mut offsets = Vec::new();
		for frame in frames {
			offsets.push((header_size + body.len()) as u32 | u32::from(frame.keyframe));
			for audio in &frame.audio {
				match audio {
					None => body.extend(0u32.to_le_bytes()),
					Some((decoded, payload)) => {
						body.extend((payload.len() as u32 + 4).to_le_bytes());
						body.extend(decoded.to_le_bytes());
						body.extend(payload);
					}
				}
			}
			body.extend(&frame.video);
			// The index's bit 0 is the keyframe flag, so frames start on
			// even offsets.
			assert!(body.len() % 2 == 0, "odd frame size");
		}
		offsets.push((header_size + body.len()) as u32);
		for offset in offsets {
			data.extend(offset.to_le_bytes());
		}
		data.extend(body);
		let file_size = data.len() as u32 - 8;
		data[4..8].copy_from_slice(&file_size.to_le_bytes());
		data
	}

	fn sample() -> Vec<u8> {
		let mut first = frame(Some((8, &[1, 2, 3])), &[9, 9, 9]);
		first.keyframe = true;
		build(
			b"BIKi",
			(32, 16),
			&[0x7000_ac44],
			&[first, frame(None, &[7, 7]), frame(Some((2, &[])), &[])],
		)
	}

	fn open(data: Vec<u8>) -> Result<Reader<Cursor<Vec<u8>>>> {
		Reader::open(Cursor::new(data))
	}

	fn set_word(data: &mut [u8], at: usize, value: u32) {
		data[at..at + 4].copy_from_slice(&value.to_le_bytes());
	}

	#[test]
	fn reads_the_header_and_every_frame() {
		let mut reader = open(sample()).unwrap();
		let header = reader.header();
		assert_eq!(
			(header.revision, header.frames, header.width, header.height),
			(b'i', 3, 32, 16)
		);
		assert_eq!((header.fps_num, header.fps_den), (30, 1));
		let track = header.tracks[0];
		assert_eq!(
			(track.rate(), track.channels(), track.dct()),
			(44100, 2, true)
		);
		assert!(track.playable());

		let frame = reader.read_frame(0).unwrap();
		assert!(frame.keyframe);
		let (audio, video) = frame.split(0).unwrap();
		let audio = audio.unwrap();
		assert_eq!((audio.decoded_bytes, audio.payload), (8, &[1, 2, 3][..]));
		assert_eq!(video, [9, 9, 9]);

		let frame = reader.read_frame(1).unwrap();
		assert!(!frame.keyframe);
		let (audio, video) = frame.split(0).unwrap();
		assert!(audio.is_none());
		assert_eq!(video, [7, 7]);

		let (audio, video) = reader.read_frame(2).unwrap().split(0).unwrap();
		assert!(audio.unwrap().payload.is_empty());
		assert!(video.is_empty());
		assert!(reader.read_frame(3).is_err());
	}

	#[test]
	fn track_flags_choose_the_transform() {
		let track = |rate_flags| Track { rate_flags, id: 0 };
		assert!(!track(0xe000_ac44).dct());
		assert!(!track(0x9000_ac44).dct());
		assert!(track(0x1000_5622).dct());
		assert_eq!(track(0x1000_5622).channels(), 1);
		assert!(!track(0x6000_ac44).playable());
		assert!(!track(0x1000_0000).playable());
	}

	#[test]
	fn accepts_revisions_f_to_i_only() {
		for signature in [b"BIKf", b"BIKg", b"BIKh", b"BIKi"] {
			let mut data = sample();
			data[..4].copy_from_slice(signature);
			assert_eq!(open(data).unwrap().header().revision, signature[3]);
		}
		for signature in [
			b"BIKb", b"BIKd", b"BIKk", b"KB2a", b"KB2i", b"RIFF", b"bik\0",
		] {
			let mut data = sample();
			data[..4].copy_from_slice(signature);
			let error = open(data).err().unwrap().to_string();
			assert!(error.contains("signature"), "{error}");
		}
	}

	#[test]
	fn rejects_bad_header_fields() {
		// (word offset, value) pairs that each make the header invalid.
		for (at, value) in [
			(8, 0),
			(16, 2),
			(16, 4),
			(20, 0),
			(24, 0),
			(20, 32768),
			(24, 40000),
			(28, 0),
			(32, 0),
			(40, 257),
			(40, 2),
		] {
			let mut data = sample();
			set_word(&mut data, at, value);
			assert!(open(data).is_err(), "word {at} = {value}");
		}
		let mut data = sample();
		set_word(&mut data, 8, 0);
		set_word(&mut data, 16, 0);
		assert!(open(data).is_err());
		// More frames than the file can index.
		let mut data = sample();
		set_word(&mut data, 8, 0x4000_0000);
		set_word(&mut data, 16, 0x4000_0000);
		assert!(open(data).is_err());
	}

	#[test]
	fn rejects_bad_indices() {
		let index = 44 + 12;
		let sample = sample();
		let entry = |data: &[u8], n: usize| {
			u32::from_le_bytes(data[index + 4 * n..][..4].try_into().unwrap())
		};
		// The first frame overlapping the index, frames out of order, and
		// the last frame running past the end of the file.
		let mut data = sample.clone();
		set_word(&mut data, index, entry(&sample, 0) - 4);
		assert!(open(data).is_err());
		let mut data = sample.clone();
		set_word(&mut data, index + 4, entry(&sample, 2) + 2);
		assert!(open(data).is_err());
		let mut data = sample.clone();
		set_word(&mut data, index + 12, sample.len() as u32 + 2);
		assert!(open(data).is_err());
		// Bit 0 is the keyframe flag, not part of the offset.
		let mut data = sample.clone();
		set_word(&mut data, index + 12, sample.len() as u32 | 1);
		assert!(open(data).is_ok());
	}

	#[test]
	fn rejects_audio_packets_that_overrun_the_frame() {
		for (length, frame_size) in [(3, 8), (6, 8), (8, 10)] {
			let mut data = build(b"BIKi", (8, 8), &[0x7000_ac44], &[frame(None, &[])]);
			let start = data.len() - 4;
			data.truncate(start);
			data.extend((length as u32).to_le_bytes());
			data.resize(start + frame_size, 0);
			let end = data.len() as u32;
			set_word(&mut data, 44 + 12 + 4, end);
			let mut reader = open(data).unwrap();
			let frame = reader.read_frame(0).unwrap();
			assert!(frame.split(0).is_err(), "length {length}");
		}
		// A frame too short for a track's length field.
		let mut data = build(
			b"BIKi",
			(8, 8),
			&[0x7000_ac44, 0x7000_ac44],
			&[frame(None, &[])],
		);
		data.truncate(data.len() - 4);
		let end = data.len() as u32;
		set_word(&mut data, 44 + 24 + 4, end);
		let mut reader = open(data).unwrap();
		assert!(reader.read_frame(0).unwrap().split(0).is_err());
	}

	#[test]
	fn skips_other_tracks_by_their_length() {
		let mut frame = frame(Some((4, &[1])), &[5, 6]);
		frame.audio.insert(0, Some((100, vec![7, 7, 7])));
		frame.audio.push(None);
		let data = build(b"BIKi", (8, 8), &[0x7000_ac44; 3], &[frame]);
		let mut reader = open(data).unwrap();
		let frame = reader.read_frame(0).unwrap();
		let (audio, video) = frame.split(1).unwrap();
		assert_eq!(audio.unwrap().payload, [1]);
		assert_eq!(video, [5, 6]);
		assert_eq!(frame.split(0).unwrap().0.unwrap().decoded_bytes, 100);
		assert!(frame.split(2).unwrap().0.is_none());
	}

	#[test]
	fn every_truncation_fails_cleanly() {
		let data = sample();
		for len in 0..data.len() {
			let Ok(mut reader) = open(data[..len].to_vec()) else {
				continue;
			};
			for n in 0..reader.header().frames {
				if let Ok(frame) = reader.read_frame(n) {
					let _ = frame.split(0);
				}
			}
		}
	}
}
