// Surface helper for art loaders that reload a PCX on path change and slice it into sprites.
#pragma once

#include "civ3/crt/strings.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/state.h"

namespace civ3::ui {

// Matches lstrcpynA: copies up to buffer-1 bytes and NUL-terminates without zeroing trailing bytes.
inline void copy_art_line(Text<0x104> destination, gaddr<const char> source) {
	const Bytes text(source);
	uint32_t k = 0;
	for (; k + 1 < Text<0x104>::count; ++k) {
		const uint8_t ch = text.at<uint8_t>(k);
		if (!ch) break;
		destination.bytes()[k] = ch;
	}
	destination.bytes()[k] = 0;
}

class Art {
public:
	Art()
		: surface_(local_view<Surface>(storage_)) {
		engine::surface_construct(surface_);
	}
	Art(const Art&) = delete;
	Art& operator=(const Art&) = delete;
	~Art() { engine::surface_destruct(surface_); }

	Surface surface() const { return surface_; }
	Surface surface_view() const { return surface_; }
	gaddr<char> resolve(gaddr<const char> name) const {
		return paths::scenario_resolve(the_scenario(), name, true);
	}

	// Keep the new path for the next call, without writing past its terminator.
	bool changed(gaddr<char> path, Text<0x104> loaded) const { return changed(path, loaded.ptr()); }
	bool changed(gaddr<char> path, gaddr<char> loaded) const {
		if (crt::same_ignoring_case(path, loaded)) return false;
		Bytes(loaded).strcpy(Bytes(path));
		return true;
	}
	uint32_t read(gaddr<char> path) const {
		return engine::pcx_read(surface_, path, civ3::Palette::none(), 0, 0x100, 2);
	}

	void transparent() const { engine::surface_set_transparent(surface_, 0xfd, 0xff); }
	int32_t width() const {
		const JglSurface jgl(surface_.jgl_surface());
		return jgl ? static_cast<int32_t>(jgl.width()) : 0;
	}
	int32_t height() const {
		const JglSurface jgl(surface_.jgl_surface());
		return jgl ? static_cast<int32_t>(jgl.height()) : 0;
	}
	void cut(Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flag) const {
		engine::sprite_from_surface(sprite, surface_, x, y, w, h, 1, flag);
	}
	void release() const { engine::surface_release(surface_); }

private:
	Surface::Layout storage_{};
	Surface surface_;
};

} // namespace civ3::ui
