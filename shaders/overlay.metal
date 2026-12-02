#include <metal_stdlib>
using namespace metal;

struct Vertex {
	float2 position [[attribute(0)]];
	float2 uv [[attribute(1)]];
	float4 color [[attribute(2)]];
};

struct Fragment {
	float4 position [[position]];
	float2 uv;
	float4 color;
};

vertex Fragment overlay_vs(Vertex v [[stage_in]]) {
	return {float4(v.position, 0.0, 1.0), v.uv, v.color};
}

fragment float4 overlay_fs(Fragment v [[stage_in]], texture2d<float> atlas [[texture(0)]],
                           sampler atlas_sampler [[sampler(0)]]) {
	return v.color * atlas.sample(atlas_sampler, v.uv);
}
