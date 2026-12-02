use std::collections::HashMap;
use std::fs;
use std::io::{self, Cursor, Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Weak};

use symphonia::core::{
	audio::SampleBuffer,
	codecs::{CODEC_TYPE_MP3, Decoder as Codec},
	errors::Error,
	formats::{FormatOptions, FormatReader, SeekMode, SeekTo},
	io::{MediaSource, MediaSourceStream, MediaSourceStreamOptions},
	probe::Hint,
};

use crate::{GuestPath, Level, log, resolve_path, result};

pub(crate) struct Pcm {
	pub data: Vec<i16>,
	pub rate: u32,
	pub channels: usize,
	pub data_bytes: usize,
	pub unity_note: i32,
	pub loop_region: Option<std::ops::Range<usize>>,
}

impl Pcm {
	pub fn frames(&self) -> usize {
		self.data.len() / self.channels
	}

	pub fn length_ms(&self) -> u32 {
		(self.frames() as u64 * 1000 / u64::from(self.rate)) as u32
	}
}

#[derive(Clone)]
pub(crate) enum Source {
	Pcm(Arc<Pcm>),
	Mp3(Arc<[u8]>),
}

impl Source {
	pub fn open(self) -> Result<WaveData, u32> {
		match self {
			Self::Pcm(pcm) => Ok(WaveData::Pcm(pcm)),
			Self::Mp3(bytes) => Decoder::open(bytes, true)
				.map(|decoder| WaveData::Mp3(Box::new(decoder)))
				.map_err(|_| result::FILE_ERROR),
		}
	}
}

pub(crate) enum WaveData {
	Pcm(Arc<Pcm>),
	Mp3(Box<Decoder>),
}

#[derive(Default)]
pub(crate) struct WaveCache {
	wav: HashMap<PathBuf, Result<Weak<Pcm>, u32>>,
	mp3: HashMap<PathBuf, Weak<[u8]>>,
}

impl WaveCache {
	pub fn load(&mut self, guest: &GuestPath) -> Result<WaveData, u32> {
		self.source(guest, resolve_path(guest))?.open()
	}

	pub fn source(&mut self, guest: &GuestPath, host: Option<PathBuf>) -> Result<Source, u32> {
		let host = host.ok_or(result::FILE_ERROR)?;
		// FUN_10033aa0 tests for these two substrings anywhere in the guest path.
		if guest.windows(3).any(|s| s == b"mp3" || s == b"MP3") {
			if let Some(bytes) = self.mp3.get(&host).and_then(Weak::upgrade) {
				return Ok(Source::Mp3(bytes));
			}
			let bytes: Arc<[u8]> = read_file(&host)?.into();
			self.mp3.insert(host, Arc::downgrade(&bytes));
			Ok(Source::Mp3(bytes))
		} else {
			if let Some(cached) = self.wav.get(&host) {
				match cached {
					Ok(weak) => {
						if let Some(pcm) = weak.upgrade() {
							return Ok(Source::Pcm(pcm));
						}
					}
					Err(error) => return Err(*error),
				}
			}
			let pcm = read_file(&host).and_then(parse_wav).map(Arc::new);
			if let Err(error) = pcm {
				log(
					Level::Debug,
					format_args!(
						"sound: cannot load {} (error {error:#x})",
						String::from_utf8_lossy(guest)
					),
				);
			}
			self.wav.insert(
				host,
				pcm.as_ref().map(Arc::downgrade).map_err(|&error| error),
			);
			pcm.map(Source::Pcm)
		}
	}
}

pub(crate) fn read_file(path: &Path) -> Result<Vec<u8>, u32> {
	// Some kmap paths resolve to their unit directory (e.g. ArcherRun.amb).
	if !path.is_file() {
		return Err(result::FILE_ERROR);
	}
	fs::read(path).map_err(|_| result::FILE_ERROR)
}

fn le16(data: &[u8], at: usize) -> u16 {
	u16::from_le_bytes(data[at..at + 2].try_into().unwrap())
}

fn le32(data: &[u8], at: usize) -> u32 {
	u32::from_le_bytes(data[at..at + 4].try_into().unwrap())
}

// mmioDescend(MMIO_FINDCHUNK) in FUN_10033aa0, with chunks bounded by the file.
fn find_chunk<'a>(file: &'a [u8], tag: &[u8; 4]) -> Option<&'a [u8]> {
	let end = file.len().min(8 + le32(file, 4) as usize);
	let mut offset = 12;
	while offset + 8 <= end {
		let size = le32(file, offset + 4) as usize;
		let start = offset + 8;
		if &file[offset..offset + 4] == tag {
			return Some(&file[start..file.len().min(start + size)]);
		}
		offset = start + size + (size & 1);
	}
	None
}

fn parse_wav(file: Vec<u8>) -> Result<Pcm, u32> {
	let bad = result::BAD_WAVE;
	if file.get(..4) != Some(b"RIFF") || file.get(8..12) != Some(b"WAVE") {
		return Err(bad);
	}
	let fmt = find_chunk(&file, b"fmt ")
		.filter(|fmt| fmt.len() >= 16)
		.ok_or(bad)?;
	let data = find_chunk(&file, b"data").ok_or(bad)?;
	let data_bytes = data.len();
	let tag = le16(fmt, 0);
	let channels = usize::from(le16(fmt, 2));
	let rate = le32(fmt, 4);
	let align = usize::from(le16(fmt, 12));
	let bits = le16(fmt, 14);
	if channels == 0 || rate == 0 || align == 0 {
		return Err(bad);
	}

	let mut unity_note = 60;
	let mut loop_region = None;
	if let Some(smpl) = find_chunk(&file, b"smpl").filter(|s| s.len() >= 36) {
		unity_note = le32(smpl, 12).min(127) as i32;
		if le32(smpl, 28) != 0 && smpl.len() >= 60 {
			loop_region = Some(le32(smpl, 44) as usize..le32(smpl, 48).wrapping_add(1) as usize);
		}
	}

	let (samples, rate, channels) = if tag == 1 && matches!(bits, 8 | 16) && channels <= 2 {
		let bytes_per_sample = usize::from(bits / 8);
		let frame_bytes = channels * bytes_per_sample;
		if align < frame_bytes {
			return Err(bad);
		}
		let samples = data
			.chunks_exact(align)
			.flat_map(|frame| frame[..frame_bytes].chunks_exact(bytes_per_sample))
			.map(|sample| {
				if bits == 16 {
					i16::from_le_bytes([sample[0], sample[1]])
				} else {
					(i16::from(sample[0]) - 128) << 8
				}
			})
			.collect();
		(samples, rate, channels)
	} else {
		decode_wav(file.into()).map_err(|_| bad)?
	};
	let frames = samples.len() / channels;
	Ok(Pcm {
		data: samples,
		rate,
		channels,
		data_bytes,
		unity_note,
		loop_region: loop_region.and_then(|region| {
			let end = region.end.min(frames);
			(region.start < end).then_some(region.start..end)
		}),
	})
}

struct Mp3Source(Cursor<Arc<[u8]>>);

impl Read for Mp3Source {
	fn read(&mut self, buf: &mut [u8]) -> io::Result<usize> {
		self.0.read(buf)
	}
}

impl Seek for Mp3Source {
	fn seek(&mut self, position: SeekFrom) -> io::Result<u64> {
		self.0.seek(position)
	}
}

impl MediaSource for Mp3Source {
	fn is_seekable(&self) -> bool {
		true
	}

	fn byte_len(&self) -> Option<u64> {
		// Symphonia uses the byte length to estimate the frame count of
		// untagged MP3s. Hiding it keeps gapless trimming based on tags
		// and lets untagged tracks play to EOF, as they did with dr_mp3.
		None
	}
}

pub(crate) struct Decoder {
	format: Box<dyn FormatReader>,
	codec: Box<dyn Codec>,
	track: u32,
	pub rate: u32,
	channels: usize,
	block: Option<SampleBuffer<f32>>,
	next_sample: usize,
}

impl Decoder {
	fn open(bytes: Arc<[u8]>, mp3: bool) -> Result<Self, Error> {
		let cursor = Cursor::new(bytes);
		let source: Box<dyn MediaSource> = if mp3 {
			Box::new(Mp3Source(cursor))
		} else {
			Box::new(cursor)
		};
		let stream = MediaSourceStream::new(source, MediaSourceStreamOptions::default());
		let mut hint = Hint::new();
		hint.with_extension(if mp3 { "mp3" } else { "wav" });
		let options = FormatOptions {
			// dr_mp3 also removes encoder delay and padding when tagged.
			enable_gapless: mp3,
			..Default::default()
		};
		let format = symphonia::default::get_probe()
			.format(&hint, stream, &options, &Default::default())?
			.format;
		let track = format
			.default_track()
			.ok_or(Error::Unsupported("no audio track"))?;
		if mp3 && track.codec_params.codec != CODEC_TYPE_MP3 {
			return Err(Error::Unsupported("not MP3"));
		}
		let rate = track
			.codec_params
			.sample_rate
			.filter(|&r| r != 0)
			.ok_or(Error::Unsupported("no sample rate"))?;
		let channels = track
			.codec_params
			.channels
			.map(|c| c.count())
			.filter(|&n| n != 0)
			.ok_or(Error::Unsupported("no channels"))?;
		let codec =
			symphonia::default::get_codecs().make(&track.codec_params, &Default::default())?;
		Ok(Self {
			track: track.id,
			format,
			codec,
			rate,
			channels,
			block: None,
			next_sample: 0,
		})
	}

	pub fn rewind(&mut self) {
		if self
			.format
			.seek(
				SeekMode::Accurate,
				SeekTo::TimeStamp {
					ts: 0,
					track_id: self.track,
				},
			)
			.is_ok()
		{
			self.codec.reset();
			self.next_sample = self.block.as_ref().map_or(0, |block| block.samples().len());
		}
	}

	pub fn frame(&mut self) -> Option<[f32; 2]> {
		loop {
			if let Some(block) = &self.block
				&& let Some(samples) = block
					.samples()
					.get(self.next_sample..self.next_sample + self.channels)
			{
				self.next_sample += self.channels;
				return Some([samples[0], samples.get(1).copied().unwrap_or(samples[0])]);
			}
			let buffer = match next_packet(&mut *self.format, &mut *self.codec, self.track, true) {
				Ok(Some(buffer)) => buffer,
				Ok(None) => return None,
				Err(error) => {
					log(
						Level::Warn,
						format_args!("sound: MP3 decoding failed ({error})"),
					);
					return None;
				}
			};
			let spec = *buffer.spec();
			self.channels = spec.channels.count();
			let capacity = buffer.capacity();
			let block = self
				.block
				.get_or_insert_with(|| SampleBuffer::new(capacity as u64, spec));
			if block.capacity() < capacity * self.channels {
				*block = SampleBuffer::new(capacity as u64, spec);
			}
			block.copy_interleaved_ref(buffer);
			self.next_sample = 0;
		}
	}
}

fn next_packet<'a>(
	format: &mut dyn FormatReader,
	codec: &'a mut dyn Codec,
	track: u32,
	skip_bad_packets: bool,
) -> Result<Option<symphonia::core::audio::AudioBufferRef<'a>>, Error> {
	loop {
		let packet = match format.next_packet() {
			Ok(packet) => packet,
			Err(Error::IoError(error)) if error.kind() == std::io::ErrorKind::UnexpectedEof => {
				return Ok(None);
			}
			Err(error) => return Err(error),
		};
		if packet.track_id() == track {
			match codec.decode(&packet) {
				Ok(_) => return Ok(Some(codec.last_decoded())),
				// A damaged MP3 frame leaves later packets available.
				// Ending here would restart the track or hand it over early.
				Err(Error::DecodeError(_) | Error::IoError(_)) if skip_bad_packets => continue,
				Err(error) => return Err(error),
			}
		}
	}
}

fn decode_wav(file: Arc<[u8]>) -> Result<(Vec<i16>, u32, usize), Error> {
	let mut reader = Decoder::open(file, false)?;
	let channels = reader.channels.min(2);
	let mut samples = Vec::new();
	while let Some(buffer) =
		next_packet(&mut *reader.format, &mut *reader.codec, reader.track, false)?
	{
		let spec = *buffer.spec();
		let mut block = SampleBuffer::<i16>::new(buffer.capacity() as u64, spec);
		block.copy_interleaved_ref(buffer);
		for frame in block.samples().chunks_exact(spec.channels.count()) {
			samples.extend_from_slice(&frame[..channels]);
		}
	}
	Ok((samples, reader.rate, channels))
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn untagged_vbr_mp3_plays_to_eof_and_rewinds() {
		// Symphonia estimates untagged duration from the first 17 frames.
		// These MPEG-1 Layer III frames drop from 128 to 32 kbps at 44.1 kHz.
		let mut large = [0; 417];
		large[..4].copy_from_slice(&[0xff, 0xfb, 0x90, 0]);
		let mut small = [0; 104];
		small[..4].copy_from_slice(&[0xff, 0xfb, 0x10, 0]);
		let mut bytes = large.repeat(17);
		bytes.extend(small.repeat(100));
		let mut decoder = Decoder::open(bytes.into(), true).unwrap();
		for _ in 0..2 {
			assert_eq!(std::iter::from_fn(|| decoder.frame()).count(), 117 * 1152);
			decoder.rewind();
		}
	}

	#[test]
	fn tagged_mp3_uses_the_declared_frame_count() {
		let mut silent = [0; 417];
		silent[..4].copy_from_slice(&[0xff, 0xfb, 0x90, 0]);
		let mut tagged = silent;
		// MPEG-1 stereo has 32 side-information bytes before the Info tag.
		// Its count flag declares two audio frames. The extra frame is padding.
		tagged[36..48].copy_from_slice(b"Info\0\0\0\x01\0\0\0\x02");
		let mut decoder =
			Decoder::open([tagged, silent, silent, silent].concat().into(), true).unwrap();
		assert_eq!(std::iter::from_fn(|| decoder.frame()).count(), 2 * 1152);
	}

	#[test]
	fn tagged_mp3_with_zero_declared_frames_still_plays() {
		let mut silent = [0; 417];
		silent[..4].copy_from_slice(&[0xff, 0xfb, 0x90, 0]);
		let mut tagged = silent;
		// The zero frame count is shorter than the extension's 529-sample
		// decoder delay. dr_mp3 applies the delay and reads through EOF.
		tagged[36..52].copy_from_slice(b"Info\0\0\0\x01\0\0\0\0Lavc");
		let mut decoder = Decoder::open([tagged, silent, silent].concat().into(), true).unwrap();
		assert_eq!(
			std::iter::from_fn(|| decoder.frame()).count(),
			2 * 1152 - 529
		);
	}

	#[test]
	fn mp3_playback_continues_after_a_bad_frame() {
		// Three synthetic MPEG-1 Layer III frames at 128 kbps and 44.1 kHz.
		// The middle frame sets window_switching with the invalid block type 0.
		let mut silent = [0; 417];
		silent[..4].copy_from_slice(&[0xff, 0xfb, 0x90, 0]);
		let mut damaged = silent;
		damaged[10] = 4;
		let bytes: Arc<[u8]> = [silent, damaged, silent].concat().into();
		let mut decoder = Decoder::open(bytes, true).unwrap();
		let frames: Vec<_> = std::iter::from_fn(|| decoder.frame()).collect();
		assert_eq!(frames, vec![[0.0, 0.0]; 2 * 1152]);
	}

	#[test]
	fn float_wave_uses_the_decoder_and_preserves_rate() {
		// 32-bit IEEE float WAV. FUN_10033aa0's plain PCM path only handles
		// 8- and 16-bit integers. The fallback keeps the original data size.
		let mut wav = b"RIFF\x2c\0\0\0WAVEfmt \x10\0\0\0\x03\0\x01\0\x22\x56\0\0\x88\x58\x01\0\x04\0\x20\0data\x08\0\0\0".to_vec();
		wav.extend(0.5_f32.to_le_bytes());
		wav.extend((-0.5_f32).to_le_bytes());
		let pcm = parse_wav(wav).unwrap();
		assert_eq!(pcm.rate, 22050);
		assert_eq!(pcm.channels, 1);
		assert_eq!(pcm.data_bytes, 8);
		assert_eq!(pcm.data, [16384, -16384]);
	}
}
