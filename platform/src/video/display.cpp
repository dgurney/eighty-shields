// The virtual monitor and its presentation (see display.h).
//
// Presentation goes through a Presenter: SDL_GPU (Vulkan on Linux, Metal on
// macOS) by default, SDL_Renderer when no GPU device or swapchain can be had.
// Both upload only the damaged part of the screen and draw it scaled into the
// window (letterboxed when keeping the aspect ratio); the layout and the mouse
// mapping are shared.
//
// present() runs on the game's thread and must not block it. The SDL_GPU
// path acquires swapchain images without waiting: when the GPU still has the
// allowed number of frames in flight it gets no image, and the frame stays
// pending for the next call. What the acquire can still wait for is the
// presentation engine handing back an image, which FIFO ("vsync") does at
// the compositor's pace; so vsync is mailbox (tear-free, never holds images
// back) paced to the display's refresh rate, and FIFO only a fallback. Also
// left: SDL recreating the swapchain inside the acquire (window resized, or
// the compositor asking for it), which waits for our GPU work to finish.
// SDL_Renderer cannot vsync without blocking, so it is only paced.

#include "platform/log.h"
#include "platform/clock.h"
#include "platform/host/display.h"
#include "core/profile.h"

#include "platform/host/config.h"
#include "platform/host/overlay.h"
#include "platform/host/rounds.h"
#include "platform/host/game_window.h"
#include "platform/host/process.h"

#include "present_shaders.h"
#include "surface_internal.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace platform::host::display {

namespace {

using Clock = std::chrono::steady_clock;

struct Rect {
	int x = 0, y = 0, w = 0, h = 0;
};

enum class Result {
	presented,
	busy,   // nothing presented, nothing wrong: try again later
	failed, // nothing presented, error logged
};

// Gets the screen into the window. present() and capture() take the damaged
// rectangle of the screen, if any, to upload first.
class Presenter {
public:
	virtual ~Presenter() = default;
	// The screen changed size (display mode switch). Contents are undefined
	// until the next upload.
	virtual void resize_screen(uint32_t w, uint32_t h) = 0;
	// Re-applies ScaleFilter from config() without recreating the screen.
	virtual void apply_filter() {}
	// Draws into the window without waiting for vblank or frames in flight.
	virtual Result present(const Rect* damage) = 0;
	// Draws into an offscreen w x h image and reads it back, waiting for the
	// GPU (debugging only). Null on failure, with the SDL error set.
	virtual SDL_Surface* capture(int w, int h, const Rect* damage) = 0;
};

std::recursive_mutex g_lock;
SDL_Window* g_window = nullptr;
std::unique_ptr<Presenter> g_presenter;
bool g_ready = false;
bool g_shown = false;
bool g_fullscreen = false;
bool g_clip_wanted = false; // ClipCursor; the mouse is grabbed only while fullscreen
bool g_alt_enter = false;   // the Return of an Alt+Enter is down
bool g_hidden = false;      // nothing presented while hidden, minimized or occluded
// The window's last size while neither fullscreen, maximized nor minimized,
// in desktop units: the size the next run opens at.
int g_windowed_w = 0, g_windowed_h = 0;

Mode g_desktop;
Mode g_mode;
std::vector<Mode> g_modes;
std::vector<uint32_t> g_screen;
// Screen damage not presented yet, and whether the window needs drawing even
// without it (resize, expose).
bool g_dirty = false;
int g_dirty_x0 = 0, g_dirty_y0 = 0, g_dirty_x1 = 0, g_dirty_y1 = 0;
bool g_redraw = false;
Clock::time_point g_last_present;
Clock::duration g_min_interval{}; // pacing to the refresh rate

// How long present() takes when it reaches the presenter; logged at debug
// level to check that it does not block.
struct Stats {
	Clock::time_point since;
	uint32_t frames = 0, busy = 0;
	Clock::duration total{}, worst{};
} g_stats;

// Where the screen goes in an output of ow x oh pixels.
Rect layout(int ow, int oh) {
	const Config& cfg = config();
	const int sw = static_cast<int>(g_mode.width), sh = static_cast<int>(g_mode.height);
	if (ow <= 0 || oh <= 0 || sw <= 0 || sh <= 0) return {};
	double kx = static_cast<double>(ow) / sw, ky = static_cast<double>(oh) / sh;
	if (cfg.keep_aspect) kx = ky = std::min(kx, ky);
	if (cfg.integer_scale) {
		// Whole multiples when the output is large enough, else plain downscaling.
		if (kx >= 1) kx = std::floor(kx);
		if (ky >= 1) ky = std::floor(ky);
	} else if (!cfg.keep_aspect) {
		return {0, 0, ow, oh};
	}
	const int w = std::min(ow, static_cast<int>(std::lround(sw * kx)));
	const int h = std::min(oh, static_cast<int>(std::lround(sh * ky)));
	return {(ow - w) / 2, (oh - h) / 2, w, h};
}

Rect damage_rect() { return {g_dirty_x0, g_dirty_y0, g_dirty_x1 - g_dirty_x0, g_dirty_y1 - g_dirty_y0}; }

// Window coordinates to output pixels, per axis.
void pixel_ratio(float* kx, float* ky, int* pw, int* ph) {
	int ww = 0, wh = 0;
	*pw = *ph = 0;
	if (g_window) {
		SDL_GetWindowSize(g_window, &ww, &wh);
		SDL_GetWindowSizeInPixels(g_window, pw, ph);
	}
	*kx = ww > 0 ? static_cast<float>(*pw) / ww : 1.0f;
	*ky = wh > 0 ? static_cast<float>(*ph) / wh : 1.0f;
}

void update_pacing() {
	Clock::duration d{};
	if (g_presenter) {
		double hz = 60;
		if (const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(g_window))) {
			if (m->refresh_rate_numerator > 0 && m->refresh_rate_denominator > 0)
				hz = static_cast<double>(m->refresh_rate_numerator) / m->refresh_rate_denominator;
			else if (m->refresh_rate > 0)
				hz = m->refresh_rate;
		}
		d = std::chrono::nanoseconds(std::llround(1e9 / hz));
	}
	if (d != g_min_interval) {
		if (d.count()) PLATFORM_INFO("presentation paced to %.2f Hz", 1.0 / std::chrono::duration<double>(d).count());
		else PLATFORM_INFO("presentation not paced");
	}
	g_min_interval = d;
}

void note_present(Clock::time_point start, Result res) {
	if (!platform::log_enabled(platform::LogLevel::debug)) return;
	const auto now = Clock::now();
	Stats& s = g_stats;
	if (s.since == Clock::time_point{}) s.since = start;
	++(res == Result::presented ? s.frames : s.busy);
	s.total += now - start;
	s.worst = std::max(s.worst, now - start);
	if (now - s.since < std::chrono::seconds(5)) return;
	using ms = std::chrono::duration<double, std::milli>;
	const uint32_t calls = s.frames + s.busy;
	PLATFORM_DEBUG("present: %u frames, %u retries in %.1f s; present() avg %.3f ms, max %.3f ms", s.frames, s.busy,
	         std::chrono::duration<double>(now - s.since).count(), ms(s.total).count() / std::max(calls, 1u),
	         ms(s.worst).count());
	s = Stats{now};
}

// ---------------------------------------------------------------- SDL_GPU

const char* present_mode_name(SDL_GPUPresentMode m) {
	switch (m) {
	case SDL_GPU_PRESENTMODE_VSYNC: return "vsync";
	case SDL_GPU_PRESENTMODE_MAILBOX: return "mailbox";
	case SDL_GPU_PRESENTMODE_IMMEDIATE: return "immediate";
	}
	return "?";
}

// The fragment shader's uniforms (std140; see shaders/present.frag).
struct ShaderParams {
	int32_t dest[4]; // destination rectangle in the target: x, y, width, height
	int32_t mode[4]; // screen width, height; filter (0 nearest, 1 linear, 2 sharp bilinear)
};

class GpuPresenter final : public Presenter {
public:
	static std::unique_ptr<Presenter> create(SDL_Window* window) {
		auto p = std::make_unique<GpuPresenter>();
		if (!p->init(window)) return nullptr;
		return p;
	}

	~GpuPresenter() override {
		if (!dev_) return;
		overlay::shutdown();
		if (screen_) SDL_ReleaseGPUTexture(dev_, screen_);
		if (upload_) SDL_ReleaseGPUTransferBuffer(dev_, upload_);
		if (sampler_) SDL_ReleaseGPUSampler(dev_, sampler_);
		if (pipeline_) SDL_ReleaseGPUGraphicsPipeline(dev_, pipeline_);
		if (window_) SDL_ReleaseWindowFromGPUDevice(dev_, window_);
		SDL_DestroyGPUDevice(dev_);
	}

	void resize_screen(uint32_t w, uint32_t h) override {
		if (screen_) SDL_ReleaseGPUTexture(dev_, screen_);
		if (upload_) SDL_ReleaseGPUTransferBuffer(dev_, upload_);
		// 0x00RRGGBB little-endian is B, G, R, X in memory.
		SDL_GPUTextureCreateInfo ti{};
		ti.type = SDL_GPU_TEXTURETYPE_2D;
		ti.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
		ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
		ti.width = w;
		ti.height = h;
		ti.layer_count_or_depth = 1;
		ti.num_levels = 1;
		screen_ = SDL_CreateGPUTexture(dev_, &ti);
		// Large enough for a full-screen upload.
		SDL_GPUTransferBufferCreateInfo bi{};
		bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
		bi.size = w * h * 4;
		upload_ = SDL_CreateGPUTransferBuffer(dev_, &bi);
		if (!screen_ || !upload_) platform::fatal("SDL_GPU screen texture %ux%u: %s", w, h, SDL_GetError());
		screen_w_ = w;
		screen_h_ = h;
	}

	Result present(const Rect* damage) override {
		const auto t0 = Clock::now();
		SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(dev_);
		if (!cmd) return fail("SDL_AcquireGPUCommandBuffer");
		// Does not wait: with all allowed frames still in flight (or the window
		// minimized, or its swapchain out of date) the texture is null.
		SDL_GPUTexture* target = nullptr;
		Uint32 tw = 0, th = 0;
		if (!SDL_AcquireGPUSwapchainTexture(cmd, window_, &target, &tw, &th)) {
			SDL_CancelGPUCommandBuffer(cmd);
			return fail("SDL_AcquireGPUSwapchainTexture");
		}
		if (!target) {
			SDL_CancelGPUCommandBuffer(cmd);
			return Result::busy;
		}
		const auto t1 = Clock::now();
		if (damage) upload(cmd, *damage);
		const int damage_xywh[4] = {damage ? damage->x : 0, damage ? damage->y : 0, damage ? damage->w : 0,
		                            damage ? damage->h : 0};
		const bool with_overlay = overlay::build(damage ? damage_xywh : nullptr);
		if (with_overlay) overlay::prepare_gpu(cmd);
		const auto t2 = Clock::now();
		draw(cmd, target, static_cast<int>(tw), static_cast<int>(th), with_overlay);
		if (!SDL_SubmitGPUCommandBuffer(cmd)) return fail("SDL_SubmitGPUCommandBuffer");
		const auto t3 = Clock::now();
		// Where a slow present spent its time. The acquire can still stall
		// when SDL recreates the swapchain (resize, or a compositor change
		// reported as suboptimal) or the compositor holds on to every image.
		if (t3 - t0 > std::chrono::milliseconds(4) && platform::log_enabled(platform::LogLevel::debug)) {
			using ms = std::chrono::duration<double, std::milli>;
			PLATFORM_DEBUG("present took %.2f ms: acquire %.2f, upload %.2f (%dx%d), draw and submit %.2f",
			         ms(t3 - t0).count(), ms(t1 - t0).count(), ms(t2 - t1).count(), damage ? damage->w : 0,
			         damage ? damage->h : 0, ms(t3 - t2).count());
		}
		return Result::presented;
	}

	SDL_Surface* capture(int w, int h, const Rect* damage) override {
		// Same format as the swapchain, so the same pipeline draws it.
		SDL_GPUTextureCreateInfo ti{};
		ti.type = SDL_GPU_TEXTURETYPE_2D;
		ti.format = format_;
		ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
		ti.width = static_cast<Uint32>(w);
		ti.height = static_cast<Uint32>(h);
		ti.layer_count_or_depth = 1;
		ti.num_levels = 1;
		SDL_GPUTexture* tex = SDL_CreateGPUTexture(dev_, &ti);
		SDL_GPUTransferBufferCreateInfo bi{};
		bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
		bi.size = static_cast<Uint32>(w) * static_cast<Uint32>(h) * 4;
		SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(dev_, &bi);
		SDL_GPUCommandBuffer* cmd = tex && tb ? SDL_AcquireGPUCommandBuffer(dev_) : nullptr;
		bool ok = cmd != nullptr;
		if (ok) {
			if (damage) upload(cmd, *damage);
			draw(cmd, tex, w, h);
			SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
			SDL_GPUTextureRegion src{};
			src.texture = tex;
			src.w = static_cast<Uint32>(w);
			src.h = static_cast<Uint32>(h);
			src.d = 1;
			SDL_GPUTextureTransferInfo dst{};
			dst.transfer_buffer = tb;
			dst.pixels_per_row = static_cast<Uint32>(w);
			dst.rows_per_layer = static_cast<Uint32>(h);
			SDL_DownloadFromGPUTexture(copy, &src, &dst);
			SDL_EndGPUCopyPass(copy);
			SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
			ok = fence && SDL_WaitForGPUFences(dev_, true, &fence, 1);
			if (fence) SDL_ReleaseGPUFence(dev_, fence);
		}
		SDL_Surface* out = nullptr;
		if (void* p = ok ? SDL_MapGPUTransferBuffer(dev_, tb, false) : nullptr) {
			// An SDR swapchain is B8G8R8A8_UNORM or R8G8B8A8_UNORM.
			const SDL_PixelFormat fmt =
			    format_ == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ? SDL_PIXELFORMAT_BGRX32 : SDL_PIXELFORMAT_RGBX32;
			if (SDL_Surface* mapped = SDL_CreateSurfaceFrom(w, h, fmt, p, w * 4)) {
				out = SDL_DuplicateSurface(mapped);
				SDL_DestroySurface(mapped);
			}
			SDL_UnmapGPUTransferBuffer(dev_, tb);
		}
		if (tb) SDL_ReleaseGPUTransferBuffer(dev_, tb);
		if (tex) SDL_ReleaseGPUTexture(dev_, tex);
		return out;
	}

private:
	bool init(SDL_Window* window) {
		const Config& cfg = config();
		SDL_PropertiesID props = SDL_CreateProperties();
		SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
		SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN, true);
		// One textured triangle per frame: on hybrid laptops the integrated
		// GPU, which usually drives the display, is plenty.
		SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, true);
		SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, std::getenv("CIV3R_GPU_DEBUG") != nullptr);
		std::string driver = cfg.gpu_driver;
#ifdef __APPLE__
		// SDL would take Vulkan when MoltenVK is installed: a translation
		// layer over the same Metal, whose swapchain on the offscreen
		// driver's surface asks Metal for a 4294967295-pixel texture.
		if (driver.empty()) driver = "metal";
#endif
		if (!driver.empty()) SDL_SetStringProperty(props, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, driver.c_str());
		dev_ = SDL_CreateGPUDeviceWithProperties(props);
		SDL_DestroyProperties(props);
		if (!dev_) {
			PLATFORM_WARN("SDL_GPU: no device: %s", SDL_GetError());
			return false;
		}
		// Must come before claiming the window: the swapchain gets at least
		// this many images, so one is free while the others are queued or
		// on screen.
		SDL_SetGPUAllowedFramesInFlight(dev_, static_cast<Uint32>(cfg.frames_in_flight));
		if (!SDL_ClaimWindowForGPUDevice(dev_, window)) {
			PLATFORM_WARN("SDL_GPU: cannot present to the window: %s", SDL_GetError());
			return false;
		}
		window_ = window;

		// No tearing and at most one frame per refresh (the pacing in
		// present()). Mailbox gives that without the presentation engine ever
		// holding back swapchain images. With FIFO ("vsync") a compositor that
		// takes frames more slowly than the refresh rate (it throttles
		// windows, or is busy) makes the acquire wait for an image, inside
		// SDL, so FIFO is only the fallback.
		const auto first_supported = [&](std::initializer_list<SDL_GPUPresentMode> modes) {
			for (SDL_GPUPresentMode m : modes)
				if (SDL_WindowSupportsGPUPresentMode(dev_, window, m)) return m;
			return SDL_GPU_PRESENTMODE_VSYNC; // always supported
		};
		SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_VSYNC;
		switch (cfg.present_mode) {
		case PresentMode::automatic:
			mode = first_supported({SDL_GPU_PRESENTMODE_MAILBOX});
			break;
		case PresentMode::vsync: mode = SDL_GPU_PRESENTMODE_VSYNC; break;
		case PresentMode::mailbox: mode = first_supported({SDL_GPU_PRESENTMODE_MAILBOX}); break;
		case PresentMode::immediate:
			mode = first_supported({SDL_GPU_PRESENTMODE_IMMEDIATE, SDL_GPU_PRESENTMODE_MAILBOX});
			break;
		}
		if (!SDL_SetGPUSwapchainParameters(dev_, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode)) {
			PLATFORM_WARN("SDL_GPU: present mode %s: %s", present_mode_name(mode), SDL_GetError());
			mode = SDL_GPU_PRESENTMODE_VSYNC;
		}
		mode_ = mode;
		format_ = SDL_GetGPUSwapchainTextureFormat(dev_, window);

		SDL_GPUShader* vs = shader(SDL_GPU_SHADERSTAGE_VERTEX);
		SDL_GPUShader* fs = shader(SDL_GPU_SHADERSTAGE_FRAGMENT);
		if (vs && fs) {
			SDL_GPUColorTargetDescription target{};
			target.format = format_;
			SDL_GPUGraphicsPipelineCreateInfo pi{};
			pi.vertex_shader = vs;
			pi.fragment_shader = fs;
			pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
			pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
			pi.target_info.color_target_descriptions = &target;
			pi.target_info.num_color_targets = 1;
			pipeline_ = SDL_CreateGPUGraphicsPipeline(dev_, &pi);
		}
		if (vs) SDL_ReleaseGPUShader(dev_, vs);
		if (fs) SDL_ReleaseGPUShader(dev_, fs);
		if (!pipeline_) {
			PLATFORM_WARN("SDL_GPU: presentation pipeline: %s", SDL_GetError());
			return false;
		}

		// Linear and sharp bilinear sample through it; nearest reads texels.
		SDL_GPUSamplerCreateInfo si{};
		si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
		si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
		si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
		sampler_ = SDL_CreateGPUSampler(dev_, &si);
		if (!sampler_) {
			PLATFORM_WARN("SDL_GPU: sampler: %s", SDL_GetError());
			return false;
		}

		// Metal reports neither driver name nor version.
		const SDL_PropertiesID dev_props = SDL_GetGPUDeviceProperties(dev_);
		overlay::PresenterInfo info;
		info.api = std::string("SDL_GPU ") + SDL_GetGPUDeviceDriver(dev_);
		for (const char* p : {SDL_PROP_GPU_DEVICE_NAME_STRING, SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING,
		                      SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING}) {
			const char* v = SDL_GetStringProperty(dev_props, p, "");
			if (*v) info.device += (info.device.empty() ? "" : " ") + std::string(v);
		}
		info.mode = std::string(present_mode_name(mode_)) + ", " + std::to_string(cfg.frames_in_flight) +
		            (cfg.frames_in_flight == 1 ? " frame" : " frames") + " in flight";
		PLATFORM_INFO("presentation: %s on %s, %s", info.api.c_str(), info.device.empty() ? "unknown GPU" : info.device.c_str(),
		        info.mode.c_str());
		overlay::init_gpu(window, dev_, format_, info);
		return true;
	}

	SDL_GPUShader* shader(SDL_GPUShaderStage stage) {
		const bool vertex = stage == SDL_GPU_SHADERSTAGE_VERTEX;
		const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(dev_);
		SDL_GPUShaderCreateInfo info{};
		if (formats & SDL_GPU_SHADERFORMAT_SPIRV) {
			info.code = vertex ? present_vert_spv : present_frag_spv;
			info.code_size = vertex ? present_vert_spv_size : present_frag_spv_size;
			info.entrypoint = "main";
			info.format = SDL_GPU_SHADERFORMAT_SPIRV;
		} else if (formats & SDL_GPU_SHADERFORMAT_MSL) {
			info.code = present_msl;
			info.code_size = present_msl_size;
			info.entrypoint = vertex ? "present_vs" : "present_fs";
			info.format = SDL_GPU_SHADERFORMAT_MSL;
		} else {
			SDL_SetError("no shaders for this GPU driver");
			return nullptr;
		}
		info.stage = stage;
		info.num_samplers = vertex ? 0 : 1;
		info.num_uniform_buffers = vertex ? 0 : 1;
		return SDL_CreateGPUShader(dev_, &info);
	}

	// Copies the damaged rectangle of the screen into the texture.
	void upload(SDL_GPUCommandBuffer* cmd, const Rect& r) {
		// Cycling gives a fresh buffer if an earlier upload is still in flight,
		// instead of waiting for it.
		auto* dst = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(dev_, upload_, true));
		// Out of memory or a lost device: nothing later could be shown either.
		if (!dst) platform::fatal("SDL_MapGPUTransferBuffer: %s", SDL_GetError());
		const size_t row = static_cast<size_t>(r.w) * 4;
		for (int y = 0; y < r.h; ++y)
			std::memcpy(dst + y * row, g_screen.data() + static_cast<size_t>(r.y + y) * screen_w_ + r.x, row);
		SDL_UnmapGPUTransferBuffer(dev_, upload_);
		SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
		SDL_GPUTextureTransferInfo src{};
		src.transfer_buffer = upload_;
		src.pixels_per_row = static_cast<Uint32>(r.w);
		src.rows_per_layer = static_cast<Uint32>(r.h);
		SDL_GPUTextureRegion region{};
		region.texture = screen_;
		region.x = static_cast<Uint32>(r.x);
		region.y = static_cast<Uint32>(r.y);
		region.w = static_cast<Uint32>(r.w);
		region.h = static_cast<Uint32>(r.h);
		region.d = 1;
		// No cycling: the rest of the texture must stay.
		SDL_UploadToGPUTexture(copy, &src, &region, false);
		SDL_EndGPUCopyPass(copy);
	}

	// Clears `target` (w x h pixels) to black and draws the screen into it,
	// and the overlay over it if it has a frame.
	void draw(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target, int w, int h, bool with_overlay = false) {
		SDL_GPUColorTargetInfo ct{};
		ct.texture = target;
		ct.clear_color = {0, 0, 0, 1};
		ct.load_op = SDL_GPU_LOADOP_CLEAR;
		ct.store_op = SDL_GPU_STOREOP_STORE;
		SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
		const Rect r = layout(w, h);
		if (r.w > 0 && r.h > 0) {
			const SDL_GPUViewport vp{static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.w),
			                         static_cast<float>(r.h), 0, 1};
			SDL_SetGPUViewport(pass, &vp);
			const SDL_Rect scissor{r.x, r.y, r.w, r.h};
			SDL_SetGPUScissor(pass, &scissor);
			SDL_BindGPUGraphicsPipeline(pass, pipeline_);
			const SDL_GPUTextureSamplerBinding binding{screen_, sampler_};
			SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
			int32_t filter = 2;
			switch (config().filter) {
			case ScaleFilter::nearest: filter = 0; break;
			case ScaleFilter::linear: filter = 1; break;
			case ScaleFilter::pixelart: filter = 2; break;
			}
			const ShaderParams params{{r.x, r.y, r.w, r.h},
			                          {static_cast<int32_t>(screen_w_), static_cast<int32_t>(screen_h_), filter, 0}};
			SDL_PushGPUFragmentUniformData(cmd, 0, &params, sizeof params);
			SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
		}
		if (with_overlay) overlay::render_gpu(cmd, pass);
		SDL_EndGPURenderPass(pass);
	}

	Result fail(const char* what) {
		// Only the first few are logged; the frame is retried regardless.
		if (failures_++ < 8) PLATFORM_WARN("%s: %s", what, SDL_GetError());
		return Result::failed;
	}

	SDL_GPUDevice* dev_ = nullptr;
	SDL_Window* window_ = nullptr; // claimed
	SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
	SDL_GPUSampler* sampler_ = nullptr;
	SDL_GPUTexture* screen_ = nullptr;
	SDL_GPUTransferBuffer* upload_ = nullptr;
	uint32_t screen_w_ = 0, screen_h_ = 0;
	SDL_GPUTextureFormat format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
	SDL_GPUPresentMode mode_ = SDL_GPU_PRESENTMODE_VSYNC;
	uint32_t failures_ = 0;
};

// ------------------------------------------------------------ SDL_Renderer

// The fallback when SDL_GPU is unavailable (no Vulkan driver, for example).
class RendererPresenter final : public Presenter {
public:
	static std::unique_ptr<Presenter> create(SDL_Window* window) {
		SDL_SetHint(SDL_HINT_RENDER_DRIVER, "vulkan,metal,direct3d12,opengl,software");
		SDL_Renderer* r = SDL_CreateRenderer(window, nullptr);
		if (!r) {
			PLATFORM_WARN("SDL_CreateRenderer: %s", SDL_GetError());
			return nullptr;
		}
		// Waiting for vblank in SDL_RenderPresent would block the game thread;
		// presents are paced to the refresh rate instead.
		SDL_SetRenderVSync(r, SDL_RENDERER_VSYNC_DISABLED);
		overlay::PresenterInfo info;
		info.api = std::string("SDL_Renderer ") + SDL_GetRendererName(r);
		info.mode = "paced to the refresh rate, no waiting for vblank";
		PLATFORM_INFO("presentation: %s, %s", info.api.c_str(), info.mode.c_str());
		auto p = std::make_unique<RendererPresenter>();
		p->renderer_ = r;
		overlay::init_renderer(window, r, info);
		return p;
	}

	~RendererPresenter() override {
		overlay::shutdown();
		if (texture_) SDL_DestroyTexture(texture_);
		if (renderer_) SDL_DestroyRenderer(renderer_);
	}

	void resize_screen(uint32_t w, uint32_t h) override {
		if (texture_) SDL_DestroyTexture(texture_);
		texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING,
		                             static_cast<int>(w), static_cast<int>(h));
		if (!texture_) platform::fatal("SDL_CreateTexture: %s", SDL_GetError());
		apply_filter();
		screen_w_ = w;
	}

	void apply_filter() override {
		if (!texture_) return;
		SDL_ScaleMode sm = SDL_SCALEMODE_PIXELART;
		switch (config().filter) {
		case ScaleFilter::nearest: sm = SDL_SCALEMODE_NEAREST; break;
		case ScaleFilter::linear: sm = SDL_SCALEMODE_LINEAR; break;
		case ScaleFilter::pixelart: sm = SDL_SCALEMODE_PIXELART; break;
		}
		SDL_SetTextureScaleMode(texture_, sm);
	}

	Result present(const Rect* damage) override {
		if (damage) upload(*damage);
		int w = 0, h = 0;
		SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
		draw(w, h);
		const int damage_xywh[4] = {damage ? damage->x : 0, damage ? damage->y : 0, damage ? damage->w : 0,
		                            damage ? damage->h : 0};
		if (overlay::build(damage ? damage_xywh : nullptr)) overlay::render_renderer(renderer_);
		SDL_RenderPresent(renderer_);
		return Result::presented;
	}

	SDL_Surface* capture(int w, int h, const Rect* damage) override {
		if (damage) upload(*damage);
		SDL_Texture* target = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
		if (!target) return nullptr;
		SDL_SetRenderTarget(renderer_, target);
		draw(w, h);
		SDL_Surface* shot = SDL_RenderReadPixels(renderer_, nullptr);
		SDL_SetRenderTarget(renderer_, nullptr);
		SDL_DestroyTexture(target);
		return shot;
	}

private:
	void upload(const Rect& r) {
		const SDL_Rect sr{r.x, r.y, r.w, r.h};
		SDL_UpdateTexture(texture_, &sr, g_screen.data() + static_cast<size_t>(r.y) * screen_w_ + r.x,
		                  static_cast<int>(screen_w_ * 4));
	}

	void draw(int w, int h) {
		SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
		SDL_RenderClear(renderer_);
		const Rect r = layout(w, h);
		const SDL_FRect dst{static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.w),
		                    static_cast<float>(r.h)};
		SDL_RenderTexture(renderer_, texture_, nullptr, &dst);
	}

	SDL_Renderer* renderer_ = nullptr;
	SDL_Texture* texture_ = nullptr;
	uint32_t screen_w_ = 0;
};

std::unique_ptr<Presenter> create_presenter(SDL_Window* window) {
	const PresentBackend backend = config().backend;
	if (backend != PresentBackend::renderer) {
		if (auto p = GpuPresenter::create(window)) return p;
		if (backend == PresentBackend::gpu) platform::fatal("SDL_GPU presentation unavailable (Backend=gpu)");
		PLATFORM_WARN("SDL_GPU unavailable; presenting with SDL_Renderer");
	}
	if (auto p = RendererPresenter::create(window)) return p;
	platform::fatal("no way to present to the window");
}

void resize_screen() {
	platform::surface::forget_waiting_rows();
	g_screen.assign(static_cast<size_t>(g_mode.width) * g_mode.height, 0);
	if (g_presenter) g_presenter->resize_screen(g_mode.width, g_mode.height);
	g_dirty = true;
	g_dirty_x0 = g_dirty_y0 = 0;
	g_dirty_x1 = static_cast<int>(g_mode.width);
	g_dirty_y1 = static_cast<int>(g_mode.height);
}

struct Size {
	uint32_t width, height;
};

// A game width made even, by rounding down. jgl rounds a 16-bit surface's
// rows up to whole dwords, so a screen-wide surface of odd width has a pitch
// a pixel wider than its width; the masked sprite draw (jgl's sprite slot
// 0x58, as in the original) steps its rows by the surface's width, and so
// shears what it draws there by a pixel a row (the multiplayer players'
// list's arrow). Every mode the original offered had an even width.
uint32_t even_width(uint32_t width) { return width & ~1u; }

// The game resolution for a window of pw x ph pixels at UI scale `scale`: an
// explicit GameWidth or GameHeight, else the pixels divided by the scale, at
// least 1024x768, which the game's screens are laid out for, with the width
// made even.
Size fit(int pw, int ph, float scale, bool warn) {
	const Config& cfg = config();
	const uint32_t gw = cfg.game_width > 0 ? static_cast<uint32_t>(cfg.game_width) : static_cast<uint32_t>(std::lround(pw / scale));
	const uint32_t gh = cfg.game_height > 0 ? static_cast<uint32_t>(cfg.game_height) : static_cast<uint32_t>(std::lround(ph / scale));
	if (warn && ((cfg.game_width > 0 && gw < 1024) || (cfg.game_height > 0 && gh < 768)))
		PLATFORM_WARN("GameWidth/GameHeight %ux%u raised to the minimum of 1024x768", gw, gh);
	else if (warn && cfg.game_width > 0 && gw != even_width(gw))
		PLATFORM_WARN("GameWidth %u rounded down to %u: the game's widths are even", gw, even_width(gw));
	return {even_width(std::max<uint32_t>(gw, 1024)), std::max<uint32_t>(gh, 768)};
}

float window_scale() {
	return config().scale > 0 ? static_cast<float>(config().scale) : std::max(1.0f, SDL_GetWindowDisplayScale(g_window));
}

// The game resolution the window has room for now.
Size fit_window() {
	int pw = 0, ph = 0;
	SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
	return fit(pw, ph, window_scale(), false);
}

// A resolution that follows the window: wanted since a window event, or
// asked for by a script (which deterministic mode and pinned sizes obey).
bool g_fit_wanted = false;
std::optional<Size> g_fit_request;

// Whether window events may change the resolution: not in deterministic
// mode, nor where the game keeps conquests.ini's mode or both sizes are
// pinned, nor while the game has its own mode set (the intro's 640x480).
bool fit_offered() {
	const Config& cfg = config();
	return !platform::clock::deterministic() && !game_chooses_display() && !(cfg.game_width > 0 && cfg.game_height > 0) &&
	       g_ready && g_mode.width == g_desktop.width && g_mode.height == g_desktop.height;
}

// After a window event: a fit wanted where the window has room for another
// resolution, and the game's wait woken to take it.
void note_window_size() {
	if (!fit_offered()) return;
	const Size size = fit_window();
	if (size.width == g_desktop.width && size.height == g_desktop.height) return;
	g_fit_wanted = true;
	game_window::post_display_change();
}

void add_mode(uint32_t w, uint32_t h) {
	for (uint32_t bpp : {16u, 32u}) {
		const Mode m{w, h, bpp, 60};
		if (std::none_of(g_modes.begin(), g_modes.end(), [&](const Mode& o) {
			    return o.width == m.width && o.height == m.height && o.bpp == m.bpp;
		    }))
			g_modes.push_back(m);
	}
}

} // namespace

void init() {
	std::lock_guard lk(g_lock);
	if (g_ready) return;
	const Config& cfg = config();

	// The desktop in window coordinates: scaled desktops (Wayland, macOS)
	// report their logical size, with the pixel density on the side.
	const SDL_DisplayID disp = SDL_GetPrimaryDisplay();
	const SDL_DisplayMode* dm = SDL_GetDesktopDisplayMode(disp);
	int desk_w = dm ? dm->w : 1920, desk_h = dm ? dm->h : 1080;
	const float desk_density = dm && dm->pixel_density > 0 ? dm->pixel_density : 1.0f;

#ifdef SDL_PLATFORM_IOS
	// An iOS app's window is the whole screen, landscape (its Info.plist,
	// tools/bundle-ios.sh), whichever way the device was held as it started,
	// and the home indicator's swipe needs a second swipe so that it doesn't
	// take the game's drags along the bottom edge.
	if (desk_h > desk_w) std::swap(desk_w, desk_h);
	const bool fullscreen = true;
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
	SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
#else
	const bool fullscreen = cfg.fullscreen;
#endif
	// The size the window had when the game last closed, if the desktop
	// still has room for it.
	int win_w = cfg.window_width, win_h = cfg.window_height;
	if (win_w <= 0 || win_h <= 0 || win_w > desk_w || win_h > desk_h) {
		// Largest window that fits comfortably on the desktop.
		win_w = static_cast<int>(desk_w * 0.85f);
		win_h = static_cast<int>(desk_h * 0.85f);
	}
	// That is also the size to return to when leaving fullscreen. Without a
	// fullscreen mode set, SDL's fullscreen is borderless at the desktop mode.
	SDL_WindowFlags flags = SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE;
	if (cfg.high_dpi) flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
	if (fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Civilization III");
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, win_w);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, win_h);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, static_cast<Sint64>(flags));
	// On macOS SDL otherwise gives every window an OpenGL context, which the
	// offscreen driver can only make through EGL, absent there. The presenter
	// sets the window up for its backend (SDL_GPU claims it, SDL_Renderer
	// recreates it as its driver needs).
	SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN, true);
	g_window = SDL_CreateWindowWithProperties(props);
	SDL_DestroyProperties(props);
	if (!g_window) platform::fatal("SDL_CreateWindow: %s", SDL_GetError());
	g_fullscreen = fullscreen;
	g_windowed_w = win_w;
	g_windowed_h = win_h;
	// A test run that shows nothing needs no GPU or software renderer: the game
	// draws into g_screen, which is what its screen hash and `shot` read.
	if (const char* v = std::getenv("CIV3R_HEADLESS"); !v || !*v || std::strcmp(v, "0") == 0)
		g_presenter = create_presenter(g_window);

	// Game resolution: explicit, or the window's pixel size (the desktop's,
	// fullscreen) divided by the UI scale (by default the desktop's scale
	// factor, so the game's 2D art keeps its intended physical size on HiDPI
	// screens).
	int pw = 0, ph = 0;
	if (fullscreen) {
		const float d = cfg.high_dpi ? desk_density : 1.0f;
		pw = static_cast<int>(std::lround(desk_w * d));
		ph = static_cast<int>(std::lround(desk_h * d));
	} else {
		SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
	}
	const float scale = window_scale();
	const auto [gw, gh] = fit(pw, ph, scale, true);
	g_desktop = {gw, gh, 32, 60};
	g_mode = g_desktop;
	PLATFORM_INFO("window %dx%d px%s (density %.2f, scale %.2f); game resolution %ux%u", pw, ph,
	        fullscreen ? " fullscreen" : "", SDL_GetWindowPixelDensity(g_window), scale, gw, gh);

	// Modes offered to the game: the "desktop" plus the classic Civ3 modes
	// and 640x480 for the intro movie, in 16 and 32 bpp.
	const uint32_t sizes[][2] = {{640, 480}, {800, 600}, {1024, 768}, {1152, 864}, {1280, 1024}, {1600, 1200}, {gw, gh}};
	for (auto& s : sizes) add_mode(s[0], s[1]);
	resize_screen();
	update_pacing();
	// Test runs keep no size: theirs must not decide the next run's.
	if (g_presenter && !platform::clock::deterministic())
		platform::host::at_process_exit([] {
			int w = 0, h = 0;
			{
				std::lock_guard lk(g_lock);
				w = g_windowed_w;
				h = g_windowed_h;
			}
			save_window_size(w, h);
		});
	g_ready = true;
}

bool ready() { return g_ready; }
Mode desktop_mode() { return g_desktop; }
Mode current_mode() {
	std::lock_guard lk(g_lock);
	return g_mode;
}
const std::vector<Mode>& modes() { return g_modes; }

bool set_mode(const Mode& m) {
	std::lock_guard lk(g_lock);
	auto it = std::find_if(g_modes.begin(), g_modes.end(), [&](const Mode& o) {
		return o.width == m.width && o.height == m.height && (m.bpp == 0 || o.bpp == m.bpp);
	});
	if (it == g_modes.end()) return false;
	g_mode = *it;
	if (m.hz) g_mode.hz = m.hz;
	PLATFORM_INFO("display mode -> %ux%u %ubpp", g_mode.width, g_mode.height, g_mode.bpp);
	resize_screen();
	return true;
}

void restore_desktop_mode() { host::display::set_mode(g_desktop); }

uint32_t* screen() {
	platform::surface::convert_waiting_rows();
	return g_screen.data();
}
uint32_t* screen_without_waiting() { return g_screen.data(); }
bool shows_screen() { return g_presenter != nullptr; }
uint32_t screen_pitch() { return g_mode.width; }

void damage(int x, int y, int w, int h) {
	std::lock_guard lk(g_lock);
	const int x1 = std::min<int>(x + w, static_cast<int>(g_mode.width));
	const int y1 = std::min<int>(y + h, static_cast<int>(g_mode.height));
	x = std::max(x, 0);
	y = std::max(y, 0);
	if (x >= x1 || y >= y1) return;
	if (!g_dirty) {
		g_dirty_x0 = x; g_dirty_y0 = y; g_dirty_x1 = x1; g_dirty_y1 = y1;
	} else {
		g_dirty_x0 = std::min(g_dirty_x0, x); g_dirty_y0 = std::min(g_dirty_y0, y);
		g_dirty_x1 = std::max(g_dirty_x1, x1); g_dirty_y1 = std::max(g_dirty_y1, y1);
	}
	g_dirty = true;
}

void present(bool force) {
	profile::Span measured(profile::Phase::Present);

	std::lock_guard lk(g_lock);
	if (!g_presenter) return;
	if (force || overlay::wants_frame()) g_redraw = true;
	if (!g_ready || !g_shown || (!g_dirty && !g_redraw)) return;
	// Swapchains and renderers belong to the window's thread.
	if (!SDL_IsMainThread()) return;
	// Nothing would be seen, and some drivers wait for a hidden window.
	const bool hidden = SDL_GetWindowFlags(g_window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED);
	if (hidden != g_hidden) {
		PLATFORM_DEBUG("present: window %s", hidden ? "hidden, minimized or occluded; holding frames" : "visible again");
		g_hidden = hidden;
	}
	if (hidden) return;
	const auto start = Clock::now();
	if (start - g_last_present < g_min_interval) return;
	const Rect r = damage_rect();
	const Result res = g_presenter->present(g_dirty ? &r : nullptr);
	if (res == Result::presented) {
		g_dirty = g_redraw = false;
		g_last_present = start;
	}
	note_present(start, res);
	if (res != Result::failed)
		overlay::note_present(res == Result::presented, std::chrono::duration<double>(Clock::now() - start).count());
}

double paced_rate() { return g_min_interval.count() ? 1.0 / std::chrono::duration<double>(g_min_interval).count() : 0.0; }

bool handle_event(const SDL_Event& ev) {
	switch (ev.type) {
	case SDL_EVENT_KEY_DOWN:
		// Alt+Enter toggles fullscreen; the game does not see the Enter.
		if (ev.key.key == SDLK_RETURN && (ev.key.mod & SDL_KMOD_ALT) && !(ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
			if (!ev.key.repeat) set_fullscreen(!fullscreen());
			g_alt_enter = true;
			return true;
		}
		return false;
	case SDL_EVENT_KEY_UP:
		if (ev.key.key == SDLK_RETURN && g_alt_enter) {
			g_alt_enter = false;
			return true;
		}
		return false;
	case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
	case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN: {
		std::lock_guard lk(g_lock);
		g_fullscreen = ev.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN;
		if (g_window) SDL_SetWindowMouseGrab(g_window, g_clip_wanted && g_fullscreen);
		g_redraw = true;
		note_window_size();
		return false;
	}
	case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
	case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED: {
		std::lock_guard lk(g_lock);
		update_pacing();
		g_redraw = true;
		return false;
	}
	case SDL_EVENT_WINDOW_RESIZED:
	case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
	case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: {
		std::lock_guard lk(g_lock);
		// g_fullscreen is set as fullscreen is asked for, before the window's
		// flags say so: the resize into fullscreen is not kept either.
		if (ev.type == SDL_EVENT_WINDOW_RESIZED && g_window && !g_fullscreen &&
		    !(SDL_GetWindowFlags(g_window) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) {
			g_windowed_w = ev.window.data1;
			g_windowed_h = ev.window.data2;
		}
		g_redraw = true;
		note_window_size();
		return false;
	}
	case SDL_EVENT_WINDOW_SHOWN:
	case SDL_EVENT_WINDOW_RESTORED:
	case SDL_EVENT_WINDOW_EXPOSED: {
		std::lock_guard lk(g_lock);
		g_redraw = true;
		return false;
	}
	default: return false;
	}
}

bool fit_wanted() { return g_fit_wanted; }

std::optional<std::pair<uint32_t, uint32_t>> refit() {
	std::lock_guard lk(g_lock);
	if (!g_ready || !g_fit_wanted) return std::nullopt;
	const Size size = g_fit_request ? *g_fit_request : fit_window();
	g_fit_wanted = false;
	g_fit_request.reset();
	if (size.width == g_desktop.width && size.height == g_desktop.height) return std::nullopt;
	g_desktop.width = g_mode.width = size.width;
	g_desktop.height = g_mode.height = size.height;
	add_mode(size.width, size.height);
	resize_screen();
	PLATFORM_INFO("game resolution -> %ux%u", size.width, size.height);
	return std::pair{size.width, size.height};
}

void request_fit(uint32_t width, uint32_t height) {
	std::lock_guard lk(g_lock);
	g_fit_request = Size{even_width(std::max<uint32_t>(width, 1024)), std::max<uint32_t>(height, 768)};
	g_fit_wanted = true;
	game_window::post_display_change();
	// The window follows where its size is what decides the resolution.
	const Config& cfg = config();
	if (!g_window || (cfg.game_width > 0 && cfg.game_height > 0)) return;
	int ww = 0, wh = 0;
	SDL_GetWindowSize(g_window, &ww, &wh);
	const float k = window_scale() / SDL_GetWindowPixelDensity(g_window);
	if (cfg.game_width <= 0) ww = static_cast<int>(std::lround(g_fit_request->width * k));
	if (cfg.game_height <= 0) wh = static_cast<int>(std::lround(g_fit_request->height * k));
	SDL_SetWindowSize(g_window, ww, wh);
}

bool fullscreen() {
	std::lock_guard lk(g_lock);
	return g_fullscreen;
}

void set_fullscreen(bool on) {
	std::lock_guard lk(g_lock);
	if (!g_window) return;
	// No fullscreen mode: borderless at the desktop's mode. The change may
	// complete asynchronously (SDL_EVENT_WINDOW_ENTER/LEAVE_FULLSCREEN).
	SDL_SetWindowFullscreenMode(g_window, nullptr);
	if (!SDL_SetWindowFullscreen(g_window, on)) {
		PLATFORM_WARN("SDL_SetWindowFullscreen: %s", SDL_GetError());
		return;
	}
	PLATFORM_INFO("fullscreen %s", on ? "on" : "off");
	g_fullscreen = on;
	SDL_SetWindowMouseGrab(g_window, g_clip_wanted && on);
	g_redraw = true;
}

void apply_settings() {
	std::lock_guard lk(g_lock);
	if (g_presenter) g_presenter->apply_filter();
	g_redraw = true;
	note_window_size();
}

bool window_to_screen(float wx, float wy, int* sx, int* sy) {
	std::lock_guard lk(g_lock);
	float kx, ky;
	int pw, ph;
	pixel_ratio(&kx, &ky, &pw, &ph);
	const Rect r = layout(pw, ph);
	const float fx = (wx * kx - r.x) * g_mode.width / std::max(r.w, 1);
	const float fy = (wy * ky - r.y) * g_mode.height / std::max(r.h, 1);
	*sx = std::clamp(static_cast<int>(std::floor(fx)), 0, static_cast<int>(g_mode.width) - 1);
	*sy = std::clamp(static_cast<int>(std::floor(fy)), 0, static_cast<int>(g_mode.height) - 1);
	return fx >= 0 && fy >= 0 && fx < g_mode.width && fy < g_mode.height;
}

void screen_to_window(int sx, int sy, float* wx, float* wy) {
	std::lock_guard lk(g_lock);
	float kx, ky;
	int pw, ph;
	pixel_ratio(&kx, &ky, &pw, &ph);
	const Rect r = layout(pw, ph);
	*wx = (r.x + (sx + 0.5f) * r.w / g_mode.width) / kx;
	*wy = (r.y + (sy + 0.5f) * r.h / g_mode.height) / ky;
}

SDL_Window* window() { return g_window; }

void set_title(const char* title) {
	if (g_window) SDL_SetWindowTitle(g_window, title);
}

void show() {
	std::lock_guard lk(g_lock);
	if (!g_window || g_shown) return;
	SDL_ShowWindow(g_window);
	g_shown = true;
	present(true);
}

void set_cursor_visible(bool visible) {
	if (visible) SDL_ShowCursor();
	else SDL_HideCursor();
}

void set_cursor_clip(bool clip) {
	std::lock_guard lk(g_lock);
	g_clip_wanted = clip;
	if (g_window) SDL_SetWindowMouseGrab(g_window, clip && g_fullscreen);
}

bool save_presented(const std::string& path, int width, int height) {
	std::lock_guard lk(g_lock);
	if (!g_ready || !g_presenter) return false;
	if (width <= 0 || height <= 0) SDL_GetWindowSizeInPixels(g_window, &width, &height);
	if (width <= 0 || height <= 0) return false;
	const Rect r = damage_rect();
	SDL_Surface* shot = g_presenter->capture(width, height, g_dirty ? &r : nullptr);
	// The damage is in the texture now; the window still has to show it.
	if (g_dirty) {
		g_dirty = false;
		g_redraw = true;
	}
	const bool ok = shot && SDL_SavePNG(shot, path.c_str());
	SDL_DestroySurface(shot);
	if (!ok) {
		PLATFORM_WARN("saving the presented image to %s: %s", path.c_str(), SDL_GetError());
		return false;
	}
	PLATFORM_INFO("presented image (%dx%d) saved to %s", width, height, path.c_str());
	return true;
}

} // namespace platform::host::display

namespace platform::display {

namespace {
void ensure_ready() {
	if (!platform::host::display::ready()) platform::host::display::init();
}
} // namespace

std::span<const Mode> modes() {
	ensure_ready();
	return platform::host::display::modes();
}

Mode current_mode() {
	ensure_ready();
	return platform::host::display::current_mode();
}

Mode desktop_mode() {
	ensure_ready();
	return platform::host::display::desktop_mode();
}

bool set_mode(const Mode& mode) {
	platform::host::rounds::effect("display::set_mode");
	return platform::host::display::set_mode(mode);
}

void restore_desktop_mode() {
	platform::host::rounds::effect("display::restore_desktop_mode");
	platform::host::display::restore_desktop_mode();
}

} // namespace platform::display
