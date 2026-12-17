use std::collections::HashMap;
use std::path::PathBuf;
use std::sync::{Arc, Weak};

use crate::assets::{WaveCache, WaveData, read_file};
use crate::{GamePath, Level, absolute_path, log, resolve_path, result};

#[derive(Clone)]
pub(crate) struct ProgramDef {
	pub number: usize,
	pub flags: u32,
	pub pitch_min: i32,
	pub pitch_max: i32,
	pub volume_min: i32,
	pub volume_max: i32,
	pub kmap: Vec<u8>,
}

struct Kmap {
	flags: u32,
	pa: u32,
	pb: u32,
	name: Vec<u8>,
	items: Vec<KmapItem>,
	trailer: u32,
}

struct KmapItem {
	high: u32,
	low: u32,
	voices: u32,
	path: Vec<u8>,
}

#[derive(Eq, Hash, PartialEq)]
pub(crate) enum SamplePath {
	Resolved(PathBuf),
	Unresolved(Vec<u8>),
}

#[derive(Eq, Hash, PartialEq)]
pub(crate) struct InstrumentItem {
	pub high: u32,
	pub low: u32,
	pub voices: u32,
	path: SamplePath,
}

#[derive(Eq, Hash, PartialEq)]
pub(crate) struct InstrumentKey {
	pub name: Vec<u8>,
	pub flags: u32,
	pub pa: u32,
	pub pb: u32,
	pub items: Vec<InstrumentItem>,
	pub trailer: u32,
}

pub(crate) struct InstrumentLoad {
	pub key: Arc<InstrumentKey>,
	pub samples: Vec<Vec<WaveData>>,
}

pub(crate) struct AmbLoad {
	pub path: Vec<u8>,
	pub file: Arc<AmbFile>,
	pub instruments: Vec<InstrumentLoad>,
}

impl AmbLoad {
	pub fn unavailable_samples(&self) -> Vec<Vec<u8>> {
		let mut missing = Vec::new();
		for ((_, paths), instrument) in self.file.instruments.iter().zip(&self.instruments) {
			for (path, samples) in paths.iter().zip(&instrument.samples) {
				let name = path.rsplit(|&b| b == b'\\').next().unwrap();
				if samples.is_empty() && !name.is_empty() && !missing.iter().any(|n| n == name) {
					missing.push(name.to_vec());
				}
			}
		}
		missing
	}
}

pub(crate) struct AmbFile {
	pub programs: Vec<ProgramDef>,
	pub tracks: Vec<Arc<[u8]>>,
	pub division: u32,
	pub end_mode: Option<u8>,
	instruments: Vec<(Arc<InstrumentKey>, Vec<Vec<u8>>)>,
}

#[derive(Default)]
pub(crate) struct AmbCache {
	files: HashMap<(Vec<u8>, bool), Weak<AmbFile>>,
}

impl AmbCache {
	pub fn prepare(
		&mut self,
		waves: &mut WaveCache,
		path: &GamePath,
		relative: bool,
	) -> Result<AmbLoad, u32> {
		let key = (absolute_path(path), relative);
		let file = if let Some(file) = self.files.get(&key).and_then(Weak::upgrade) {
			file
		} else {
			let real = resolve_path(path).ok_or(result::FILE_ERROR)?;
			let file = Arc::new(parse(&read_file(&real)?, path, relative)?);
			self.files.retain(|_, file| file.strong_count() != 0);
			self.files.insert(key, Arc::downgrade(&file));
			file
		};
		let instruments = file
			.instruments
			.iter()
			.map(|(key, paths)| {
				let samples = key
					.items
					.iter()
					.zip(paths)
					.map(|(item, sample_path)| {
						let SamplePath::Resolved(path) = &item.path else {
							return Vec::new();
						};
						let Ok(source) = waves.source(sample_path, Some(path.clone())) else {
							return Vec::new();
						};
						(0..item.voices.clamp(1, 4))
							.map_while(|_| source.clone().open().ok())
							.collect()
					})
					.collect();
				InstrumentLoad {
					key: Arc::clone(key),
					samples,
				}
			})
			.collect();
		Ok(AmbLoad {
			path: path.to_vec(),
			file,
			instruments,
		})
	}
}

impl Kmap {
	fn resolve(self) -> (Arc<InstrumentKey>, Vec<Vec<u8>>) {
		let (items, paths) = self
			.items
			.into_iter()
			.map(|item| {
				let path = resolve_path(&item.path)
					.map(SamplePath::Resolved)
					.unwrap_or_else(|| SamplePath::Unresolved(item.path.clone()));
				(
					InstrumentItem {
						high: item.high,
						low: item.low,
						voices: item.voices,
						path,
					},
					item.path,
				)
			})
			.unzip();
		(
			Arc::new(InstrumentKey {
				name: self.name,
				flags: self.flags,
				pa: self.pa,
				pb: self.pb,
				items,
				trailer: self.trailer,
			}),
			paths,
		)
	}
}

// +0x58 bit 0 prepends the AMB's directory, including its last backslash.
// A qualified sample name contributes its own final backslash too.
fn relative_name(path: &GamePath, name: &GamePath) -> Vec<u8> {
	let Some(dir) = path.iter().rposition(|&b| b == b'\\') else {
		return name.to_vec();
	};
	let start = name.iter().rposition(|&b| b == b'\\').unwrap_or(0);
	[&path[..=dir], &name[start..]].concat()
}

#[derive(Clone, Copy)]
struct Reader<'a>(&'a [u8]);

impl<'a> Reader<'a> {
	fn take(&mut self, n: usize) -> Option<&'a [u8]> {
		let (bytes, rest) = self.0.split_at_checked(n)?;
		self.0 = rest;
		Some(bytes)
	}

	fn word(&mut self) -> Option<[u8; 4]> {
		Some(self.take(4)?.try_into().unwrap())
	}

	fn u32(&mut self) -> Option<u32> {
		Some(u32::from_le_bytes(self.word()?))
	}

	fn cstr(&mut self) -> Option<&'a [u8]> {
		let end = self.0.iter().position(|&byte| byte == 0)?;
		Some(&self.take(end + 1)?[..end])
	}

	fn program(&mut self) -> Option<ProgramDef> {
		let size = self.u32()? as usize;
		let short = size == 0x1c;
		let name_length = if short { self.u32()? as usize } else { 0 };
		let number = self.u32()? as usize;
		let mut flags = self.u32()?;
		let pitch_max = self.u32()? as i32;
		let pitch_min = self.u32()? as i32;
		let volume_max = self.u32()? as i32;
		let volume_min = self.u32()? as i32;
		let used = if short {
			flags = (flags & !8) | 0x10;
			self.take(name_length)?;
			name_length + 0x18
		} else {
			self.u32()?; // Unused value, 250 in the install.
			self.cstr()?.len() + 1 + 0x1c
		};
		let kmap = if used < size {
			self.cstr()?.to_vec()
		} else {
			Vec::new()
		};
		Some(ProgramDef {
			number,
			flags,
			pitch_min,
			pitch_max,
			volume_min,
			volume_max,
			kmap,
		})
	}

	fn kmap(&mut self, path: &GamePath, relative: bool) -> Option<Kmap> {
		let size = self.u32()?;
		let flags = self.u32()?;
		let pb = self.u32()?;
		let pa = self.u32()?;
		let name = self.cstr()?.to_vec();
		let mut used = 12_u32.wrapping_add((name.len() + 1) as u32);
		let count = self.u32()?;
		let extended = flags & 6 != 0;
		let item_size = if extended {
			used = used.wrapping_add(4);
			self.u32()?
		} else {
			8
		};
		let mut items = Vec::new();
		for _ in 0..count {
			if used >= size {
				break;
			}
			let start = *self;
			let a = self.u32()?;
			let b = self.u32()?;
			let (high, low, voices) = if extended {
				(a, b, self.u32()?)
			} else {
				(a.max(b), a, 1)
			};
			// Extended records have their own stride. The original starts
			// the following name from the stride even when it overlaps fields.
			*self = start;
			self.take(item_size as usize)?;
			let sample = self.cstr()?;
			used = used
				.wrapping_add(item_size)
				.wrapping_add((sample.len() + 1) as u32);
			let sample_path = if relative {
				relative_name(path, sample)
			} else {
				sample.to_vec()
			};
			items.push(KmapItem {
				high,
				low,
				voices,
				path: sample_path,
			});
		}
		// FUN_10004200 uses a DWORD difference. A name that extends past
		// the declared size still leaves the trailer to be read.
		let trailer = if size.wrapping_sub(used) > 3 {
			self.u32()?
		} else {
			0
		};
		Some(Kmap {
			flags,
			pa,
			pb,
			name,
			items,
			trailer,
		})
	}

	fn globals(&mut self) -> Option<u8> {
		self.u32()?;
		let size = self.u32()? as usize;
		let mut records = Reader(self.take(size)?);
		let record_size = records.u32().unwrap_or(0) as usize;
		let count = records.u32().unwrap_or(0) as usize;
		let mode = records.u32().unwrap_or(0) as u8;
		self.take(record_size.checked_mul(count)?)?;
		Some(mode)
	}
}

// FUN_10004200 walks AMB chunks before the SMF reader (FUN_1001e110).
// The legacy prgm and kmap sizes describe only part of each record.
fn parse(data: &[u8], path: &GamePath, relative: bool) -> Result<AmbFile, u32> {
	let mut reader = Reader(data);
	let mut programs = Vec::new();
	let mut kmaps = Vec::new();
	let mut end_mode = None;
	let file_error = result::FILE_ERROR;
	loop {
		let tag = reader.word().ok_or(file_error)?;
		match &tag {
			b"MThd" => break,
			b"prgm" => {
				let program = reader.program().ok_or(file_error)?;
				if program.number < 128 {
					programs.push(program);
				}
			}
			b"kmap" => kmaps.push(reader.kmap(path, relative).ok_or(file_error)?),
			b"glbl" => end_mode = Some(reader.globals().ok_or(file_error)?),
			b"trak" | b"ctrl" | b"chnl" => {
				// Track transforms and channel settings are absent from the install.
				log(
					Level::Warn,
					format_args!(
						"sound: {}: '{}' chunk ignored",
						String::from_utf8_lossy(path),
						String::from_utf8_lossy(&tag)
					),
				);
				let size = reader.u32().ok_or(file_error)? as usize;
				reader.take(size).ok_or(file_error)?;
			}
			_ => return Err(file_error),
		}
	}
	// The SMF reader disregards header length, format and track chunk tags.
	let bad_wave = result::BAD_WAVE;
	let header = reader.take(10).ok_or(bad_wave)?;
	let count = u16::from_be_bytes([header[6], header[7]]);
	let division = u32::from(u16::from_be_bytes([header[8], header[9]]));
	let mut tracks = Vec::new();
	for _ in 0..count {
		let Some(chunk) = reader.take(8) else {
			// On a short read, FUN_1001e110 uses leftover or unset length
			// bytes. Keep the tracks already loaded.
			if tracks.is_empty() {
				return Err(bad_wave);
			}
			break;
		};
		let size = u32::from_be_bytes(chunk[4..].try_into().unwrap()) as usize;
		// The final track may be shorter than its advertised size. The
		// sequencer bounds each event against the bytes actually present.
		let track = reader.take(size.min(reader.0.len())).unwrap();
		tracks.push(Arc::from(track));
	}
	Ok(AmbFile {
		programs,
		tracks,
		division,
		end_mode,
		instruments: kmaps.into_iter().map(Kmap::resolve).collect(),
	})
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn loads_legacy_program_and_track() {
		// FUN_10004200's 0x1c program record ends with a counted name.
		let mut bytes = b"prgm".to_vec();
		for word in [0x1c_u32, 4, 7, 8, 200, 100, 30, 20] {
			bytes.extend(word.to_le_bytes());
		}
		bytes.extend(b"BellMThd\0\0\0\x06\0\0\0\x01\0\x78MTrk\0\0\0\x04\0\xff\x2f\0");
		let file = parse(&bytes, b"unit.amb", true).unwrap();
		assert_eq!(file.division, 120);
		assert_eq!(&*file.tracks[0], b"\0\xff\x2f\0");
		assert_eq!(file.programs[0].number, 7);
		assert_eq!(file.programs[0].flags, 0x10);
		assert_eq!(file.programs[0].pitch_min, 100);
	}

	#[test]
	fn reads_kmap_trailer_after_a_name_extends_past_declared_size() {
		// FUN_10004200 starts this item at 14 of the declared 17 bytes.
		// The longer sample name leaves its DWORD subtraction wrapped.
		let mut bytes = b"kmap".to_vec();
		for word in [17_u32, 0, 0, 0] {
			bytes.extend(word.to_le_bytes());
		}
		bytes.extend(b"k\0");
		for word in [1_u32, 60, 60] {
			bytes.extend(word.to_le_bytes());
		}
		bytes.extend(b"step.wav\0");
		bytes.extend(200_u32.to_le_bytes());
		bytes.extend(b"MThd\0\0\0\x06\0\0\0\0\0\x78");
		let file = parse(&bytes, b"unit.amb", false).unwrap();
		assert_eq!(file.instruments[0].0.trailer, 200);
		assert_eq!(&file.instruments[0].1[0], b"step.wav");
	}

	#[test]
	fn keeps_readable_tracks_when_a_later_track_header_is_short() {
		let bytes = b"MThd\0\0\0\x06\0\x01\0\x02\0\x78MTrk\0\0\0\x04\0\xff\x2f\0MTrk\0";
		let file = parse(bytes, b"", false).unwrap();
		assert_eq!(file.tracks.len(), 1);
		assert_eq!(&*file.tracks[0], b"\0\xff\x2f\0");
	}

	#[test]
	fn damaged_chunks_and_truncated_headers_fail() {
		for bytes in [
			b"prgm\x1c\0".as_slice(),
			b"kmap\xff\xff\xff\xff",
			b"glbl\0\0\0\0\xff\xff\xff\xff",
			b"junk",
		] {
			assert!(matches!(parse(bytes, b"", false), Err(result::FILE_ERROR)));
		}
		for bytes in [
			b"MThd".as_slice(),
			b"MThd\0\0\0\x06\0\0\0\x01\0\x78MTrk\0\0",
		] {
			assert!(matches!(parse(bytes, b"", false), Err(result::BAD_WAVE)));
		}
		let file = parse(
			b"MThd\0\0\0\x06\0\0\0\x01\0\x78MTrk\xff\xff\xff\xff\0\xff",
			b"",
			false,
		)
		.unwrap();
		assert_eq!(&*file.tracks[0], b"\0\xff");
	}

	#[test]
	fn name_resolution_preserves_cp1252_bytes_and_backslashes() {
		assert_eq!(
			relative_name(b"dir\\unit.amb", b"path\\\xe9.wav"),
			b"dir\\\\\xe9.wav"
		);
		assert_eq!(
			relative_name(b"unit.amb", b"path\\step.wav"),
			b"path\\step.wav"
		);
	}

	fn footstep() -> AmbLoad {
		use crate::RATE;
		use crate::assets::Pcm;

		let instrument = Arc::new(InstrumentKey {
			name: b"footstep".to_vec(),
			flags: 0,
			pa: 0,
			pb: 0,
			trailer: 0,
			items: vec![InstrumentItem {
				low: 60,
				high: 60,
				voices: 1,
				path: SamplePath::Unresolved(b"step.wav".to_vec()),
			}],
		});
		let file = AmbFile {
			programs: vec![ProgramDef {
				number: 0,
				flags: 0x13,
				pitch_min: 100,
				pitch_max: 200,
				volume_min: 10,
				volume_max: 20,
				kmap: instrument.name.clone(),
			}],
			tracks: vec![Arc::from(&b"\0\x90\x3c\x3c\x01\xff\x2f\0"[..])],
			division: 120,
			end_mode: Some(2),
			instruments: Vec::new(),
		};
		let wave = WaveData::Pcm(Arc::new(Pcm {
			data: vec![16384; 128],
			rate: RATE,
			channels: 1,
			data_bytes: 256,
			unity_note: 60,
			loop_region: None,
		}));
		AmbLoad {
			path: b"unit.amb".to_vec(),
			file: Arc::new(file),
			instruments: vec![InstrumentLoad {
				key: instrument,
				samples: vec![vec![wave]],
			}],
		}
	}

	#[test]
	fn shared_instrument_lasts_until_its_last_program_is_removed() {
		use crate::engine::Engine;
		use crate::sound::{ControlValues, Device};

		let mut engine = Engine::default();
		engine.create_device(Device::Midi);
		let mut controls = ControlValues::default();
		let (first, _) = engine.create(None, 5, &mut controls).unwrap();
		let (second, _) = engine.create(None, 5, &mut controls).unwrap();
		let mut load = footstep();
		// Two definitions of the same program occupy only one slot.
		let file = Arc::get_mut(&mut load.file).unwrap();
		file.programs.push(file.programs[0].clone());
		engine.sequencer.load(first, load, &mut engine.mixer);
		let mut by_name = footstep();
		by_name.instruments.clear();
		engine.sequencer.load(second, by_name, &mut engine.mixer);

		engine.sequencer.remove(first);
		engine.collect();
		assert_eq!(engine.mixer.waves.len(), 1);
		engine.sequencer.remove(second);
		engine.collect();
		assert!(engine.mixer.waves.is_empty());
	}

	#[test]
	fn external_clock_starts_a_seeded_note_and_stop_leaves_it_sounding() {
		use crate::engine::{Call, Op};
		use crate::engine::{Engine, Prepared, Reply};
		use crate::sound::{ControlValues, Device, Kind};

		let mut engine = Engine::default();
		for device in [Device::Midi, Device::Wave] {
			engine.create_device(device);
			engine.initialize_device(device);
		}
		engine.start_timer(0);
		let mut controls = ControlValues::default();
		let (id, _) = engine.create(None, 5, &mut controls).unwrap();
		let prepared = Prepared::Amb(Ok(footstep()));
		controls.wave_flags |= 2;
		controls.pitch = 10;
		let mut call = |engine: &mut Engine, op, a, data| {
			let Reply::Done(status) = engine.call(
				id,
				Kind::Amb,
				&Call { op, a, b: 0, c: 0 },
				data,
				&mut controls,
			) else {
				panic!()
			};
			status
		};
		assert_eq!(call(&mut engine, Op::Load, 0, prepared), result::OK);
		assert_eq!(call(&mut engine, Op::IsLoaded, 0, Prepared::None), 0);
		assert_eq!(call(&mut engine, Op::Play, 0, Prepared::None), result::OK);
		let mut output = [0.0; 2];
		engine.render(&mut output);
		assert_eq!(output, [0.0; 2]); // FUN_1001fcc0 waits strictly past tick zero.
		assert_eq!(call(&mut engine, Op::IsPlaying, 0, Prepared::None), 1);

		assert_eq!(
			call(&mut engine, Op::SetFrame, 1, Prepared::None),
			result::OK
		);
		engine.render(&mut output);
		// DAT_100b4058 starts at zero. The first draws give +23 cents and
		// +2 volume from the supplied ranges, making the final volume 72.
		let mixed = [36783.0 / 131072.0, 37969.0 / 131072.0];
		assert_eq!(output, mixed);
		assert_eq!(engine.mixer.waves.values().next().unwrap().pitch_cents, 123);

		assert_eq!(call(&mut engine, Op::Stop, 0, Prepared::None), result::OK);
		assert_eq!(
			call(&mut engine, Op::Play, 0, Prepared::None),
			result::ALREADY_PLAYING
		);
		engine.render(&mut output);
		assert_eq!(output, mixed);
		assert_eq!(call(&mut engine, Op::IsPlaying, 0, Prepared::None), 0);

		assert_eq!(
			call(&mut engine, Op::Destroy, 0, Prepared::None),
			result::OK
		);
		engine.render(&mut output);
		engine.collect();
		assert_eq!(output, mixed);
		assert_eq!(engine.mixer.waves.len(), 1);
		engine.render(&mut [0.0; 512]);
		engine.collect();
		assert!(engine.mixer.waves.is_empty());
	}
}
