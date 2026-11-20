#version 450

// Presentation of the game screen (platform/src/display.cpp): one triangle that
// covers the viewport, which is set to the screen's destination rectangle in
// the target. The fragment shader works from pixel positions, so there are no
// texture coordinates to pass on. SDL_GPU's NDC has +Y up (SDL flips Vulkan's
// viewport to match).

void main() {
	// (0,0), (2,0), (0,2) in units of the viewport: corners at (-1,-1), (3,-1), (-1,3).
	vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
	gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
