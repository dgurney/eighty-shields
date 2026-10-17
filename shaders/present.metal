// Metal version of present.vert and present.frag (see those for the
// details). SDL_GPU takes MSL source directly; the entry points are
// present_vs and present_fs. Resource order follows SDL_GPU's MSL rules:
// fragment texture 0 with sampler 0, fragment uniform buffer 0.

#include <metal_stdlib>
using namespace metal;

struct VertexOut {
	float4 position [[position]];
};

vertex VertexOut present_vs(uint vid [[vertex_id]]) {
	const float2 p = float2(float((vid << 1) & 2), float(vid & 2));
	VertexOut out;
	out.position = float4(p * 2.0 - 1.0, 0.0, 1.0);
	return out;
}

struct Params {
	int4 dest; // destination rectangle in the target, in pixels: x, y, width, height
	int4 mode; // screen width, height; filter (0 nearest, 1 linear, 2 sharp bilinear)
};

fragment float4 present_fs(VertexOut in [[stage_in]], texture2d<float> screen [[texture(0)]],
                           sampler screen_sampler [[sampler(0)]], constant Params& params [[buffer(0)]]) {
	const int2 size = params.mode.xy;
	const int2 p = int2(in.position.xy) - params.dest.xy;
	if (params.mode.z == 0) {
		const int2 t = ((2 * p + 1) * size) / (2 * params.dest.zw);
		return float4(screen.read(uint2(clamp(t, int2(0), size - 1))).rgb, 1.0);
	}
	float2 texel = (float2(p) + 0.5) * float2(size) / float2(params.dest.zw);
	if (params.mode.z == 2) {
		const float2 scale = max(float2(params.dest.zw) / float2(size), float2(1.0));
		const float2 base = floor(texel);
		const float2 d = texel - base - 0.5;
		const float2 flat_r = 0.5 - 0.5 / scale;
		texel = base + (d - clamp(d, -flat_r, flat_r)) * scale + 0.5;
	}
	return float4(screen.sample(screen_sampler, texel / float2(size)).rgb, 1.0);
}
