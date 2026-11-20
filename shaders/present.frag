#version 450

// Samples the game screen for presentation (platform/src/display.cpp).
//
// Texel positions come from the pixel's position in the destination
// rectangle, not from interpolated texture coordinates, so they are exact.
// Nearest is computed in integers: at scales like 1.5x pixel centres fall
// exactly on texel edges, and those ties must always go the same way.
//
// The pixel-art filter is sharp bilinear: an output pixel takes its texel
// unblended, except within half an output pixel of a texel edge, where the two
// neighbouring texels are blended (by the linear sampler). Texel edges are
// then exactly one output pixel soft at any scale, so non-integer scales stay
// crisp without nearest's uneven texel widths. When downscaling it is plain
// bilinear.

layout(location = 0) out vec4 o_color;

// SDL_GPU's SPIR-V layout: fragment textures in set 2, uniforms in set 3.
layout(set = 2, binding = 0) uniform sampler2D u_screen; // linear, clamp to edge
layout(set = 3, binding = 0, std140) uniform Params {
	ivec4 u_dest; // destination rectangle in the target, in pixels: x, y, width, height
	ivec4 u_mode; // screen width, height; filter (0 nearest, 1 linear, 2 sharp bilinear)
};

void main() {
	ivec2 size = u_mode.xy;
	ivec2 p = ivec2(gl_FragCoord.xy) - u_dest.xy;
	if (u_mode.z == 0) {
		ivec2 t = ((2 * p + 1) * size) / (2 * u_dest.zw); // floor((p + 0.5) * size / dest)
		o_color = vec4(texelFetch(u_screen, clamp(t, ivec2(0), size - 1), 0).rgb, 1.0);
		return;
	}
	vec2 texel = (vec2(p) + 0.5) * vec2(size) / vec2(u_dest.zw);
	if (u_mode.z == 2) {
		vec2 scale = max(vec2(u_dest.zw) / vec2(size), vec2(1.0)); // output pixels per texel
		vec2 base = floor(texel);
		vec2 d = texel - base - 0.5;     // offset from the texel centre, -0.5..0.5
		vec2 flat_r = 0.5 - 0.5 / scale; // half-width of the unblended part
		texel = base + (d - clamp(d, -flat_r, flat_r)) * scale + 0.5;
	}
	o_color = vec4(texture(u_screen, texel / vec2(size)).rgb, 1.0);
}
