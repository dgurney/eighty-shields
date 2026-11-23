// The pictures' surface of the interface's art loaders (civ3/ui/interface_art.cpp,
// civ3/ui/control_art.cpp), which read a picture where its path changed and
// cut it into sprites.
#pragma once

#include "civ3/crt/strings.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_transparent);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);

namespace civ3::ui {

// The pictures' surface of a loader, where the original's frame has it (its
// address is passed on), and the loader's calls below its frame.
class Art {
public:
	Art(rc::Cpu& c, uint32_t depth, uint32_t surface_at) : c_(c), depth_(depth), surface_(c.esp - surface_at) {
		method_at(c_, depth_, civ3_surface_construct, surface_);
	}
	Art(const Art&) = delete;
	Art& operator=(const Art&) = delete;
	~Art() { method_at(c_, depth_, civ3_surface_destruct, surface_); }

	uint32_t surface() const { return surface_; }
	// The path of `name` as the scenario resolves it.
	uint32_t resolve(uint32_t name) const {
		return direct_at<paths::scenario_resolve>(c_, depth_, the_scenario(c_), gaddr<const char>(name), true).addr;
	}
	// Whether `path` differs, case aside, from the path at `loaded`, which
	// the loaders keep of each picture they read; it is kept there anew if so.
	bool changed(uint32_t path, uint32_t loaded) const {
		if (crt::same_ignoring_case(c_, path, loaded)) return false;
		copy_str(c_, loaded, path);
		return true;
	}
	// The picture at `path` read into the surface: 0, or its error.
	uint32_t read(uint32_t path) const { return method_at(c_, depth_, civ3_pcx_read, surface_, {path, 0, 0, 0x100, 2}); }
	// The surface's blue (0xfd) and its 0xff made transparent.
	void transparent() const { method_at(c_, depth_, civ3_surface_set_transparent, surface_, {0xfd, 0xff}); }
	// The surface's jgl surface's width or height, 0 without one.
	int32_t size(uint32_t slot) const {
		const uint32_t jgl = Surface(c_, surface_).jgl_surface();
		return jgl ? static_cast<int32_t>(virtual_at(c_, depth_, jgl, slot)) : 0;
	}
	int32_t width() const { return size(jgl_surface::width); }
	int32_t height() const { return size(jgl_surface::height); }
	// The sprite at `sprite` cut from the surface.
	void cut(uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flag) const {
		method_at(c_, depth_, civ3_sprite_from_surface, sprite, {surface_, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(w),
	                                                             static_cast<uint32_t>(h), 1, flag});
	}
	void release() const { method_at(c_, depth_, civ3_surface_release, surface_); }

private:
	rc::Cpu& c_;
	uint32_t depth_, surface_;
};

} // namespace civ3::ui
