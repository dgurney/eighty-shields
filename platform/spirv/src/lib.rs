#![forbid(unsafe_code)]
//! The SPIR-V shaders of the SDL_GPU presenters on Vulkan, which the
//! platform crates' build scripts write for the crates to embed: the game
//! screen's (`present`) and the debug overlay's (`overlay`). Each is a
//! SPIR-V 1.0 module for Vulkan 1.0 with one entry point, `main`. Their
//! Metal counterparts are in the repository's `shaders/`.

pub mod overlay;
pub mod present;

use std::path::Path;

use rspirv::binary::Assemble;
use rspirv::dr::{Builder, Error, Operand};
use rspirv::spirv::{
	AddressingModel, BuiltIn, Capability, Decoration, Dim, ExecutionMode, ExecutionModel,
	FunctionControl, ImageFormat, MemoryModel, StorageClass, Word,
};

/// SDL_GPU's descriptor sets for a fragment shader's resources: its
/// textures with their samplers, and its uniform buffers.
const FRAGMENT_SAMPLERS: u32 = 2;
const FRAGMENT_UNIFORMS: u32 = 3;

/// Writes a module into the build script's output directory, in the byte
/// order of every supported target (little-endian).
pub fn write(name: &str, module: &[u32]) {
	let out = Path::new(&std::env::var_os("OUT_DIR").unwrap()).join(name);
	let bytes: Vec<u8> = module.iter().flat_map(|word| word.to_le_bytes()).collect();
	std::fs::write(out, bytes).unwrap();
}

/// A module under construction: its declarations, then `main`.
struct Shader {
	b: Builder,
	/// The GLSL.std.450 extended instructions (floor, clamp and the like).
	glsl: Word,
	/// The entry point's inputs and outputs.
	interface: Vec<Word>,
}

impl Shader {
	fn new() -> Self {
		let mut builder = Builder::new();
		builder.set_version(1, 0);
		builder.capability(Capability::Shader);
		let glsl = builder.ext_inst_import("GLSL.std.450");
		builder.memory_model(AddressingModel::Logical, MemoryModel::GLSL450);
		Self {
			b: builder,
			glsl,
			interface: Vec::new(),
		}
	}

	fn float(&mut self) -> Word {
		self.b.type_float(32, None)
	}

	fn int(&mut self) -> Word {
		self.b.type_int(32, 1)
	}

	fn vector(&mut self, component: Word, count: u32) -> Word {
		self.b.type_vector(component, count)
	}

	fn float_constant(&mut self, value: f32) -> Word {
		let float = self.float();
		self.b.constant_bit32(float, value.to_bits())
	}

	fn int_constant(&mut self, value: i32) -> Word {
		let int = self.int();
		self.b.constant_bit32(int, value as u32)
	}

	/// An input or output of the stage at `location`.
	fn located(&mut self, class: StorageClass, ty: Word, location: u32) -> Word {
		let variable = self.interface(class, ty);
		self.b.decorate(
			variable,
			Decoration::Location,
			[Operand::LiteralBit32(location)],
		);
		variable
	}

	/// An input or output of the stage that the pipeline fills or reads.
	fn builtin(&mut self, class: StorageClass, ty: Word, builtin: BuiltIn) -> Word {
		let variable = self.interface(class, ty);
		self.b
			.decorate(variable, Decoration::BuiltIn, [Operand::BuiltIn(builtin)]);
		variable
	}

	fn interface(&mut self, class: StorageClass, ty: Word) -> Word {
		let pointer = self.b.type_pointer(None, class, ty);
		let variable = self.b.variable(pointer, None, class, None);
		self.interface.push(variable);
		variable
	}

	/// A resource bound by SDL_GPU, of type `ty` in storage `class`.
	fn resource(&mut self, class: StorageClass, ty: Word, set: u32, binding: u32) -> Word {
		let pointer = self.b.type_pointer(None, class, ty);
		let variable = self.b.variable(pointer, None, class, None);
		self.b.decorate(
			variable,
			Decoration::DescriptorSet,
			[Operand::LiteralBit32(set)],
		);
		self.b.decorate(
			variable,
			Decoration::Binding,
			[Operand::LiteralBit32(binding)],
		);
		variable
	}

	/// The fragment shader's first texture of floats, with its sampler:
	/// the variable and its type. SDL_GPU binds a texture and its sampler
	/// together, as Vulkan's combined image sampler.
	fn fragment_sampler(&mut self) -> (Word, Word) {
		let float = self.float();
		let image = self
			.b
			.type_image(float, Dim::Dim2D, 0, 0, 0, 1, ImageFormat::Unknown, None);
		let sampled = self.b.type_sampled_image(image);
		let variable = self.resource(StorageClass::UniformConstant, sampled, FRAGMENT_SAMPLERS, 0);
		(variable, sampled)
	}

	/// Ends the module with `main`, whose one block `body` fills, and
	/// returns it.
	fn main(
		mut self,
		model: ExecutionModel,
		body: impl FnOnce(&mut Builder) -> Result<(), Error>,
	) -> Vec<u32> {
		let main = function(&mut self.b, body).expect("main's block is open");
		self.b.entry_point(model, main, "main", &self.interface);
		if model == ExecutionModel::Fragment {
			// Vulkan's framebuffer coordinates start at the top left.
			self.b
				.execution_mode(main, ExecutionMode::OriginUpperLeft, []);
		}
		self.b.module().assemble()
	}
}

fn function(
	builder: &mut Builder,
	body: impl FnOnce(&mut Builder) -> Result<(), Error>,
) -> Result<Word, Error> {
	let void = builder.type_void();
	let signature = builder.type_function(void, []);
	let main = builder.begin_function(void, None, FunctionControl::NONE, signature)?;
	builder.begin_block(None)?;
	body(builder)?;
	builder.ret()?;
	builder.end_function()?;
	Ok(main)
}
