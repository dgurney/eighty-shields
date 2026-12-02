use std::fs::File;
use std::io::BufWriter;
use std::path::Path;

use hound::{SampleFormat, WavSpec, WavWriter};

pub(crate) struct Dump(WavWriter<BufWriter<File>>);

impl Dump {
	pub fn open(path: &Path, channels: u16, rate: u32) -> hound::Result<Self> {
		let mut writer = WavWriter::create(
			path,
			WavSpec {
				channels,
				sample_rate: rate,
				bits_per_sample: 16,
				sample_format: SampleFormat::Int,
			},
		)?;
		writer.flush()?;
		Ok(Self(writer))
	}

	pub fn write(&mut self, samples: &[f32]) -> hound::Result<()> {
		let mut pcm = self.0.get_i16_writer(samples.len() as u32);
		for &sample in samples {
			pcm.write_sample((sample.clamp(-1.0, 1.0) * 32767.0).round_ties_even() as i16);
		}
		pcm.flush()?;
		// Scripted quit may exit without running destructors.
		self.0.flush()
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::fs;

	#[test]
	fn publishes_pcm_and_riff_sizes_after_each_write() {
		let dir = tempfile::tempdir().unwrap();
		let path = dir.path().join("dump.wav");
		let mut dump = Dump::open(&path, 2, 22050).unwrap();
		let read = |pcm: &[u8]| {
			let wav = fs::read(&path).unwrap();
			assert_eq!(&wav[..4], b"RIFF");
			assert_eq!(&wav[4..8], &(36 + pcm.len() as u32).to_le_bytes());
			assert_eq!(&wav[8..24], b"WAVEfmt \x10\0\0\0\x01\0\x02\0");
			assert_eq!(&wav[24..28], &22050u32.to_le_bytes());
			assert_eq!(&wav[28..32], &88200u32.to_le_bytes());
			assert_eq!(&wav[32..40], b"\x04\0\x10\0data");
			assert_eq!(&wav[40..44], &(pcm.len() as u32).to_le_bytes());
			assert_eq!(&wav[44..], pcm);
		};
		read(&[]);
		dump.write(&[-1.5, 0.5]).unwrap();
		read(&[1, 128, 0, 64]);
		dump.write(&[0.0, 1.5]).unwrap();
		read(&[1, 128, 0, 64, 0, 0, 255, 127]);
	}
}
