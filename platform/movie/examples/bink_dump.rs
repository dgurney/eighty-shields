//! Writes a Bink movie's decoded video or audio to standard output, in the
//! raw formats `ffmpeg -f rawvideo -pix_fmt yuv420p` and `ffmpeg -vn -f
//! f32le` write, so the two can be compared byte for byte:
//!
//!     bink_dump video <movie.bik>    visible Y, U, then V of each frame
//!     bink_dump audio <movie.bik>    the first track, interleaved f32le

use std::fs::File;
use std::io::{self, BufWriter, Write};
use std::process::ExitCode;

use civ3_movie::bink::{AudioDecoder, Reader, VideoDecoder};

fn main() -> ExitCode {
	let args: Vec<String> = std::env::args().collect();
	let (Some(mode), Some(path), 3) = (args.get(1), args.get(2), args.len()) else {
		eprintln!("usage: bink_dump video|audio <movie.bik>");
		return ExitCode::from(2);
	};
	match dump(mode, path) {
		Ok(()) => ExitCode::SUCCESS,
		Err(error) => {
			eprintln!("bink_dump: {path}: {error}");
			ExitCode::FAILURE
		}
	}
}

fn dump(mode: &str, path: &str) -> Result<(), Box<dyn std::error::Error>> {
	let mut reader = Reader::open(File::open(path)?)?;
	let header = reader.header();
	let frames = header.frames;
	let mut out = BufWriter::with_capacity(1 << 20, io::stdout().lock());
	match mode {
		"video" => {
			let mut video = VideoDecoder::new(
				header.width,
				header.height,
				header.revision,
				header.video_flags,
			)?;
			for number in 0..frames {
				let (_, packet) = reader.read_frame(number)?.split(0)?;
				if let Err(error) = video.decode(packet) {
					eprintln!("frame {number}: {error}");
				}
				for plane in [video.y(), video.u(), video.v()] {
					for row in 0..plane.height {
						out.write_all(plane.row(row))?;
					}
				}
			}
		}
		"audio" => {
			let track = header.tracks.first().ok_or("no audio track")?;
			let mut audio = AudioDecoder::new(track.rate(), track.channels(), track.dct())?;
			let mut samples = Vec::new();
			for number in 0..frames {
				let Some(packet) = reader.read_frame(number)?.split(0)?.0 else {
					continue;
				};
				samples.clear();
				if let Err(error) = audio.decode(packet, &mut samples) {
					eprintln!("audio in frame {number}: {error}");
				}
				for sample in &samples {
					out.write_all(&sample.to_le_bytes())?;
				}
			}
		}
		_ => return Err(format!("unknown mode {mode}").into()),
	}
	out.flush()?;
	Ok(())
}
