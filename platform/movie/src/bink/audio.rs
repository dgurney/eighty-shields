// Bink Audio: blocks of quantised frequency coefficients, each turned back
// into samples by an inverse DCT or real FFT and cross-faded with the block
// before it.
use std::sync::Arc;

use realfft::num_complex::Complex;
use realfft::{ComplexToReal, RealFftPlanner};
use rustdct::{DctPlanner, TransformType2And3};

use super::bits::BitReader;
use super::container::AudioPacket;
use super::tables::{CRITICAL_FREQS, FLOAT_SCALE, QUANT_STEP, RLE_LENGTHS};
use super::{Error, Result};

enum Plan {
	Dct(Arc<dyn TransformType2And3<f32>>, Vec<f32>),
	Rdft(
		Arc<dyn ComplexToReal<f32>>,
		Vec<Complex<f32>>,
		Vec<Complex<f32>>,
	),
}

// The inverse transform of one block's coefficients, planned once per track.
struct Transform {
	plan: Plan,
	output: Vec<f32>,
}

impl Transform {
	fn new(n: usize, dct: bool) -> Self {
		let plan = if dct {
			let plan = DctPlanner::new().plan_dct3(n);
			let scratch = vec![0.0; plan.get_scratch_len()];
			Plan::Dct(plan, scratch)
		} else {
			let plan = RealFftPlanner::new().plan_fft_inverse(n);
			let spectrum = plan.make_input_vec();
			let scratch = plan.make_scratch_vec();
			Plan::Rdft(plan, spectrum, scratch)
		};
		Self {
			plan,
			output: vec![0.0; n],
		}
	}

	// The samples of `coef`, unnormalised:
	// DCT: x[t] = sum over j of coef[j] cos(pi j (2t + 1) / 2n);
	// RDFT: coef holds R[0], R[n/2], then (R[m], I[m]) for m in 1..n/2, and
	// x[t] = (R[0] + R[n/2] (-1)^t) / 2 + sum of R[m] cos(2 pi m t / n) +
	// I[m] sin(2 pi m t / n).
	fn run(&mut self, coef: &[f32]) -> Result<&[f32]> {
		match &mut self.plan {
			Plan::Dct(plan, scratch) => {
				// The library's DCT-III halves the first term.
				self.output.copy_from_slice(coef);
				self.output[0] *= 2.0;
				plan.process_dct3_with_scratch(&mut self.output, scratch);
			}
			Plan::Rdft(plan, spectrum, scratch) => {
				let half = coef.len() / 2;
				spectrum[0] = Complex::new(coef[0] / 2.0, 0.0);
				spectrum[half] = Complex::new(coef[1] / 2.0, 0.0);
				for (m, bin) in spectrum[1..half].iter_mut().enumerate() {
					let pair = &coef[2 * (m + 1)..];
					*bin = Complex::new(pair[0] / 2.0, -pair[1] / 2.0);
				}
				plan.process_with_scratch(spectrum, &mut self.output, scratch)
					.map_err(|error| Error::new(error.to_string()))?;
			}
		}
		Ok(&self.output)
	}
}

pub struct AudioDecoder {
	rate: u32,
	channels: u16,
	dct: bool,
	// Coefficients and samples per transform.
	n: usize,
	transform_channels: usize,
	overlap: usize,
	// The first coefficient of each band, and the end of the last.
	band_starts: Vec<usize>,
	quantisers: [f32; 256],
	scale: f32,
	transform: Transform,
	coef: Vec<f32>,
	quant: Vec<f32>,
	block: Vec<f32>,
	tail: Vec<f32>,
	first: bool,
}

impl AudioDecoder {
	// A decoder for a track of `rate` Hz (at most 65535, as the header
	// stores it) and one or two channels.
	pub fn new(rate: u32, channels: u16, dct: bool) -> Result<Self> {
		if !(1..=0xffff).contains(&rate) || !matches!(channels, 1 | 2) {
			return Err(Error::new("unsupported audio format"));
		}
		let mut n = match rate {
			44100.. => 2048,
			22050.. => 1024,
			_ => 512,
		};
		let (transform_channels, band_rate) = if dct {
			(usize::from(channels), rate)
		} else {
			n *= usize::from(channels);
			(1, rate * u32::from(channels))
		};
		let half = n / 2;
		let nyquist = band_rate.div_ceil(2);
		let bands = CRITICAL_FREQS
			.iter()
			.take_while(|&&frequency| frequency < nyquist)
			.count();
		let mut band_starts: Vec<usize> = CRITICAL_FREQS[..bands]
			.iter()
			.map(|&frequency| 2 * (frequency as usize * half / nyquist as usize).max(1))
			.collect();
		band_starts.push(n);
		let block_len = n * transform_channels;
		let overlap = block_len / 16;
		Ok(Self {
			rate,
			channels,
			dct,
			n,
			transform_channels,
			overlap,
			band_starts,
			quantisers: std::array::from_fn(|v| {
				10f64.powf(v as f64 * f64::from(QUANT_STEP)) as f32
			}),
			scale: 2.0 / (n as f32).sqrt() / 32768.0,
			transform: Transform::new(n, dct),
			coef: vec![0.0; n],
			quant: vec![0.0; bands],
			block: vec![0.0; block_len],
			tail: vec![0.0; overlap],
			first: true,
		})
	}

	pub fn rate(&self) -> u32 {
		self.rate
	}

	pub fn channels(&self) -> u16 {
		self.channels
	}

	// Appends a packet's interleaved samples to `out`, as many as its
	// decoded size gives. A packet that cannot be decoded adds nothing.
	pub fn decode(&mut self, packet: AudioPacket<'_>, out: &mut Vec<f32>) -> Result<()> {
		let start = out.len();
		let channels = usize::from(self.channels);
		let mut remaining = packet.decoded_bytes as usize / 2;
		remaining -= remaining % channels;
		let mut bits = BitReader::new(packet.payload);
		let emit = self.block.len() - self.overlap;
		while remaining > 0 {
			if let Err(error) = self.decode_block(&mut bits) {
				out.truncate(start);
				return Err(error);
			}
			let produced = emit.min(remaining);
			out.extend_from_slice(&self.block[..produced]);
			remaining -= produced;
			bits.align32();
		}
		Ok(())
	}

	fn decode_block(&mut self, bits: &mut BitReader) -> Result<()> {
		if self.dct {
			bits.skip(2)?;
		}
		for channel in 0..self.transform_channels {
			self.coef.fill(0.0);
			self.coef[0] = read_float(bits)?;
			self.coef[1] = read_float(bits)?;
			for quant in &mut self.quant {
				*quant = self.quantisers[bits.bits(8)? as usize];
			}
			self.read_coefficients(bits)?;
			let samples = self.transform.run(&self.coef)?;
			let out = self.block[channel..]
				.iter_mut()
				.step_by(self.transform_channels);
			for (out, &sample) in out.zip(samples) {
				*out = sample * self.scale;
			}
		}
		if !self.first {
			let overlap = self.overlap as f32;
			for (i, (value, &tail)) in self.block.iter_mut().zip(&self.tail).enumerate() {
				let i = i as f32;
				*value = (tail * (overlap - i) + *value * i) / overlap;
			}
		}
		let end = self.block.len();
		self.tail.copy_from_slice(&self.block[end - self.overlap..]);
		self.first = false;
		Ok(())
	}

	fn read_coefficients(&mut self, bits: &mut BitReader) -> Result<()> {
		let n = self.n;
		let starts = &self.band_starts;
		let band = |k: usize| -> Result<f32> {
			self.quant
				.get(k)
				.copied()
				.ok_or_else(|| Error::new("audio band out of range"))
		};
		let mut i = 2;
		let mut k = 0;
		let mut q = 0.0;
		while i < n {
			let run = if bits.bit()? {
				usize::from(RLE_LENGTHS[bits.bits(4)? as usize]) * 8
			} else {
				8
			};
			let end = (i + run).min(n);
			let width = bits.bits(4)?;
			if width == 0 {
				i = end;
				while starts.get(k).is_some_and(|&start| start < end) {
					q = band(k)?;
					k += 1;
				}
			} else {
				while i < end {
					if starts.get(k) == Some(&i) {
						q = band(k)?;
						k += 1;
					}
					let value = bits.bits(width)?;
					if value != 0 {
						let value = if bits.bit()? {
							-(value as i32)
						} else {
							value as i32
						};
						self.coef[i] = value as f32 * q;
					}
					i += 1;
				}
			}
		}
		Ok(())
	}
}

// A 29-bit packed float: 5 bits of exponent, 23 of mantissa, then the sign.
fn read_float(bits: &mut BitReader) -> Result<f32> {
	let packed = bits.bits(29)?;
	let exponent = packed & 0x1f;
	let mantissa = f64::from((packed >> 5) & 0x7f_ffff);
	let scale = match FLOAT_SCALE.get(exponent as usize) {
		Some(&scale) => scale,
		None => 2f64.powi(exponent as i32 - 23),
	};
	let value = (mantissa * scale) as f32;
	Ok(if packed >> 28 != 0 { -value } else { value })
}

#[cfg(test)]
pub(crate) mod tests {
	use std::f64::consts::PI;

	use super::super::bits::tests::BitWriter;
	use super::*;

	#[test]
	fn bands_for_44100_hz_stereo() {
		let expected = [
			1, 4, 9, 13, 18, 23, 29, 35, 42, 50, 58, 68, 79, 92, 107, 125, 146, 171, 204, 246, 297,
			357, 441, 557, 719,
		];
		let rdft = AudioDecoder::new(44100, 2, false).unwrap();
		let dct = AudioDecoder::new(44100, 2, true).unwrap();
		for (decoder, half) in [(rdft, 2048), (dct, 1024)] {
			let mut starts: Vec<usize> = expected.iter().map(|&b| b * 2).collect();
			starts.push(2 * half);
			assert_eq!(decoder.band_starts, starts);
			assert_eq!(decoder.n * decoder.transform_channels, 4096);
			assert_eq!(decoder.overlap, 256);
		}
	}

	#[test]
	fn lower_rates_have_fewer_bands_and_shorter_blocks() {
		let decoder = AudioDecoder::new(22050, 1, true).unwrap();
		assert_eq!(decoder.n, 1024);
		// Nyquist 11025: the table entries below it.
		assert_eq!(decoder.band_starts.len(), 24);
		let decoder = AudioDecoder::new(8000, 2, false).unwrap();
		assert_eq!((decoder.n, decoder.band_starts.len()), (1024, 23));
		assert!(AudioDecoder::new(0, 2, true).is_err());
		assert!(AudioDecoder::new(44100, 3, true).is_err());
	}

	pub fn put_float(writer: &mut BitWriter, exponent: u32, mantissa: u32, negative: bool) {
		writer.put(5, exponent).put(23, mantissa).bit(negative);
	}

	#[test]
	fn reads_packed_floats() {
		let mut writer = BitWriter::default();
		put_float(&mut writer, 23, 1, false);
		put_float(&mut writer, 0, 0x7f_ffff, true);
		put_float(&mut writer, 20, 6, false);
		put_float(&mut writer, 31, 3, true);
		let mut bits = BitReader::new(&writer.bytes);
		assert_eq!(read_float(&mut bits).unwrap(), 1.0);
		assert_eq!(
			read_float(&mut bits).unwrap(),
			-(0x7f_ffff as f32) / 8388608.0
		);
		assert_eq!(read_float(&mut bits).unwrap(), 0.75);
		assert_eq!(read_float(&mut bits).unwrap(), -3.0 * 256.0);
		assert!(read_float(&mut bits).is_err());
	}

	fn direct(coef: &[f32], dct: bool) -> Vec<f64> {
		let n = coef.len();
		(0..n)
			.map(|t| {
				let t = t as f64;
				let n = n as f64;
				if dct {
					coef.iter()
						.enumerate()
						.map(|(j, &c)| {
							f64::from(c) * (PI * j as f64 * (2.0 * t + 1.0) / (2.0 * n)).cos()
						})
						.sum()
				} else {
					let sign = if (t as usize).is_multiple_of(2) {
						1.0
					} else {
						-1.0
					};
					let mut x = (f64::from(coef[0]) + f64::from(coef[1]) * sign) / 2.0;
					for m in 1..coef.len() / 2 {
						let angle = 2.0 * PI * m as f64 * t / n;
						x += f64::from(coef[2 * m]) * angle.cos()
							+ f64::from(coef[2 * m + 1]) * angle.sin();
					}
					x
				}
			})
			.collect()
	}

	fn assert_close(actual: &[f32], expected: &[f64], tolerance: f64) {
		assert_eq!(actual.len(), expected.len());
		for (t, (&a, &e)) in actual.iter().zip(expected).enumerate() {
			assert!((f64::from(a) - e).abs() <= tolerance, "t {t}: {a} vs {e}");
		}
	}

	#[test]
	fn single_coefficients_give_their_cosines() {
		let n = 64;
		for dct in [true, false] {
			let mut transform = Transform::new(n, dct);
			for j in [0, 1, 2, 3, 7, 40] {
				let mut coef = vec![0.0; n];
				coef[j] = 1.0;
				let expected: Vec<f64> = (0..n)
					.map(|t| {
						let (t, nf) = (t as f64, n as f64);
						match (dct, j) {
							(true, _) => (PI * j as f64 * (2.0 * t + 1.0) / (2.0 * nf)).cos(),
							(false, 0) => 0.5,
							(false, 1) => {
								if (t as usize).is_multiple_of(2) {
									0.5
								} else {
									-0.5
								}
							}
							(false, _) => {
								let angle = 2.0 * PI * (j / 2) as f64 * t / nf;
								if j % 2 == 0 { angle.cos() } else { angle.sin() }
							}
						}
					})
					.collect();
				assert_close(transform.run(&coef).unwrap(), &expected, 1e-5);
			}
		}
	}

	#[test]
	fn transforms_match_the_direct_sums() {
		let mut seed = 0x1234_5678u32;
		for (n, dct) in [(2048, true), (4096, false), (512, true), (1024, false)] {
			let coef: Vec<f32> = (0..n)
				.map(|_| {
					seed = seed.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
					(seed >> 8) as f32 / 16_777_216.0 - 0.5
				})
				.collect();
			let expected = direct(&coef, dct);
			let mut transform = Transform::new(n, dct);
			assert_close(transform.run(&coef).unwrap(), &expected, 1e-3);
		}
	}

	// A DCT stereo block at 44100 Hz whose only coefficient is the first,
	// `dc`, in both channels.
	pub fn put_flat_block(writer: &mut BitWriter, mantissa: u32) {
		writer.put(2, 0);
		for _ in 0..2 {
			put_float(writer, 23, mantissa, false);
			put_float(writer, 0, 0, false);
			for _ in 0..25 {
				writer.put(8, 0);
			}
			// Four runs of 512 zero coefficients reach the end.
			for _ in 0..4 {
				writer.bit(true).put(4, 15).put(4, 0);
			}
		}
		writer.align32();
	}

	#[test]
	fn blocks_cross_fade_and_the_last_is_cut_to_the_decoded_size() {
		let mut decoder = AudioDecoder::new(44100, 2, true).unwrap();
		let mut writer = BitWriter::default();
		put_flat_block(&mut writer, 1);
		put_flat_block(&mut writer, 2);
		let mut out = Vec::new();
		let packet = AudioPacket {
			decoded_bytes: 7680 + 101,
			payload: &writer.bytes,
		};
		decoder.decode(packet, &mut out).unwrap();
		assert_eq!(out.len(), 3840 + 50);
		let unit = 2.0 / 2048f32.sqrt() / 32768.0;
		assert!(out[..3840].iter().all(|&v| (v - unit).abs() < 1e-9));
		for (i, &v) in out[3840..].iter().enumerate() {
			let expected = (unit * (256 - i) as f32 + 2.0 * unit * i as f32) / 256.0;
			assert!((v - expected).abs() < 1e-9, "{i}");
		}

		// A packet that runs out early adds nothing.
		let packet = AudioPacket {
			decoded_bytes: 7680 * 3,
			payload: &writer.bytes,
		};
		assert!(decoder.decode(packet, &mut out).is_err());
		assert_eq!(out.len(), 3890);
	}
}
