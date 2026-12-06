use std::collections::HashMap;
use std::ffi::CStr;
use std::mem::offset_of;
use std::ptr;

use bytemuck::{Pod, Zeroable, cast_slice};
use egui::TextureId;
use egui::epaint::{ImageDelta, Primitive};
use sdl3_sys::everything::*;

use super::{Frame, error, texture_bytes};

#[repr(align(4))]
struct Spirv<const N: usize>([u8; N]);
// CMake's compiled shaders, which build.rs copies (empty in a build without
// them).
static VERT_SHADER: Spirv<{ include_bytes!(concat!(env!("OUT_DIR"), "/overlay.vert.spv")).len() }> =
	Spirv(*include_bytes!(concat!(
		env!("OUT_DIR"),
		"/overlay.vert.spv"
	)));
static FRAG_SHADER: Spirv<{ include_bytes!(concat!(env!("OUT_DIR"), "/overlay.frag.spv")).len() }> =
	Spirv(*include_bytes!(concat!(
		env!("OUT_DIR"),
		"/overlay.frag.spv"
	)));
const METAL: &str = concat!(include_str!("../../../../shaders/overlay.metal"), "\0");

#[repr(C)]
#[derive(Clone, Copy, Pod, Zeroable)]
struct Vertex {
	pos: [f32; 2],
	uv: [f32; 2],
	color: [u8; 4],
}

struct Draw {
	clip: SDL_Rect,
	texture: TextureId,
	count: u32,
	first: u32,
	vertex: i32,
}

#[derive(Default)]
struct Buffer {
	raw: *mut SDL_GPUBuffer,
	capacity: u32,
}

pub(crate) struct Gpu {
	device: *mut SDL_GPUDevice,
	pipeline: *mut SDL_GPUGraphicsPipeline,
	sampler: *mut SDL_GPUSampler,
	textures: HashMap<TextureId, *mut SDL_GPUTexture>,
	vertex_buffer: Buffer,
	index_buffer: Buffer,
	transfer: *mut SDL_GPUTransferBuffer,
	transfer_capacity: u32,
	vertices: Vec<Vertex>,
	indices: Vec<u32>,
	draws: Vec<Draw>,
	pixels: [i32; 2],
	warned: bool,
}

impl Gpu {
	pub fn new(device: *mut SDL_GPUDevice, format: SDL_GPUTextureFormat) -> Result<Self, String> {
		let mut gpu = Self {
			device,
			pipeline: ptr::null_mut(),
			sampler: ptr::null_mut(),
			textures: HashMap::new(),
			vertex_buffer: Buffer::default(),
			index_buffer: Buffer::default(),
			transfer: ptr::null_mut(),
			transfer_capacity: 0,
			vertices: Vec::new(),
			indices: Vec::new(),
			draws: Vec::new(),
			pixels: [0; 2],
			warned: false,
		};
		gpu.pipeline = pipeline(device, format)?;
		let sampler = SDL_GPUSamplerCreateInfo {
			min_filter: SDL_GPU_FILTER_LINEAR,
			mag_filter: SDL_GPU_FILTER_LINEAR,
			address_mode_u: SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
			address_mode_v: SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
			address_mode_w: SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
			..Default::default()
		};
		gpu.sampler = unsafe { SDL_CreateGPUSampler(device, &sampler) };
		if gpu.sampler.is_null() {
			return Err(error());
		}
		Ok(gpu)
	}

	fn ensure_transfer(&mut self, size: u32) -> bool {
		if size <= self.transfer_capacity {
			return true;
		}
		let capacity = size.next_power_of_two();
		let info = SDL_GPUTransferBufferCreateInfo {
			usage: SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
			size: capacity,
			..Default::default()
		};
		let transfer = unsafe { SDL_CreateGPUTransferBuffer(self.device, &info) };
		if transfer.is_null() {
			return false;
		}
		if !self.transfer.is_null() {
			unsafe { SDL_ReleaseGPUTransferBuffer(self.device, self.transfer) };
		}
		self.transfer = transfer;
		self.transfer_capacity = capacity;
		true
	}

	fn texture(
		&mut self,
		cmd: *mut SDL_GPUCommandBuffer,
		id: TextureId,
		delta: &ImageDelta,
	) -> bool {
		let [w, h] = delta.image.size().map(|n| n as u32);
		let bytes = texture_bytes(delta, true);
		if !self.ensure_transfer(bytes.len() as u32) {
			return false;
		}
		let data =
			unsafe { SDL_MapGPUTransferBuffer(self.device, self.transfer, true) }.cast::<u8>();
		if data.is_null() {
			return false;
		}
		unsafe {
			ptr::copy_nonoverlapping(bytes.as_ptr(), data, bytes.len());
			SDL_UnmapGPUTransferBuffer(self.device, self.transfer);
		}
		let (texture, [x, y]) = if let Some(pos) = delta.pos {
			(self.textures[&id], pos.map(|n| n as u32))
		} else {
			let info = SDL_GPUTextureCreateInfo {
				r#type: SDL_GPU_TEXTURETYPE_2D,
				format: SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
				usage: SDL_GPU_TEXTUREUSAGE_SAMPLER,
				width: w,
				height: h,
				layer_count_or_depth: 1,
				num_levels: 1,
				..Default::default()
			};
			let texture = unsafe { SDL_CreateGPUTexture(self.device, &info) };
			if texture.is_null() {
				return false;
			}
			if let Some(old) = self.textures.insert(id, texture) {
				unsafe { SDL_ReleaseGPUTexture(self.device, old) };
			}
			(texture, [0; 2])
		};
		let source = SDL_GPUTextureTransferInfo {
			transfer_buffer: self.transfer,
			..Default::default()
		};
		let region = SDL_GPUTextureRegion {
			texture,
			x,
			y,
			w,
			h,
			d: 1,
			..Default::default()
		};
		unsafe {
			let pass = SDL_BeginGPUCopyPass(cmd);
			// A partial atlas update must preserve the pixels outside the patch.
			SDL_UploadToGPUTexture(pass, &source, &region, false);
			SDL_EndGPUCopyPass(pass);
		}
		true
	}

	pub fn prepare(&mut self, cmd: *mut SDL_GPUCommandBuffer, frame: &mut Frame) {
		self.draws.clear();
		if !self.upload(cmd, frame) && !self.warned {
			self.warned = true;
			crate::overlay::render_warning(&error());
		}
	}

	fn upload(&mut self, cmd: *mut SDL_GPUCommandBuffer, frame: &mut Frame) -> bool {
		while let Some((id, delta)) = frame.updates.front() {
			if !self.texture(cmd, *id, delta) {
				return false;
			}
			frame.updates.pop_front();
		}
		self.vertices.clear();
		self.indices.clear();
		let [width, height] = frame.pixels;
		let scale = [
			2.0 * frame.scale / width as f32,
			2.0 * frame.scale / height as f32,
		];
		for mesh in &frame.meshes {
			let Primitive::Mesh(data) = &mesh.primitive else {
				continue;
			};
			let clip = frame.clip(mesh.clip_rect);
			if clip.w == 0 || clip.h == 0 || data.indices.is_empty() {
				continue;
			}
			self.draws.push(Draw {
				clip,
				texture: data.texture_id,
				count: data.indices.len() as u32,
				first: self.indices.len() as u32,
				vertex: self.vertices.len() as i32,
			});
			self.vertices.extend(data.vertices.iter().map(|v| Vertex {
				pos: [v.pos.x * scale[0] - 1.0, 1.0 - v.pos.y * scale[1]],
				uv: [v.uv.x, v.uv.y],
				color: v.color.to_array(),
			}));
			self.indices.extend_from_slice(&data.indices);
		}
		self.pixels = frame.pixels;
		if self.draws.is_empty() {
			return true;
		}
		if !self.upload_meshes(cmd) {
			self.draws.clear();
			return false;
		}
		true
	}

	fn upload_meshes(&mut self, cmd: *mut SDL_GPUCommandBuffer) -> bool {
		let v_size = (self.vertices.len() * size_of::<Vertex>()) as u32;
		let i_size = (self.indices.len() * size_of::<u32>()) as u32;
		if !self.ensure_transfer(v_size + i_size)
			|| !self
				.vertex_buffer
				.ensure(self.device, SDL_GPU_BUFFERUSAGE_VERTEX, v_size)
			|| !self
				.index_buffer
				.ensure(self.device, SDL_GPU_BUFFERUSAGE_INDEX, i_size)
		{
			return false;
		}
		let data =
			unsafe { SDL_MapGPUTransferBuffer(self.device, self.transfer, true) }.cast::<u8>();
		if data.is_null() {
			return false;
		}
		unsafe {
			ptr::copy_nonoverlapping(cast_slice(&self.vertices).as_ptr(), data, v_size as usize);
			ptr::copy_nonoverlapping(
				cast_slice(&self.indices).as_ptr(),
				data.add(v_size as usize),
				i_size as usize,
			);
			SDL_UnmapGPUTransferBuffer(self.device, self.transfer);
			let pass = SDL_BeginGPUCopyPass(cmd);
			for (offset, buffer, size) in [
				(0, self.vertex_buffer.raw, v_size),
				(v_size, self.index_buffer.raw, i_size),
			] {
				let source = SDL_GPUTransferBufferLocation {
					transfer_buffer: self.transfer,
					offset,
				};
				let region = SDL_GPUBufferRegion {
					buffer,
					offset: 0,
					size,
				};
				SDL_UploadToGPUBuffer(pass, &source, &region, true);
			}
			SDL_EndGPUCopyPass(pass);
		}
		true
	}

	pub fn draw(&mut self, pass: *mut SDL_GPURenderPass, frame: &mut Frame) {
		if !self.draws.is_empty() {
			// The game quad has a letterboxed viewport and scissor.
			let viewport = SDL_GPUViewport {
				x: 0.0,
				y: 0.0,
				w: self.pixels[0] as f32,
				h: self.pixels[1] as f32,
				min_depth: 0.0,
				max_depth: 1.0,
			};
			let vertex = SDL_GPUBufferBinding {
				buffer: self.vertex_buffer.raw,
				offset: 0,
			};
			let index = SDL_GPUBufferBinding {
				buffer: self.index_buffer.raw,
				offset: 0,
			};
			unsafe {
				SDL_SetGPUViewport(pass, &viewport);
				SDL_BindGPUGraphicsPipeline(pass, self.pipeline);
				SDL_BindGPUVertexBuffers(pass, 0, &vertex, 1);
				SDL_BindGPUIndexBuffer(pass, &index, SDL_GPU_INDEXELEMENTSIZE_32BIT);
				for draw in &self.draws {
					let binding = SDL_GPUTextureSamplerBinding {
						texture: self.textures[&draw.texture],
						sampler: self.sampler,
					};
					SDL_SetGPUScissor(pass, &draw.clip);
					SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
					SDL_DrawGPUIndexedPrimitives(pass, draw.count, 1, draw.first, draw.vertex, 0);
				}
			}
		}
		for id in frame.free.drain(..) {
			if let Some(texture) = self.textures.remove(&id) {
				unsafe { SDL_ReleaseGPUTexture(self.device, texture) };
			}
		}
	}
}

impl Buffer {
	fn ensure(
		&mut self,
		device: *mut SDL_GPUDevice,
		usage: SDL_GPUBufferUsageFlags,
		size: u32,
	) -> bool {
		if size <= self.capacity {
			return true;
		}
		let capacity = size.next_power_of_two();
		let info = SDL_GPUBufferCreateInfo {
			usage,
			size: capacity,
			..Default::default()
		};
		let buffer = unsafe { SDL_CreateGPUBuffer(device, &info) };
		if buffer.is_null() {
			return false;
		}
		if !self.raw.is_null() {
			unsafe { SDL_ReleaseGPUBuffer(device, self.raw) };
		}
		self.raw = buffer;
		self.capacity = capacity;
		true
	}
}

impl Drop for Gpu {
	fn drop(&mut self) {
		// SDL defers release until queued GPU work that refers to a resource ends.
		unsafe {
			for (_, texture) in self.textures.drain() {
				SDL_ReleaseGPUTexture(self.device, texture);
			}
			if !self.pipeline.is_null() {
				SDL_ReleaseGPUGraphicsPipeline(self.device, self.pipeline);
			}
			if !self.sampler.is_null() {
				SDL_ReleaseGPUSampler(self.device, self.sampler);
			}
			if !self.transfer.is_null() {
				SDL_ReleaseGPUTransferBuffer(self.device, self.transfer);
			}
			if !self.vertex_buffer.raw.is_null() {
				SDL_ReleaseGPUBuffer(self.device, self.vertex_buffer.raw);
			}
			if !self.index_buffer.raw.is_null() {
				SDL_ReleaseGPUBuffer(self.device, self.index_buffer.raw);
			}
		}
	}
}

fn pipeline(
	device: *mut SDL_GPUDevice,
	target_format: SDL_GPUTextureFormat,
) -> Result<*mut SDL_GPUGraphicsPipeline, String> {
	let formats = unsafe { SDL_GetGPUShaderFormats(device) };
	let spirv = formats.0 & SDL_GPU_SHADERFORMAT_SPIRV.0 != 0;
	let format = if spirv {
		SDL_GPU_SHADERFORMAT_SPIRV
	} else {
		SDL_GPU_SHADERFORMAT_MSL
	};
	let shader = |code: &[u8], entry: &CStr, stage, num_samplers| {
		let info = SDL_GPUShaderCreateInfo {
			code_size: code.len(),
			code: code.as_ptr(),
			entrypoint: entry.as_ptr(),
			format,
			stage,
			num_samplers,
			..Default::default()
		};
		unsafe { SDL_CreateGPUShader(device, &info) }
	};
	let msl = &METAL.as_bytes()[..METAL.len() - 1];
	let vertex = shader(
		if spirv { &VERT_SHADER.0 } else { msl },
		if spirv { c"main" } else { c"overlay_vs" },
		SDL_GPU_SHADERSTAGE_VERTEX,
		0,
	);
	if vertex.is_null() {
		return Err(error());
	}
	let fragment = shader(
		if spirv { &FRAG_SHADER.0 } else { msl },
		if spirv { c"main" } else { c"overlay_fs" },
		SDL_GPU_SHADERSTAGE_FRAGMENT,
		1,
	);
	if fragment.is_null() {
		let message = error();
		unsafe { SDL_ReleaseGPUShader(device, vertex) };
		return Err(message);
	}
	let buffer = SDL_GPUVertexBufferDescription {
		pitch: size_of::<Vertex>() as u32,
		input_rate: SDL_GPU_VERTEXINPUTRATE_VERTEX,
		..Default::default()
	};
	let attributes = [
		SDL_GPUVertexAttribute {
			location: 0,
			buffer_slot: 0,
			format: SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
			offset: 0,
		},
		SDL_GPUVertexAttribute {
			location: 1,
			buffer_slot: 0,
			format: SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
			offset: offset_of!(Vertex, uv) as u32,
		},
		SDL_GPUVertexAttribute {
			location: 2,
			buffer_slot: 0,
			format: SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM,
			offset: offset_of!(Vertex, color) as u32,
		},
	];
	let target = SDL_GPUColorTargetDescription {
		format: target_format,
		blend_state: SDL_GPUColorTargetBlendState {
			src_color_blendfactor: SDL_GPU_BLENDFACTOR_ONE,
			dst_color_blendfactor: SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
			color_blend_op: SDL_GPU_BLENDOP_ADD,
			src_alpha_blendfactor: SDL_GPU_BLENDFACTOR_ONE,
			dst_alpha_blendfactor: SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
			alpha_blend_op: SDL_GPU_BLENDOP_ADD,
			enable_blend: true,
			..Default::default()
		},
	};
	let info = SDL_GPUGraphicsPipelineCreateInfo {
		vertex_shader: vertex,
		fragment_shader: fragment,
		vertex_input_state: SDL_GPUVertexInputState {
			vertex_buffer_descriptions: &buffer,
			num_vertex_buffers: 1,
			vertex_attributes: attributes.as_ptr(),
			num_vertex_attributes: attributes.len() as u32,
		},
		primitive_type: SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
		rasterizer_state: SDL_GPURasterizerState {
			fill_mode: SDL_GPU_FILLMODE_FILL,
			cull_mode: SDL_GPU_CULLMODE_NONE,
			enable_depth_clip: true,
			..Default::default()
		},
		multisample_state: SDL_GPUMultisampleState {
			sample_count: SDL_GPU_SAMPLECOUNT_1,
			..Default::default()
		},
		target_info: SDL_GPUGraphicsPipelineTargetInfo {
			color_target_descriptions: &target,
			num_color_targets: 1,
			..Default::default()
		},
		..Default::default()
	};
	let result = unsafe { SDL_CreateGPUGraphicsPipeline(device, &info) };
	let result = if result.is_null() {
		Err(error())
	} else {
		Ok(result)
	};
	unsafe {
		SDL_ReleaseGPUShader(device, vertex);
		SDL_ReleaseGPUShader(device, fragment);
	}
	result
}
