use std::ffi::CStr;
use std::ptr::{self, NonNull};
use std::time::{Duration, Instant};

use civ3_core::log::{Level, enabled, fatal, log};
use sdl3_sys::{
	gpu::*, pixels::*, properties::SDL_GetStringProperty, surface::SDL_CreateSurfaceFrom,
};

use crate::geometry::{Rect, Size};
use crate::presenter::{Frame, PresentResult};
use civ3_io::config::{Config, PresentMode};

use super::{
	Surface, Window, c_string, error, string,
	video::{Properties, rect},
};

// XRGB8888 words are uploaded directly to a B8G8R8A8 texture.
#[cfg(not(target_endian = "little"))]
compile_error!("the GPU presenter requires little-endian pixel storage");

#[repr(align(4))]
struct Spirv<const N: usize>([u8; N]);
// The shaders that build.rs writes (civ3-spirv's present module).
const VERT: &[u8] = include_bytes!(concat!(env!("OUT_DIR"), "/present.vert.spv"));
const FRAG: &[u8] = include_bytes!(concat!(env!("OUT_DIR"), "/present.frag.spv"));
static VERT_SHADER: Spirv<{ VERT.len() }> = Spirv(*include_bytes!(concat!(
	env!("OUT_DIR"),
	"/present.vert.spv"
)));
static FRAG_SHADER: Spirv<{ FRAG.len() }> = Spirv(*include_bytes!(concat!(
	env!("OUT_DIR"),
	"/present.frag.spv"
)));
const METAL: &str = concat!(include_str!("../../../../shaders/present.metal"), "\0");

pub struct Gpu {
	device: NonNull<SDL_GPUDevice>,
	claimed: Option<Window>,
	pipeline: *mut SDL_GPUGraphicsPipeline,
	sampler: *mut SDL_GPUSampler,
	screen: *mut SDL_GPUTexture,
	upload_buffer: *mut SDL_GPUTransferBuffer,
	format: SDL_GPUTextureFormat,
	#[cfg(feature = "debug-overlay")]
	overlay_ready: bool,
	failures: u32,
}

impl Gpu {
	pub fn new(window: Window, config: &Config, driver: &str) -> Option<Self> {
		let props = Properties::new();
		props.boolean(SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
		props.boolean(SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN, true);
		// Prefer the integrated GPU for one triangle per frame.
		props.boolean(SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, true);
		props.boolean(
			SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN,
			std::env::var_os("CIV3R_GPU_DEBUG").is_some(),
		);
		if !driver.is_empty() {
			let driver = c_string(driver);
			props.string(SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, &driver);
		} else if cfg!(target_vendor = "apple") {
			// MoltenVK can report a 4294967295-pixel offscreen swapchain.
			props.string(SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, c"metal");
		}
		let Some(device) = NonNull::new(unsafe { SDL_CreateGPUDeviceWithProperties(props.0) })
		else {
			log(Level::Warn, format_args!("SDL_GPU: no device: {}", error()));
			return None;
		};
		let mut gpu = Self {
			device,
			claimed: None,
			pipeline: ptr::null_mut(),
			sampler: ptr::null_mut(),
			screen: ptr::null_mut(),
			upload_buffer: ptr::null_mut(),
			format: SDL_GPU_TEXTUREFORMAT_INVALID,
			#[cfg(feature = "debug-overlay")]
			overlay_ready: false,
			failures: 0,
		};
		gpu.init(window, config).then_some(gpu)
	}

	fn init(&mut self, window: Window, config: &Config) -> bool {
		let device = self.device.as_ptr();
		// Set before claiming: the swapchain is sized with this requirement.
		let frames = config.frames_in_flight as u32;
		unsafe { SDL_SetGPUAllowedFramesInFlight(device, frames) };
		if !unsafe { SDL_ClaimWindowForGPUDevice(device, window.raw()) } {
			log(
				Level::Warn,
				format_args!("SDL_GPU: cannot present to the window: {}", error()),
			);
			return false;
		}
		self.claimed = Some(window);

		let modes: &[SDL_GPUPresentMode] = match config.present_mode {
			PresentMode::Vsync => &[],
			PresentMode::Immediate => &[SDL_GPU_PRESENTMODE_IMMEDIATE, SDL_GPU_PRESENTMODE_MAILBOX],
			PresentMode::Auto | PresentMode::Mailbox => &[SDL_GPU_PRESENTMODE_MAILBOX],
		};
		let mut mode = modes
			.iter()
			.copied()
			.find(|&mode| unsafe { SDL_WindowSupportsGPUPresentMode(device, window.raw(), mode) })
			.unwrap_or(SDL_GPU_PRESENTMODE_VSYNC);
		if !unsafe {
			SDL_SetGPUSwapchainParameters(
				device,
				window.raw(),
				SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
				mode,
			)
		} {
			log(
				Level::Warn,
				format_args!("SDL_GPU: present mode {}: {}", mode_name(mode), error()),
			);
			mode = SDL_GPU_PRESENTMODE_VSYNC;
		}
		self.format = unsafe { SDL_GetGPUSwapchainTextureFormat(device, window.raw()) };
		let vertex = self.shader(SDL_GPU_SHADERSTAGE_VERTEX);
		let fragment = self.shader(SDL_GPU_SHADERSTAGE_FRAGMENT);
		if !vertex.is_null() && !fragment.is_null() {
			let target = SDL_GPUColorTargetDescription {
				format: self.format,
				..Default::default()
			};
			let info = SDL_GPUGraphicsPipelineCreateInfo {
				vertex_shader: vertex,
				fragment_shader: fragment,
				primitive_type: SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
				rasterizer_state: SDL_GPURasterizerState {
					fill_mode: SDL_GPU_FILLMODE_FILL,
					cull_mode: SDL_GPU_CULLMODE_NONE,
					..Default::default()
				},
				target_info: SDL_GPUGraphicsPipelineTargetInfo {
					color_target_descriptions: &target,
					num_color_targets: 1,
					..Default::default()
				},
				..Default::default()
			};
			self.pipeline = unsafe { SDL_CreateGPUGraphicsPipeline(device, &info) };
		}
		for shader in [vertex, fragment] {
			if !shader.is_null() {
				unsafe { SDL_ReleaseGPUShader(device, shader) };
			}
		}
		if self.pipeline.is_null() {
			log(
				Level::Warn,
				format_args!("SDL_GPU: presentation pipeline: {}", error()),
			);
			return false;
		}

		let info = SDL_GPUSamplerCreateInfo {
			min_filter: SDL_GPU_FILTER_LINEAR,
			mag_filter: SDL_GPU_FILTER_LINEAR,
			mipmap_mode: SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
			address_mode_u: SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
			address_mode_v: SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
			address_mode_w: SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
			..Default::default()
		};
		self.sampler = unsafe { SDL_CreateGPUSampler(device, &info) };
		if self.sampler.is_null() {
			log(Level::Warn, format_args!("SDL_GPU: sampler: {}", error()));
			return false;
		}

		let api = format!(
			"SDL_GPU {}",
			string(unsafe { SDL_GetGPUDeviceDriver(device) })
		);
		let props = unsafe { SDL_GetGPUDeviceProperties(device) };
		let driver = [
			SDL_PROP_GPU_DEVICE_NAME_STRING,
			SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING,
			SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING,
		]
		.into_iter()
		.map(|name| string(unsafe { SDL_GetStringProperty(props, name, c"".as_ptr()) }))
		.filter(|name| !name.is_empty())
		.collect::<Vec<_>>()
		.join(" ");
		let unit = if frames == 1 { "frame" } else { "frames" };
		let mode = format!("{}, {frames} {unit} in flight", mode_name(mode));
		let name = if driver.is_empty() {
			"unknown GPU"
		} else {
			&driver
		};
		log(
			Level::Info,
			format_args!("presentation: {api} on {name}, {mode}"),
		);
		#[cfg(feature = "debug-overlay")]
		{
			crate::overlay::register_display();
			unsafe {
				civ3_overlay::init_gpu(
					window.raw(),
					device,
					self.format,
					civ3_overlay::Presenter {
						api,
						device: driver,
						mode,
					},
				);
			}
			self.overlay_ready = true;
		}
		true
	}

	fn shader(&self, stage: SDL_GPUShaderStage) -> *mut SDL_GPUShader {
		let device = self.device.as_ptr();
		let formats = unsafe { SDL_GetGPUShaderFormats(device) };
		let vertex = stage == SDL_GPU_SHADERSTAGE_VERTEX;
		let (code, entrypoint, format): (&[u8], &CStr, _) =
			if (formats & SDL_GPU_SHADERFORMAT_SPIRV).0 != 0 {
				(
					if vertex {
						&VERT_SHADER.0
					} else {
						&FRAG_SHADER.0
					},
					c"main",
					SDL_GPU_SHADERFORMAT_SPIRV,
				)
			} else if (formats & SDL_GPU_SHADERFORMAT_MSL).0 != 0 {
				(
					&METAL.as_bytes()[..METAL.len() - 1],
					if vertex { c"present_vs" } else { c"present_fs" },
					SDL_GPU_SHADERFORMAT_MSL,
				)
			} else {
				log(Level::Warn, format_args!("no shaders for this GPU driver"));
				return ptr::null_mut();
			};
		let info = SDL_GPUShaderCreateInfo {
			code_size: code.len(),
			code: code.as_ptr(),
			entrypoint: entrypoint.as_ptr(),
			format,
			stage,
			num_samplers: u32::from(!vertex),
			num_uniform_buffers: u32::from(!vertex),
			..Default::default()
		};
		unsafe { SDL_CreateGPUShader(device, &info) }
	}

	fn texture(
		&self,
		size: Size,
		format: SDL_GPUTextureFormat,
		usage: SDL_GPUTextureUsageFlags,
	) -> *mut SDL_GPUTexture {
		let info = SDL_GPUTextureCreateInfo {
			r#type: SDL_GPU_TEXTURETYPE_2D,
			format,
			usage,
			width: size.width,
			height: size.height,
			layer_count_or_depth: 1,
			num_levels: 1,
			..Default::default()
		};
		unsafe { SDL_CreateGPUTexture(self.device.as_ptr(), &info) }
	}

	fn transfer_buffer(
		&self,
		size: Size,
		usage: SDL_GPUTransferBufferUsage,
	) -> *mut SDL_GPUTransferBuffer {
		let info = SDL_GPUTransferBufferCreateInfo {
			usage,
			size: size.width * size.height * 4,
			..Default::default()
		};
		unsafe { SDL_CreateGPUTransferBuffer(self.device.as_ptr(), &info) }
	}

	pub fn resize(&mut self, size: Size) {
		self.release_framebuffer();
		self.screen = self.texture(
			size,
			SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
			SDL_GPU_TEXTUREUSAGE_SAMPLER,
		);
		self.upload_buffer = self.transfer_buffer(size, SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD);
		if self.screen.is_null() || self.upload_buffer.is_null() {
			fatal(format_args!(
				"SDL_GPU screen texture {}x{}: {}",
				size.width,
				size.height,
				error()
			));
		}
	}

	fn release_framebuffer(&self) {
		let device = self.device.as_ptr();
		unsafe {
			if !self.screen.is_null() {
				SDL_ReleaseGPUTexture(device, self.screen);
			}
			if !self.upload_buffer.is_null() {
				SDL_ReleaseGPUTransferBuffer(device, self.upload_buffer);
			}
		}
	}

	pub fn present(&mut self, frame: &Frame<'_>) -> PresentResult {
		let start = Instant::now();
		let cmd = unsafe { SDL_AcquireGPUCommandBuffer(self.device.as_ptr()) };
		if cmd.is_null() {
			return self.fail("SDL_AcquireGPUCommandBuffer");
		}
		let (mut target, mut width, mut height) = (ptr::null_mut(), 0, 0);
		// A full swapchain or a minimized window leaves the damage pending.
		let ready = unsafe {
			SDL_AcquireGPUSwapchainTexture(
				cmd,
				self.claimed.unwrap().raw(),
				&mut target,
				&mut width,
				&mut height,
			)
		};
		if !ready || target.is_null() {
			unsafe { SDL_CancelGPUCommandBuffer(cmd) };
			return if ready {
				PresentResult::Busy
			} else {
				self.fail("SDL_AcquireGPUSwapchainTexture")
			};
		}
		let acquired = Instant::now();
		self.upload(cmd, frame);
		let overlay = crate::overlay::build(frame.damage);
		#[cfg(feature = "debug-overlay")]
		if overlay {
			unsafe { civ3_overlay::prepare_gpu(cmd) };
		}
		let uploaded = Instant::now();
		self.draw(cmd, target, width as i32, height as i32, frame, overlay);
		if !unsafe { SDL_SubmitGPUCommandBuffer(cmd) } {
			return self.fail("SDL_SubmitGPUCommandBuffer");
		}
		let end = Instant::now();
		if end - start > Duration::from_millis(4) && enabled(Level::Debug) {
			let ms = |d: Duration| d.as_secs_f64() * 1000.0;
			let damage = frame.damage.unwrap_or_default();
			log(
				Level::Debug,
				format_args!(
					"present took {:.2} ms: acquire {:.2}, upload {:.2} ({}x{}), draw and submit {:.2}",
					ms(end - start),
					ms(acquired - start),
					ms(uploaded - acquired),
					damage.width(),
					damage.height(),
					ms(end - uploaded),
				),
			);
		}
		PresentResult::Presented
	}

	fn fail(&mut self, what: &str) -> PresentResult {
		if self.failures < 8 {
			log(Level::Warn, format_args!("{what}: {}", error()));
			self.failures += 1;
		}
		PresentResult::Failed
	}

	fn upload(&self, cmd: *mut SDL_GPUCommandBuffer, frame: &Frame<'_>) {
		let Some(area) = frame.damage else {
			return;
		};
		let width = frame.layout.screen.width as usize;
		let row = area.width() as usize;
		let device = self.device.as_ptr();
		// Cycling gets a fresh transfer buffer while an upload is in flight.
		let dst =
			unsafe { SDL_MapGPUTransferBuffer(device, self.upload_buffer, true) }.cast::<u32>();
		if dst.is_null() {
			fatal(format_args!("SDL_MapGPUTransferBuffer: {}", error()));
		}
		for (y, src_y) in (area.top..area.bottom).enumerate() {
			let offset = src_y as usize * width + area.left as usize;
			let source = &frame.pixels[offset..offset + row];
			// SAFETY: the upload buffer holds a full screen and area is clipped
			// to it. SDL stops using this mapping when it is unmapped below.
			unsafe { ptr::copy_nonoverlapping(source.as_ptr(), dst.add(y * row), row) };
		}
		let transfer = SDL_GPUTextureTransferInfo {
			transfer_buffer: self.upload_buffer,
			pixels_per_row: row as u32,
			rows_per_layer: area.height() as u32,
			..Default::default()
		};
		let region = texture_region(self.screen, area);
		unsafe {
			SDL_UnmapGPUTransferBuffer(device, self.upload_buffer);
			let copy = SDL_BeginGPUCopyPass(cmd);
			// Keep the part of the screen texture outside the damage.
			SDL_UploadToGPUTexture(copy, &transfer, &region, false);
			SDL_EndGPUCopyPass(copy);
		}
	}

	fn draw(
		&self,
		cmd: *mut SDL_GPUCommandBuffer,
		target: *mut SDL_GPUTexture,
		width: i32,
		height: i32,
		frame: &Frame<'_>,
		overlay: bool,
	) {
		let color = SDL_GPUColorTargetInfo {
			texture: target,
			clear_color: SDL_FColor {
				r: 0.0,
				g: 0.0,
				b: 0.0,
				a: 1.0,
				..Default::default()
			},
			load_op: SDL_GPU_LOADOP_CLEAR,
			store_op: SDL_GPU_STOREOP_STORE,
			..Default::default()
		};
		// SAFETY: cmd owns the pass; textures and pipeline outlive command recording.
		unsafe {
			let pass = SDL_BeginGPURenderPass(cmd, &color, 1, ptr::null());
			let area = frame.layout.rect(width, height);
			if !area.empty() {
				let dst = rect(area);
				let viewport = SDL_GPUViewport {
					x: dst.x as f32,
					y: dst.y as f32,
					w: dst.w as f32,
					h: dst.h as f32,
					min_depth: 0.0,
					max_depth: 1.0,
					..Default::default()
				};
				SDL_SetGPUViewport(pass, &viewport);
				SDL_SetGPUScissor(pass, &dst);
				SDL_BindGPUGraphicsPipeline(pass, self.pipeline);
				let binding = SDL_GPUTextureSamplerBinding {
					texture: self.screen,
					sampler: self.sampler,
					..Default::default()
				};
				SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
				let size = frame.layout.screen;
				// The SPIR-V and MSL shaders take two consecutive ivec4s.
				let params = [
					dst.x,
					dst.y,
					dst.w,
					dst.h,
					size.width as i32,
					size.height as i32,
					0,
					0,
				];
				SDL_PushGPUFragmentUniformData(
					cmd,
					0,
					params.as_ptr().cast(),
					std::mem::size_of_val(&params) as u32,
				);
				SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
			}
			if overlay {
				#[cfg(feature = "debug-overlay")]
				civ3_overlay::render_gpu(pass);
			}
			SDL_EndGPURenderPass(pass);
		}
	}

	pub fn capture(&self, frame: &Frame<'_>, width: i32, height: i32) -> Option<Vec<u8>> {
		let device = self.device.as_ptr();
		let size = Size {
			width: width as u32,
			height: height as u32,
		};
		// Reuse the swapchain pipeline and layout on a target in the same format.
		let texture = self.texture(size, self.format, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
		let buffer = self.transfer_buffer(size, SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD);
		let pixels = if !texture.is_null() && !buffer.is_null() {
			self.capture_pixels(frame, size, texture, buffer)
		} else {
			None
		};
		unsafe {
			if !buffer.is_null() {
				SDL_ReleaseGPUTransferBuffer(device, buffer);
			}
			if !texture.is_null() {
				SDL_ReleaseGPUTexture(device, texture);
			}
		}
		pixels
	}

	fn capture_pixels(
		&self,
		frame: &Frame<'_>,
		size: Size,
		texture: *mut SDL_GPUTexture,
		buffer: *mut SDL_GPUTransferBuffer,
	) -> Option<Vec<u8>> {
		let device = self.device.as_ptr();
		let cmd = unsafe { SDL_AcquireGPUCommandBuffer(device) };
		if cmd.is_null() {
			return None;
		}
		self.upload(cmd, frame);
		self.draw(
			cmd,
			texture,
			size.width as i32,
			size.height as i32,
			frame,
			false,
		);
		let region = texture_region(texture, size.rect());
		let transfer = SDL_GPUTextureTransferInfo {
			transfer_buffer: buffer,
			pixels_per_row: size.width,
			rows_per_layer: size.height,
			..Default::default()
		};
		// SAFETY: command references are live until submitted; the fence
		// completes the download before we map the CPU-readable transfer.
		unsafe {
			let copy = SDL_BeginGPUCopyPass(cmd);
			SDL_DownloadFromGPUTexture(copy, &region, &transfer);
			SDL_EndGPUCopyPass(copy);
			let fence = NonNull::new(SDL_SubmitGPUCommandBufferAndAcquireFence(cmd))?.as_ptr();
			let done = SDL_WaitForGPUFences(device, true, &fence, 1);
			SDL_ReleaseGPUFence(device, fence);
			if !done {
				return None;
			}
			let pixels = NonNull::new(SDL_MapGPUTransferBuffer(device, buffer, false))?;
			let format = if self.format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM {
				SDL_PIXELFORMAT_BGRX32
			} else {
				SDL_PIXELFORMAT_RGBX32
			};
			let surface = Surface::new(SDL_CreateSurfaceFrom(
				size.width as i32,
				size.height as i32,
				format,
				pixels.as_ptr(),
				(size.width * 4) as i32,
			));
			let rgb = surface.and_then(|surface| surface.rgb());
			SDL_UnmapGPUTransferBuffer(device, buffer);
			rgb
		}
	}
}

impl Drop for Gpu {
	fn drop(&mut self) {
		let device = self.device.as_ptr();
		#[cfg(feature = "debug-overlay")]
		if self.overlay_ready {
			crate::overlay::shutdown();
		}
		self.release_framebuffer();
		unsafe {
			if !self.sampler.is_null() {
				SDL_ReleaseGPUSampler(device, self.sampler);
			}
			if !self.pipeline.is_null() {
				SDL_ReleaseGPUGraphicsPipeline(device, self.pipeline);
			}
			if let Some(window) = self.claimed {
				SDL_ReleaseWindowFromGPUDevice(device, window.raw());
			}
			SDL_DestroyGPUDevice(device);
		}
	}
}

fn texture_region(texture: *mut SDL_GPUTexture, area: Rect) -> SDL_GPUTextureRegion {
	SDL_GPUTextureRegion {
		texture,
		x: area.left as u32,
		y: area.top as u32,
		w: area.width() as u32,
		h: area.height() as u32,
		d: 1,
		..Default::default()
	}
}

fn mode_name(mode: SDL_GPUPresentMode) -> &'static str {
	match mode {
		SDL_GPU_PRESENTMODE_VSYNC => "vsync",
		SDL_GPU_PRESENTMODE_MAILBOX => "mailbox",
		SDL_GPU_PRESENTMODE_IMMEDIATE => "immediate",
		_ => "?",
	}
}
