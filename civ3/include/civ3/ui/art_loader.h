// The pictures' surface of the interface's art loaders (civ3/ui/interface_art.cpp,
// civ3/ui/control_art.cpp), which read a picture where its path changed and
// cut it into sprites.
#pragma once

#include "civ3/crt/strings.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/bytes.h"

namespace civ3::ui {

// lstrcpynA copies at most the buffer size minus one, ending with a NUL.
// The interface and scenario text loaders leave the bytes after it alone.
inline void copy_art_line(rc::Cpu& c, Text<0x104> destination, gaddr<const char> source) {
	const Bytes text(c, source);
	uint32_t k = 0;
	for (; k + 1 < Text<0x104>::count; ++k) {
		const uint8_t ch = text.at<uint8_t>(k);
		if (!ch) break;
		destination.bytes()[k] = ch;
	}
	destination.bytes()[k] = 0;
}


// The pictures' surface of a loader, where the original's frame has it (its
// address is passed on), and the loader's calls below its frame.
class Art {
public:
	Art(rc::Cpu& c, uint32_t depth, uint32_t surface_at)
		: c_(c), depth_(depth), surface_(Frame(c).local<Surface>(surface_at)) {
		direct_at<engine::surface_construct>(c_, depth_, surface_);
	}
	Art(const Art&) = delete;
	Art& operator=(const Art&) = delete;
	~Art() { direct_at<engine::surface_destruct>(c_, depth_, surface_); }

	uint32_t surface() const { return surface_.addr; }
	Surface surface_view() const { return surface_; }
	gaddr<char> resolve(gaddr<const char> name) const {
		return direct_at<paths::scenario_resolve>(c_, depth_, the_scenario(c_), name, true);
	}
	uint32_t resolve(uint32_t name) const { return resolve(gaddr<const char>(name)).addr; }

	// Keep the new path for the next call, without writing past its terminator.
	bool changed(gaddr<char> path, Text<0x104> loaded) const { return changed(path.addr, loaded.addr); }
	bool changed(uint32_t path, uint32_t loaded) const {
		if (crt::same_ignoring_case(c_, path, loaded)) return false;
		Bytes(c_, loaded).strcpy(Bytes(c_, path));
		return true;
	}
	uint32_t read(gaddr<char> path) const {
		return direct_at<engine::pcx_read>(c_, depth_, surface_, path.addr, 0, 0, 0x100, 2);
	}
	uint32_t read(uint32_t path) const { return read(gaddr<char>(path)); }

	void transparent() const { direct_at<engine::surface_set_transparent>(c_, depth_, surface_, 0xfd, 0xff); }
	int32_t width() const {
		const JglSurface jgl(c_, surface_.jgl_surface());
		return jgl ? static_cast<int32_t>(jgl.width_at(c_, depth_)) : 0;
	}
	int32_t height() const {
		const JglSurface jgl(c_, surface_.jgl_surface());
		return jgl ? static_cast<int32_t>(jgl.height_at(c_, depth_)) : 0;
	}
	void cut(Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flag) const {
		direct_at<engine::sprite_from_surface>(c_, depth_, sprite, surface_, x, y, w, h, 1, flag);
	}
	void cut(uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flag) const {
		cut(Sprite(c_, sprite), x, y, w, h, flag);
	}
	void release() const { direct_at<engine::surface_release>(c_, depth_, surface_); }

private:
	rc::Cpu& c_;
	uint32_t depth_;
	Surface surface_;
};

} // namespace civ3::ui
