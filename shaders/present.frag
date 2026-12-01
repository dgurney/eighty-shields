#version 450

// Samples the game screen for presentation (platform/src/video/display.cpp).
//
// Texel positions come from the pixel's position in the destination
// rectangle, not from interpolated texture coordinates, so they are exact.
// Scaling is sharp bilinear: an output pixel takes its texel unblended,
// except within half an output pixel of a texel edge, where the two
// neighbouring texels are blended (by the linear sampler). Texel edges are
// then exactly one output pixel soft at any scale, so non-integer scales stay
// crisp without uneven texel widths, integer scales are exact nearest, and
// downscaling falls back to plain bilinear.

layout(location = 0) out vec4 o_color;

// SDL_GPU's SPIR-V layout: fragment textures in set 2, uniforms in set 3.
layout(set = 2, binding = 0) uniform sampler2D u_screen; // linear, clamp to edge
layout(set = 3, binding = 0, std140) uniform Params {
	ivec4 u_dest; // destination rectangle in the target, in pixels: x, y, width, height
	ivec4 u_size; // screen width, height, 0, 0
};

void main() {
	ivec2 size = u_size.xy;
	ivec2 p = ivec2(gl_FragCoord.xy) - u_dest.xy;
	vec2 texel = (vec2(p) + 0.5) * vec2(size) / vec2(u_dest.zw);
	vec2 scale = max(vec2(u_dest.zw) / vec2(size), vec2(1.0)); // output pixels per texel
	vec2 base = floor(texel);
	vec2 d = texel - base - 0.5;     // offset from the texel centre, -0.5..0.5
	vec2 flat_r = 0.5 - 0.5 / scale; // half-width of the unblended part
	texel = base + (d - clamp(d, -flat_r, flat_r)) * scale + 0.5;
	o_color = vec4(texture(u_screen, texel / vec2(size)).rgb, 1.0);
}
