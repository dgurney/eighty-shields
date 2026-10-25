// The scenario list (civ3/include/civ3/game/scenario_list.h,
// docs/re/exe-os.md, 3.5).
//
// The folders are listed with the platform's directory search, as the
// originals list them with FindFirstFileA, whose find data nothing reads
// but the attributes, which tell the directories, left out, and the name,
// which the lists' add copies from where the list's `name` points: where
// the originals' frames have the data's cFileName, so that the list keeps
// the same pointer. The lists' add, sort and constructor, the list box's
// and its window's methods, the scenario's load for a description and the
// screen's methods stay recompiled; the lists' cursor moves and current
// item, which the originals call or inline, are the view's. Each pattern
// and path is built in the game's temporary string as the originals'
// string copies leave it.
//
// The calls go from the originals' depths where a local's address goes to
// a callee: the find data's name (through the list's `name`) and the
// request mask of the scenario's load. The set-up copies Latest Scenario
// on the host, where the original copies it into a buffer of its frame
// that only it and _stricmp read. The code is the same in both releases.

#include "civ3/game/scenario_list.h"

#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "platform/file.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>
#ifdef _WIN32
// The UCRT's name for it; it folds ASCII only in the C locale.
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif

CIV3_HAND_WRITTEN(atexit);
CIV3_RECOMPILED(name_list_construct);
CIV3_RECOMPILED(name_list_add);
CIV3_RECOMPILED(name_list_sort);
CIV3_RECOMPILED(list_box_clear);
CIV3_RECOMPILED(list_box_add);
CIV3_RECOMPILED(list_box_select);
CIV3_RECOMPILED(window_set_bounds);
CIV3_RECOMPILED(window_set_font);
CIV3_RECOMPILED(window_set_text_color);
CIV3_RECOMPILED(font_get);
CIV3_RECOMPILED(scenario_reload);
CIV3_RECOMPILED(scenario_screen_describe);

namespace {

namespace file = platform::file;
namespace globals = civ3::globals;
namespace paths = civ3::paths;

using civ3::gaddr;
using civ3::ListBox;
using civ3::ListBoxBase;
using civ3::NameItem;
using civ3::NameList;
using civ3::NameNode;
using civ3::ScenarioScreen;
using rc::Cpu;

uint32_t rd32(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
std::string text(const Cpu& c, uint32_t a) { return civ3::ptr(c, a); }

// strcpy's: the bytes and the NUL.
void put(Cpu& c, uint32_t to, std::string_view s) {
	std::memmove(civ3::ptr(c, to), s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

// The three lists, in the order the originals go through them: the
// current folder's BIQ files, the BIX files and the other folders' BIQs,
// and the BIC files.
std::array<NameList, 3> lists(const Cpu& c) {
	return {NameList(c.mem, globals::scenario_list_biq), NameList(c.mem, globals::scenario_list_bix),
	        NameList(c.mem, globals::scenario_list_bic)};
}

// The folder the screen lists: Conquests!' (0x005a1750's) or the Scenarios
// folders (0x005a1740's).
std::string folder(const Cpu& c, ScenarioScreen screen) {
	return text(c, screen.scenarios() ? globals::str_scenarios : globals::str_conquests_folder);
}

// The scenario files' extensions, by the pointers to "BIC", "BIX" and
// "BIQ".
enum class Extension : uint32_t { bic, bix, biq };
std::string extension(const Cpu& c, Extension e) {
	return text(c, rd32(c, globals::scenario_extensions + 4 * static_cast<uint32_t>(e)));
}

// The folder of the game a tag names, which the scenario keeps:
// Civilization III's for "BIC ", Play the World's for "BICX", none for the
// current folder's.
std::string root(Cpu& c, uint32_t depth, uint32_t tag) {
	if (tag == civ3::tag_civ3)
		return text(c, civ3::direct_at<paths::scenario_civ3_folder>(c, depth, civ3::the_scenario(c)).addr);
	if (tag == civ3::tag_ptw)
		return text(c, civ3::direct_at<paths::scenario_ptw_folder>(c, depth, civ3::the_scenario(c)).addr);
	return {};
}

// The files that `pattern` finds, but the directories, added to `list`
// with `tag` and the next ids, the pattern in the game's temporary string.
// Each name goes where the originals' find data has its cFileName, `name_at`
// below c.esp, for the list's `name`.
void list_files(Cpu& c, uint32_t depth, uint32_t name_at, NameList list, const std::string& pattern, uint32_t tag,
                int32_t& id) {
	put(c, globals::temp_str, pattern);
	const file::Found first = file::find_first(c, globals::temp_str);
	if (first.error != file::Error::none) return;
	file::Entry found = first.entry;
	do {
		if (found.directory) continue;
		put(c, c.esp - name_at, found.name);
		list.name().set(c.esp - name_at);
		list.unknown_20() = 0;
		list.tag() = tag;
		civ3::method_at(c, depth, civ3_name_list_add, list.addr, {static_cast<uint32_t>(id++)});
	} while (file::find_next(c, first.search, found) == file::Error::none);
	file::find_close(c, first.search);
}

// An object deleted through its virtual base, the base at the offset that
// the vbtable at its start gives: the base's slot 0 with 1.
void delete_object(Cpu& c, uint32_t depth, uint32_t object) {
	civ3::virtual_at(c, depth, object + rd32(c, rd32(c, object) + 4), 0, {1});
}

// The screen's display's pixel format (jgl's slot 0xb4): RGB565 or 555.
bool rgb565(Cpu& c) { return civ3::call_virtual(c, rd32(c, globals::jgl), 0xb4) == 1; }

// The sprites' field that the set-up reads of the icons: their width.
constexpr uint32_t sprite_width = 0x18;

} // namespace

void civ3::scenario_list::fill(Cpu& c, ScenarioScreen screen) {
	constexpr uint32_t depth = 0x154, name_at = 0x114;
	const auto [biq, bix, bic] = lists(c);
	const std::string any = text(c, globals::str_any_extension);
	int32_t id = 0;
	// Each folder's root asked for before the folder is listed.
	const auto search = [&](uint32_t tag, Extension e, NameList list) {
		const std::string r = root(c, depth, tag);
		list_files(c, depth, name_at, list, r + folder(c, screen) + any + extension(c, e), tag, id);
	};
	if (!screen.scenarios()) {
		search(tag_conquests, Extension::biq, biq);
	} else {
		search(tag_conquests, Extension::biq, biq);
		search(tag_ptw, Extension::biq, bix);
		search(tag_civ3, Extension::biq, bix);
		search(tag_ptw, Extension::bix, bix);
		search(tag_civ3, Extension::bix, bix);
		search(tag_conquests, Extension::bix, bix);
		search(tag_civ3, Extension::bic, bic);
		search(tag_ptw, Extension::bic, bic);
		search(tag_conquests, Extension::bic, bic);
	}
	// By name without case (1; 0 sorts with strcmp).
	for (const NameList list : {bic, bix, biq}) method_at(c, depth, civ3_name_list_sort, list.addr, {1});
}

bool civ3::scenario_list::find(Cpu& c, ScenarioScreen screen, gaddr<const char> name) {
	constexpr uint32_t depth = 0x158, name_at = 0x114, path_size = 0x104;
	const NameList list(c.mem, globals::conquests_scenario_list);
	// The list is a static of the original's, made at its first call.
	const uint8_t made = rc::rd8(c.mem, globals::conquests_scenario_list_made);
	if (!(made & 1)) {
		rc::wr8(c.mem, globals::conquests_scenario_list_made, made | 1);
		method_at(c, depth, civ3_name_list_construct, list.addr, {1});
		call_at(c, depth, civ3_atexit, {entries::conquests_scenario_list_destruct});
	}
	std::memset(ptr(c, screen.path().addr), 0, path_size);
	RC_AUDIT_WRITE(screen.path().addr, path_size);
	int32_t id = 0;
	list_files(c, depth, name_at, list,
	           folder(c, screen) + text(c, globals::str_any_extension) + extension(c, Extension::biq), tag_conquests,
	           id);
	list.rewind();
	for (int32_t i = 0; i < list.count(); ++i) {
		if (std::strstr(ptr(c, list.current().name().get()), ptr(c, name.addr))) {
			// strcpy's, which a path longer than `path` overruns as the
			// original's does.
			put(c, globals::temp_str, folder(c, screen) + text(c, list.current().name().get()));
			put(c, screen.path().addr, text(c, globals::temp_str));
			return true;
		}
		list.advance();
	}
	// None: the list emptied, each item's name freed by the list's slot 4,
	// and the item and its node deleted.
	if (list.first()) {
		for (int32_t k = 0; k < list.count(); ++k) {
			const NameNode n(c.mem, list.first());
			list.cursor() = n.next().get();
			const uint32_t item = n.item().get();
			virtual_at(c, depth, list.addr, 4, {item});
			if (item) delete_object(c, depth, item);
			NameNode(c.mem, list.first()).item() = 0;
			if (list.first()) delete_object(c, depth, list.first());
			list.first() = list.cursor().get();
		}
		list.first() = 0;
		list.count() = 0;
	}
	list.index() = 0;
	return false;
}

void civ3::scenario_list::show(Cpu& c, ScenarioScreen screen) {
	const ListBox box = screen.list();
	rc::wr8(c.mem, screen.path().addr, 0);
	static constexpr uint32_t frame[] = {
		globals::scenario_pane_top_left, globals::scenario_pane_top_right, globals::scenario_pane_bottom_left,
		globals::scenario_pane_bottom_right, globals::scenario_pane_top, globals::scenario_pane_bottom,
		globals::scenario_pane_left, globals::scenario_pane_right, globals::scenario_pane_middle};
	for (uint32_t k = 0; k < 9; ++k) screen.frame()[k] = frame[k];
	screen.unknown_598() = 7;
	call_method(c, civ3_list_box_clear, box.addr);
	const ListBoxBase base = box.base();
	call_method(c, civ3_window_set_bounds, base.addr, {0x49, 0x73, 0x190, 0x21c, 0});
	box.row_draw() = entries::scenario_row_draw;
	// The rows 1.5 times as high as the wider of the BIC and BIX icons is
	// wide, truncated.
	const int32_t icon = std::max(Field<int32_t>(c.mem, globals::scenario_icon_bic + sprite_width).get(),
	                              Field<int32_t>(c.mem, globals::scenario_icon_bix + sprite_width).get());
	base.row_height() = static_cast<int32_t>(static_cast<uint32_t>(icon) * 3) / 2;
	base.unknown_4c() = 0x1e;
	box.unknown_40() = 0;
	box.frame() = screen.addr + static_cast<uint32_t>(offsetof(ScenarioScreenLayout, frame));
	box.unknown_18() = -1;
	box.row_color() = rgb565(c) ? 0x80004a27 : 0x80002507;
	box.unknown_20() = 0x24;
	const uint32_t font = call(c, civ3_font_get, {0x12, 0, 0});
	call_method(c, civ3_window_set_font, base.addr, {font, 0, 0});
	call_method(c, civ3_window_set_text_color, base.addr, {rgb565(c) ? 0x8000ffb9 : 0x80007fd9, 0xffffffff, 1, 1});
	for (const NameList list : lists(c)) {
		list.rewind();
		for (int32_t i = 0; i < list.count(); ++i) {
			uint32_t name = 0, id = 0;
			if (list.first()) {
				id = static_cast<uint32_t>(list.at_cursor().id().get());
				name = list.current().name().get();
			}
			call_method(c, civ3_list_box_add, box.addr, {name, id, 0});
			list.advance();
		}
	}
	call_virtual(c, base.addr, ListBoxBase::attach, {screen.addr, 0x49, 0x73, 0x20});
	// lstrcpynA's: at most 0x103 bytes of it.
	const std::string latest =
		text(c, direct<prefs::read_string>(c, gaddr<const char>(globals::str_latest_scenario),
		                                   gaddr<const char>(globals::str_none), 0)
		            .addr)
			.substr(0, 0x103);
	// The file whose path, as the list box's choice makes it, is Latest
	// Scenario without case; every list's cursor goes back to its first.
	int32_t id = -1;
	if (!latest.empty()) {
		for (const NameList list : lists(c)) {
			list.rewind();
			for (int32_t i = 0; id == -1 && i < list.count(); ++i) {
				std::string path;
				if (list.first()) path = root(c, 0, list.current().tag());
				path += folder(c, screen);
				if (list.first()) path += text(c, list.current().name().get());
				put(c, globals::temp_str, path);
				if (strcasecmp(path.c_str(), latest.c_str()) == 0)
					id = list.first() ? list.at_cursor().id().get() : 0;
				list.advance();
			}
		}
	}
	screen.previewed() = 0;
	box.selecting() = 1;
	if (id != -1)
		call_method(c, civ3_list_box_select, box.addr, {static_cast<uint32_t>(id)});
	else if (box.base().count() > 0)
		call_method(c, civ3_list_box_select, box.addr, {0});
	box.selecting() = 0;
}

void civ3::scenario_list::choose(Cpu& c, ScenarioScreen screen, int32_t id) {
	constexpr uint32_t depth = 0x24, mask_at = 0x14, mask_words = 5;
	rc::wr8(c.mem, screen.path().addr, 0);
	// Each list searched from its first node, its cursor left on the file
	// or back on the first, its index past the last.
	bool found = false;
	for (const NameList list : lists(c)) {
		if (!list.first()) continue;
		list.index() = 0;
		list.cursor() = list.first().get();
		for (int32_t i = 0; i < list.count() && !found; ++i) {
			if (list.at_cursor().id() == id) {
				const NameItem item = list.current();
				put(c, screen.path().addr,
				    root(c, depth, item.tag()) + folder(c, screen) + text(c, list.current().name().get()));
				found = true;
				break;
			}
			list.index() += 1;
			list.cursor() = list.at_cursor().next().get();
		}
		if (found) break;
	}
	// The scenario loaded whole for its description: none of the request
	// mask's bits cleared.
	const uint32_t mask = c.esp - mask_at;
	for (uint32_t k = 0; k < mask_words; ++k) rc::wr32(c.mem, mask + 4 * k, 0xffffffff);
	screen.previewed() = 0;
	if (method_at(c, depth, civ3_scenario_reload, globals::scenario, {screen.path().addr, mask})) return;
	screen.previewed() = 1;
	virtual_at(c, depth, screen.addr, ScenarioScreen::redraw);
	virtual_at(c, depth, screen.addr, ScenarioScreen::show);
	method_at(c, depth, civ3_scenario_screen_describe, screen.addr);
	virtual_at(c, depth, screen.addr, ScenarioScreen::redraw);
}

CIV3_ADAPTER(scenario_lists_fill, civ3::scenario_list::fill);
CIV3_ADAPTER(conquests_scenario_find, civ3::scenario_list::find);
CIV3_ADAPTER(scenario_screen_list, civ3::scenario_list::show);
CIV3_ADAPTER(scenario_screen_choose, civ3::scenario_list::choose);
