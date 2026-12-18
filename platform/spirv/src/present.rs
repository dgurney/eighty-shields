//! Presentation of the game screen (civ3-window's SDL_GPU presenter): one
//! triangle that covers the viewport, which is set to the screen's
//! destination rectangle in the target, and the screen sampled from each
//! output pixel's position in that rectangle.

use rspirv::dr::{Builder, Error, Operand};
use rspirv::spirv::{BuiltIn, Decoration, ExecutionModel, GlslStd450Op, StorageClass, Word};

use crate::{FRAGMENT_UNIFORMS, Shader};

/// The triangle's corners: (0,0), (2,0) and (0,2) in units of the viewport
/// for vertices 0, 1 and 2, which are (-1,-1), (3,-1) and (-1,3) in
/// normalized device coordinates. SDL_GPU's have +Y up (SDL flips Vulkan's
/// viewport to match). The fragment shader works from pixel positions, so
/// there are no texture coordinates to pass on.
pub fn vertex() -> Vec<u32> {
	let mut shader = Shader::new();
	let int = shader.int();
	let float = shader.float();
	let vec2 = shader.vector(float, 2);
	let vec4 = shader.vector(float, 4);
	let index = shader.builtin(StorageClass::Input, int, BuiltIn::VertexIndex);
	let position = shader.builtin(StorageClass::Output, vec4, BuiltIn::Position);
	let [int_1, int_2] = [1, 2].map(|n| shader.int_constant(n));
	let [zero, one, two] = [0.0, 1.0, 2.0].map(|n| shader.float_constant(n));
	shader.main(ExecutionModel::Vertex, |b| {
		let index = b.load(int, None, index, None, [])?;
		let x = b.shift_left_logical(int, None, index, int_1)?;
		let x = b.bitwise_and(int, None, x, int_2)?;
		let x = b.convert_s_to_f(float, None, x)?;
		let y = b.bitwise_and(int, None, index, int_2)?;
		let y = b.convert_s_to_f(float, None, y)?;
		let p = b.composite_construct(vec2, None, [x, y])?;
		let p = b.vector_times_scalar(vec2, None, p, two)?;
		let ones = b.composite_construct(vec2, None, [one, one])?;
		let p = b.f_sub(vec2, None, p, ones)?;
		let x = b.composite_extract(float, None, p, [0])?;
		let y = b.composite_extract(float, None, p, [1])?;
		let p = b.composite_construct(vec4, None, [x, y, zero, one])?;
		b.store(position, p, None, [])
	})
}

/// Samples the game screen. Texel positions come from the pixel's position
/// in the destination rectangle, not from interpolated texture coordinates,
/// so they are exact.
///
/// Scaling is sharp bilinear: an output pixel takes its texel unblended,
/// except within half an output pixel of a texel edge, where the two
/// neighbouring texels are blended (by the linear sampler). Texel edges are
/// then exactly one output pixel soft at any scale, so non-integer scales
/// stay crisp without uneven texel widths, integer scales are exact nearest,
/// and downscaling falls back to plain bilinear.
///
/// Its uniform buffer holds two ivec4s (std140): the destination rectangle
/// in the target, in pixels (x, y, width, height), and the screen's size
/// (width, height, 0, 0). The sampler is linear and clamps to the edge.
pub fn fragment() -> Vec<u32> {
	let mut shader = Shader::new();
	let int = shader.int();
	let ivec2 = shader.vector(int, 2);
	let ivec4 = shader.vector(int, 4);
	let float = shader.float();
	let vec2 = shader.vector(float, 2);
	let vec3 = shader.vector(float, 3);
	let vec4 = shader.vector(float, 4);
	let frag_coord = shader.builtin(StorageClass::Input, vec4, BuiltIn::FragCoord);
	let color = shader.located(StorageClass::Output, vec4, 0);
	let (screen, screen_type) = shader.fragment_sampler();
	let params_type = shader.b.type_struct([ivec4, ivec4]);
	shader.b.decorate(params_type, Decoration::Block, []);
	for (member, offset) in [(0, 0), (1, 16)] {
		shader.b.member_decorate(
			params_type,
			member,
			Decoration::Offset,
			[Operand::LiteralBit32(offset)],
		);
	}
	let params = shader.resource(StorageClass::Uniform, params_type, FRAGMENT_UNIFORMS, 0);
	let param_type = shader.b.type_pointer(None, StorageClass::Uniform, ivec4);
	let [dest_member, size_member] = [0, 1].map(|n| shader.int_constant(n));
	let [half, one] = [0.5, 1.0].map(|n| shader.float_constant(n));
	let ones = shader.b.constant_composite(vec2, [one, one]);
	let glsl = shader.glsl;
	shader.main(ExecutionModel::Fragment, |b| {
		let param = |builder: &mut Builder, member| -> Result<Word, Error> {
			let pointer = builder.access_chain(param_type, None, params, [member])?;
			builder.load(ivec4, None, pointer, None, [])
		};
		let ext = |builder: &mut Builder, op: GlslStd450Op, operands: &[Word]| {
			let operands = operands.iter().map(|&id| Operand::IdRef(id));
			builder.ext_inst(vec2, None, glsl, op as u32, operands)
		};

		let size = param(b, size_member)?;
		let size = b.vector_shuffle(ivec2, None, size, size, [0, 1])?;
		let pixel = b.load(vec4, None, frag_coord, None, [])?;
		let pixel = b.vector_shuffle(vec2, None, pixel, pixel, [0, 1])?;
		let pixel = b.convert_f_to_s(ivec2, None, pixel)?;
		let dest = param(b, dest_member)?;
		let origin = b.vector_shuffle(ivec2, None, dest, dest, [0, 1])?;
		let p = b.i_sub(ivec2, None, pixel, origin)?;

		let p = b.convert_s_to_f(vec2, None, p)?;
		let halves = b.composite_construct(vec2, None, [half, half])?;
		let texel = b.f_add(vec2, None, p, halves)?;
		let size = b.convert_s_to_f(vec2, None, size)?;
		let texel = b.f_mul(vec2, None, texel, size)?;
		let extent = b.vector_shuffle(ivec2, None, dest, dest, [2, 3])?;
		let extent = b.convert_s_to_f(vec2, None, extent)?;
		let texel = b.f_div(vec2, None, texel, extent)?;

		// Output pixels per texel.
		let scale = b.f_div(vec2, None, extent, size)?;
		let scale = ext(b, GlslStd450Op::FMax, &[scale, ones])?;
		let base = ext(b, GlslStd450Op::Floor, &[texel])?;
		// The offset from the texel's centre, -0.5 to 0.5.
		let d = b.f_sub(vec2, None, texel, base)?;
		let d = b.f_sub(vec2, None, d, halves)?;
		// The half-width of the texel's unblended part.
		let flat = b.f_div(vec2, None, halves, scale)?;
		let flat = b.f_sub(vec2, None, halves, flat)?;
		let low = b.f_negate(vec2, None, flat)?;
		let clamped = ext(b, GlslStd450Op::FClamp, &[d, low, flat])?;
		let texel = b.f_sub(vec2, None, d, clamped)?;
		let texel = b.f_mul(vec2, None, texel, scale)?;
		let texel = b.f_add(vec2, None, base, texel)?;
		let texel = b.f_add(vec2, None, texel, halves)?;

		let screen = b.load(screen_type, None, screen, None, [])?;
		let uv = b.f_div(vec2, None, texel, size)?;
		let sample = b.image_sample_implicit_lod(vec4, None, screen, uv, None, [])?;
		let rgb = b.vector_shuffle(vec3, None, sample, sample, [0, 1, 2])?;
		let [red, green, blue] =
			[0, 1, 2].map(|channel| b.composite_extract(float, None, rgb, [channel]));
		let rgba = b.composite_construct(vec4, None, [red?, green?, blue?, one])?;
		b.store(color, rgba, None, [])
	})
}
