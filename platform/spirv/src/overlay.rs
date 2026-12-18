//! The debug overlay (civ3-overlay's SDL_GPU renderer): egui's meshes,
//! whose positions arrive in normalized device coordinates, textured from
//! egui's atlas and tinted by their vertices' colours.

use rspirv::spirv::{BuiltIn, ExecutionModel, StorageClass};

use crate::Shader;

/// Passes a vertex's texture coordinates and colour on (locations 1 and 2,
/// out at 0 and 1) and places it at its position (location 0).
pub fn vertex() -> Vec<u32> {
	let mut shader = Shader::new();
	let float = shader.float();
	let vec2 = shader.vector(float, 2);
	let vec4 = shader.vector(float, 4);
	let position = shader.located(StorageClass::Input, vec2, 0);
	let uv = shader.located(StorageClass::Input, vec2, 1);
	let color = shader.located(StorageClass::Input, vec4, 2);
	let out_position = shader.builtin(StorageClass::Output, vec4, BuiltIn::Position);
	let out_uv = shader.located(StorageClass::Output, vec2, 0);
	let out_color = shader.located(StorageClass::Output, vec4, 1);
	let [zero, one] = [0.0, 1.0].map(|n| shader.float_constant(n));
	shader.main(ExecutionModel::Vertex, |b| {
		let position = b.load(vec2, None, position, None, [])?;
		let x = b.composite_extract(float, None, position, [0])?;
		let y = b.composite_extract(float, None, position, [1])?;
		let position = b.composite_construct(vec4, None, [x, y, zero, one])?;
		b.store(out_position, position, None, [])?;
		let uv = b.load(vec2, None, uv, None, [])?;
		b.store(out_uv, uv, None, [])?;
		let color = b.load(vec4, None, color, None, [])?;
		b.store(out_color, color, None, [])
	})
}

/// The atlas's texel at the texture coordinates (location 0), tinted by
/// the colour (location 1).
pub fn fragment() -> Vec<u32> {
	let mut shader = Shader::new();
	let float = shader.float();
	let vec2 = shader.vector(float, 2);
	let vec4 = shader.vector(float, 4);
	let out_color = shader.located(StorageClass::Output, vec4, 0);
	let color = shader.located(StorageClass::Input, vec4, 1);
	let (atlas, atlas_type) = shader.fragment_sampler();
	let uv = shader.located(StorageClass::Input, vec2, 0);
	shader.main(ExecutionModel::Fragment, |b| {
		let color = b.load(vec4, None, color, None, [])?;
		let atlas = b.load(atlas_type, None, atlas, None, [])?;
		let uv = b.load(vec2, None, uv, None, [])?;
		let texel = b.image_sample_implicit_lod(vec4, None, atlas, uv, None, [])?;
		let color = b.f_mul(vec4, None, color, texel)?;
		b.store(out_color, color, None, [])
	})
}
