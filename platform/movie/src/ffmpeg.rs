// Owns FFmpeg handles and lends slices of decoded frames to the playback code.
use std::cell::Cell;
use std::ffi::{CStr, CString, c_char, c_int, c_void};
use std::fmt;
use std::marker::PhantomData;
use std::ptr::{self, NonNull};
use std::slice;

use ffmpeg_sys_next as av;

// How the platform's C ABI passes a va_list, as the bindings type a log
// callback's: x86-64 System V decays its one-element array to a pointer.
#[cfg(all(target_arch = "x86_64", not(windows)))]
type VaList = *mut av::__va_list_tag;
#[cfg(not(all(target_arch = "x86_64", not(windows))))]
type VaList = av::va_list;

unsafe extern "C" fn log_line(
	context: *mut c_void,
	level: c_int,
	format: *const c_char,
	args: VaList,
) {
	if level > av::AV_LOG_WARNING as c_int {
		return;
	}
	thread_local! {
		static PREFIX: Cell<c_int> = const { Cell::new(1) };
	}
	let mut line = [0 as c_char; 512];
	let mut prefix = PREFIX.get();
	// SAFETY: FFmpeg passes the message's format and arguments through, and
	// formats at most the line's size, NUL-terminated.
	let text = unsafe {
		av::av_log_format_line2(
			context,
			level,
			format,
			args,
			line.as_mut_ptr(),
			line.len() as c_int,
			&mut prefix,
		);
		CStr::from_ptr(line.as_ptr())
	};
	PREFIX.set(prefix);
	let text = text.to_bytes();
	let end = text
		.iter()
		.rposition(|&byte| byte != b'\n' && byte != b' ')
		.map_or(0, |i| i + 1);
	if end != 0 {
		civ3_core::log::log(
			civ3_core::log::Level::Warn,
			format_args!("ffmpeg: {}", String::from_utf8_lossy(&text[..end])),
		);
	}
}

// FFmpeg's warnings and errors go to the platform's log.
pub(crate) fn init_log() {
	static ONCE: std::sync::Once = std::sync::Once::new();
	// SAFETY: the callback has the signature FFmpeg calls it with.
	ONCE.call_once(|| unsafe { av::av_log_set_callback(Some(log_line)) });
}

// FFmpeg's version, as its build names it.
pub(crate) fn version() -> String {
	// SAFETY: FFmpeg returns a static NUL-terminated string.
	unsafe { CStr::from_ptr(av::av_version_info()) }
		.to_string_lossy()
		.into_owned()
}

#[derive(Clone, Copy, Debug)]
pub(crate) struct Error(i32);

impl Error {
	fn check(code: i32) -> Result<(), Self> {
		if code < 0 { Err(Self(code)) } else { Ok(()) }
	}

	pub fn is_eof(self) -> bool {
		self.0 == av::AVERROR_EOF
	}

	pub fn needs_packet(self) -> bool {
		self.0 == av::AVERROR(libc::EAGAIN)
	}
}

impl fmt::Display for Error {
	fn fmt(&self, out: &mut fmt::Formatter<'_>) -> fmt::Result {
		let mut buf = [0; av::AV_ERROR_MAX_STRING_SIZE as usize];
		// SAFETY: av_strerror writes a NUL-terminated string within the buffer.
		unsafe {
			av::av_strerror(self.0, buf.as_mut_ptr(), buf.len());
			write!(out, "{}", CStr::from_ptr(buf.as_ptr()).to_string_lossy())
		}
	}
}

pub(crate) struct Input(NonNull<av::AVFormatContext>);

impl Input {
	pub fn open(path: &[u8]) -> Result<Self, String> {
		// A ':' in the path cannot select a protocol. The Bink header already
		// describes each stream, so probing the packets would only decode ahead.
		let url = CString::new([b"file:", path].concat()).map_err(|error| error.to_string())?;
		let mut input = ptr::null_mut();
		// SAFETY: FFmpeg owns and initializes the context on success and frees it
		// on error. url outlives the call.
		unsafe {
			let bink = av::av_find_input_format(c"bink".as_ptr());
			if bink.is_null() {
				return Err("Bink demuxer unavailable".into());
			}
			Error::check(av::avformat_open_input(
				&mut input,
				url.as_ptr(),
				bink,
				ptr::null_mut(),
			))
			.map_err(|error| error.to_string())?;
			Ok(Self(NonNull::new(input).expect("opened FFmpeg input")))
		}
	}

	pub fn video(&self) -> Option<Stream<'_>> {
		self.stream(av::AVMediaType::AVMEDIA_TYPE_VIDEO)
	}

	pub fn audio(&self) -> Option<Stream<'_>> {
		self.stream(av::AVMediaType::AVMEDIA_TYPE_AUDIO)
	}

	fn stream(&self, kind: av::AVMediaType) -> Option<Stream<'_>> {
		// SAFETY: an opened input owns nb_streams entries and each owns its
		// codec parameters. They are borrowed for the lifetime of self.
		unsafe {
			let input = self.0.as_ref();
			(0..input.nb_streams).find_map(|index| {
				let stream = &**input.streams.add(index as usize);
				let codec = &*stream.codecpar;
				(codec.codec_type == kind).then_some(Stream { stream, codec })
			})
		}
	}

	pub fn read(&mut self, packet: &mut Packet) -> Result<(), Error> {
		// SAFETY: both handles are live and exclusively borrowed.
		unsafe {
			av::av_packet_unref(packet.0.as_ptr());
			Error::check(av::av_read_frame(self.0.as_ptr(), packet.0.as_ptr()))
		}
	}
}

impl Drop for Input {
	fn drop(&mut self) {
		// SAFETY: self owns the input exclusively.
		unsafe { av::avformat_close_input(&mut self.0.as_ptr()) };
	}
}

pub(crate) struct Stream<'a> {
	stream: &'a av::AVStream,
	codec: &'a av::AVCodecParameters,
}

pub(crate) struct VideoSpec {
	pub width: u32,
	pub height: u32,
	pub frames: u32,
	pub fps_num: u32,
	pub fps_den: u32,
}

impl Stream<'_> {
	pub fn video_spec(&self) -> Option<VideoSpec> {
		let spec = VideoSpec {
			width: self.codec.width.try_into().ok()?,
			height: self.codec.height.try_into().ok()?,
			frames: self.stream.duration.try_into().ok()?,
			// The demuxer's time base is one frame.
			fps_num: self.stream.time_base.den.try_into().ok()?,
			fps_den: self.stream.time_base.num.max(1) as u32,
		};
		(spec.width != 0 && spec.height != 0 && spec.frames != 0 && spec.fps_num != 0)
			.then_some(spec)
	}
}

pub(crate) struct Packet(NonNull<av::AVPacket>);

impl Packet {
	pub fn new() -> Result<Self, Error> {
		// SAFETY: a non-null allocation belongs to self.
		NonNull::new(unsafe { av::av_packet_alloc() })
			.map(Self)
			.ok_or(Error(av::AVERROR(libc::ENOMEM)))
	}

	pub fn index(&self) -> i32 {
		// SAFETY: the packet is live for the duration of this borrow.
		unsafe { self.0.as_ref().stream_index }
	}
}

impl Drop for Packet {
	fn drop(&mut self) {
		// SAFETY: self owns the packet exclusively.
		unsafe { av::av_packet_free(&mut self.0.as_ptr()) };
	}
}

pub(crate) struct Decoder {
	context: NonNull<av::AVCodecContext>,
	index: i32,
}

#[derive(Clone, Copy)]
pub(crate) struct AudioSpec {
	pub channels: u16,
	pub rate: u32,
}

impl Decoder {
	pub fn open(stream: Stream<'_>) -> Result<Self, String> {
		// SAFETY: the stream keeps its parameters alive. FFmpeg owns the static
		// codec descriptor and the resulting context belongs to decoder.
		unsafe {
			let codec = av::avcodec_find_decoder(stream.codec.codec_id);
			if codec.is_null() {
				let name = CStr::from_ptr(av::avcodec_get_name(stream.codec.codec_id));
				return Err(format!("no decoder for {}", name.to_string_lossy()));
			}
			let context = NonNull::new(av::avcodec_alloc_context3(codec)).ok_or("out of memory")?;
			let decoder = Self {
				context,
				index: stream.stream.index,
			};
			Error::check(av::avcodec_parameters_to_context(
				context.as_ptr(),
				stream.codec,
			))
			.and_then(|()| {
				Error::check(av::avcodec_open2(context.as_ptr(), codec, ptr::null_mut()))
			})
			.map_err(|error| {
				let name = CStr::from_ptr((*codec).name).to_string_lossy();
				format!("{name}: {error}")
			})?;
			Ok(decoder)
		}
	}

	pub fn index(&self) -> i32 {
		self.index
	}

	pub fn audio_spec(&self) -> Option<AudioSpec> {
		// SAFETY: the opened context is live for this borrow.
		let context = unsafe { self.context.as_ref() };
		let rate = u32::try_from(context.sample_rate).ok()?;
		let channels = context.ch_layout.nb_channels;
		// Bink 1 encodes only mono or stereo.
		(rate > 0 && matches!(channels, 1 | 2)).then_some(AudioSpec {
			channels: channels as u16,
			rate,
		})
	}

	pub fn send(&mut self, packet: &Packet) -> Result<(), Error> {
		// SAFETY: both handles are live. FFmpeg takes a reference if it needs to
		// keep the packet's data beyond this call.
		unsafe {
			Error::check(av::avcodec_send_packet(
				self.context.as_ptr(),
				packet.0.as_ptr(),
			))
		}
	}

	pub fn receive(&mut self, frame: &mut Frame) -> Result<(), Error> {
		// SAFETY: both handles are live and exclusively borrowed.
		unsafe {
			Error::check(av::avcodec_receive_frame(
				self.context.as_ptr(),
				frame.0.as_ptr(),
			))
		}
	}
}

impl Drop for Decoder {
	fn drop(&mut self) {
		// SAFETY: self owns the context exclusively.
		unsafe { av::avcodec_free_context(&mut self.context.as_ptr()) };
	}
}

pub(crate) struct Frame(NonNull<av::AVFrame>);

pub(crate) enum Samples<'a> {
	Packed(&'a [f32]),
	StereoPlanar(&'a [f32], &'a [f32]),
}

impl Frame {
	pub fn new() -> Result<Self, Error> {
		// SAFETY: a non-null allocation belongs to self.
		NonNull::new(unsafe { av::av_frame_alloc() })
			.map(Self)
			.ok_or(Error(av::AVERROR(libc::ENOMEM)))
	}

	pub fn clear(&mut self) {
		// SAFETY: no frame views can remain borrowed when clearing their owner.
		unsafe { av::av_frame_unref(self.0.as_ptr()) };
	}

	pub fn samples(&self, spec: AudioSpec) -> Option<Samples<'_>> {
		use av::AVSampleFormat::{AV_SAMPLE_FMT_FLT, AV_SAMPLE_FMT_FLTP};
		// SAFETY: a successfully decoded audio frame has initialized float
		// planes at extended_data, with nb_samples values per channel.
		unsafe {
			let frame = self.0.as_ref();
			let count = usize::try_from(frame.nb_samples).ok()?;
			if count == 0 || frame.ch_layout.nb_channels != i32::from(spec.channels) {
				return None;
			}
			match (frame.format, spec.channels) {
				(fmt, channels) if fmt == AV_SAMPLE_FMT_FLT as i32 => {
					Some(Samples::Packed(slice::from_raw_parts(
						(*frame.extended_data).cast(),
						count * usize::from(channels),
					)))
				}
				(fmt, 1) if fmt == AV_SAMPLE_FMT_FLTP as i32 => Some(Samples::Packed(
					slice::from_raw_parts((*frame.extended_data).cast(), count),
				)),
				(fmt, 2) if fmt == AV_SAMPLE_FMT_FLTP as i32 => Some(Samples::StereoPlanar(
					slice::from_raw_parts((*frame.extended_data).cast(), count),
					slice::from_raw_parts((*frame.extended_data.add(1)).cast(), count),
				)),
				_ => None,
			}
		}
	}

	pub fn picture(&self, spec: &VideoSpec) -> Option<Picture<'_>> {
		use av::AVPixelFormat::{AV_PIX_FMT_YUV420P, AV_PIX_FMT_YUVA420P};
		// SAFETY: the frame is live. Only picture dimensions and format are
		// read here, including when the frame has yet to decode successfully.
		let frame = unsafe { self.0.as_ref() };
		if frame.width != spec.width as i32
			|| frame.height != spec.height as i32
			|| (frame.format != AV_PIX_FMT_YUV420P as i32
				&& frame.format != AV_PIX_FMT_YUVA420P as i32)
		{
			return None;
		}
		let width = spec.width as usize;
		let plane = |index: usize, width| {
			let stride = frame.linesize[index] as isize;
			let data = NonNull::new(frame.data[index])?;
			(width <= stride.unsigned_abs()).then_some(Plane {
				data,
				stride,
				width,
				frame: PhantomData,
			})
		};
		Some(Picture {
			y: plane(0, width)?,
			u: plane(1, width.div_ceil(2))?,
			v: plane(2, width.div_ceil(2))?,
			height: spec.height as usize,
			full_range: frame.color_range == av::AVColorRange::AVCOL_RANGE_JPEG,
		})
	}
}

impl Drop for Frame {
	fn drop(&mut self) {
		// SAFETY: self owns the frame exclusively and its views have expired.
		unsafe { av::av_frame_free(&mut self.0.as_ptr()) };
	}
}

struct Plane<'a> {
	data: NonNull<u8>,
	stride: isize,
	width: usize,
	frame: PhantomData<&'a Frame>,
}

impl Plane<'_> {
	fn row(&self, y: usize) -> &[u8] {
		// SAFETY: Picture::row bounds the row number, the validated FFmpeg format
		// provides each plane at its signed stride, and only visible bytes are read.
		unsafe {
			slice::from_raw_parts(
				self.data.as_ptr().offset(y as isize * self.stride),
				self.width,
			)
		}
	}
}

pub(crate) struct Picture<'a> {
	y: Plane<'a>,
	u: Plane<'a>,
	v: Plane<'a>,
	height: usize,
	pub full_range: bool,
}

impl Picture<'_> {
	pub fn row(&self, y: usize) -> (&[u8], &[u8], &[u8]) {
		assert!(y < self.height);
		(self.y.row(y), self.u.row(y / 2), self.v.row(y / 2))
	}
}
