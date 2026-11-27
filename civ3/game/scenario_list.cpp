// The scenario list (civ3/include/civ3/game/scenario_list.h).
//
// The folders are listed with the platform's directory search, as the
// originals list them with FindFirstFileA, whose find data nothing reads
// but the attributes, which tell the directories, left out, and the name,
// which the lists' add copies from where the list's `name` points: where
// the originals' frames have the data's cFileName, so that the list keeps
// the same pointer. The lists' cursor moves and current item, which the
// originals call or inline, are the view's. Each pattern
// and path is built in the game's temporary string as the originals'
// string copies leave it.
//
// The calls go from the originals' depths where a local's address goes to
// a callee: the find data's name (through the list's `name`) and the
// request mask of the scenario's load. The set-up copies Latest Scenario
// on the host, where the original copies it into a buffer of its frame
// that only it and _stricmp read.

#include "platform/lifetime.h"
#include "civ3/game/image_strings.h"
#include "civ3/game/scenario_load.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/scenario_screen.h"
#include "civ3/game/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/game/scenario_list.h"

#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/crt/host.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/flc.h"
#include "civ3/game/scenario.h"
#include "platform/file.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>

namespace {
namespace source_literals {

CIV3_STRING(str_scenarios, "Scenarios\\");

} // namespace source_literals
} // namespace
#ifdef _WIN32
// The UCRT's name for it; it folds ASCII only in the C locale.
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(name_list_construct);
CIV3_HAND_WRITTEN(name_list_add);
CIV3_HAND_WRITTEN(name_list_sort);
CIV3_HAND_WRITTEN(list_part_set_bounds);
CIV3_HAND_WRITTEN(list_part_set_fonts);
CIV3_HAND_WRITTEN(list_set_normal_text_style);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(scenario_reload);
CIV3_HAND_WRITTEN(scenario_screen_describe);

namespace {

namespace file = platform::file;
namespace paths = civ3::paths;

using civ3::gaddr;
using civ3::ListBox;
using civ3::ListBoxBase;
using civ3::NameItem;
using civ3::NameList;
using civ3::NameNode;
using civ3::ScenarioScreen;
using rc::Cpu;

CIV3_GLOBAL(biq_list, scenario_list_biq, NameList);
CIV3_GLOBAL(bix_list, scenario_list_bix, NameList);
CIV3_GLOBAL(bic_list, scenario_list_bic, NameList);
CIV3_GLOBAL(conquests_list, conquests_scenario_list, NameList);
CIV3_GLOBAL(conquests_list_made, conquests_scenario_list_made, uint8_t);
CIV3_GLOBAL(pane_top_left, scenario_pane_top_left, civ3::Sprite);
CIV3_GLOBAL(pane_top_right, scenario_pane_top_right, civ3::Sprite);
CIV3_GLOBAL(pane_bottom_left, scenario_pane_bottom_left, civ3::Sprite);
CIV3_GLOBAL(pane_bottom_right, scenario_pane_bottom_right, civ3::Sprite);
CIV3_GLOBAL(pane_top, scenario_pane_top, civ3::Sprite);
CIV3_GLOBAL(pane_bottom, scenario_pane_bottom, civ3::Sprite);
CIV3_GLOBAL(pane_left, scenario_pane_left, civ3::Sprite);
CIV3_GLOBAL(pane_right, scenario_pane_right, civ3::Sprite);
CIV3_GLOBAL(pane_middle, scenario_pane_middle, civ3::Sprite);
CIV3_GLOBAL(icon_bic, scenario_icon_bic, civ3::Sprite);
CIV3_GLOBAL(icon_bix, scenario_icon_bix, civ3::Sprite);
std::string text(const Cpu& c, civ3::gaddr<const char> a) { return std::string(civ3::Bytes(c, a).str()); }
// A list item's name, as its layout types it.
std::string text(const Cpu& c, civ3::gaddr<const int8_t> a) { return text(c, a.as<const char>()); }

void put(const civ3::Bytes& to, std::string_view s) {
	to.copy(s.data(), s.size());
	to.at<uint8_t>(static_cast<uint32_t>(s.size())) = 0;
}

// The three lists, in the order the originals go through them: the
// current folder's BIQ files, the BIX files and the other folders' BIQs,
// and the BIC files.
std::array<NameList, 3> lists(const Cpu& c) {
	return {biq_list(c), bix_list(c), bic_list(c)};
}

// The folder the screen lists: Conquests!' (0x00593f30's) or the Scenarios
// folders (0x00593f20's).
std::string folder(const Cpu& c, ScenarioScreen screen) {
	return text(c, screen.scenarios() ? ::source_literals::str_scenarios.ptr() : ::civ3::source_literals::str_conquests_folder.ptr());
}

// The scenario files' extensions, by the pointers to "BIC", "BIX" and
// "BIQ".
enum class Extension : uint32_t { bic, bix, biq };
std::string extension(const Cpu& c, Extension e) {
	return text(c, ::civ3::image_strings::scenario_extensions(c)[static_cast<uint32_t>(e)].get());
}

// The folder of the game a tag names, which the scenario keeps:
// Civilization III's for "BIC ", Play the World's for "BICX", none for the
// current folder's.
std::string root(Cpu& c, uint32_t depth, uint32_t tag) {
	if (tag == civ3::tag_civ3)
		return text(c, civ3::direct_at<paths::scenario_civ3_folder>(c, depth, civ3::the_scenario(c)));
	if (tag == civ3::tag_ptw)
		return text(c, civ3::direct_at<paths::scenario_ptw_folder>(c, depth, civ3::the_scenario(c)));
	return {};
}

// The files that `pattern` finds, but the directories, added to `list`
// with `tag` and the next ids, the pattern in the game's temporary string.
// Each name goes where the originals' find data has its cFileName, `name_at`
// below c.esp, for the list's `name`.
void list_files(Cpu& c, uint32_t depth, uint32_t , NameList list, const std::string& pattern, uint32_t tag,
                int32_t& id) {
	put(civ3::bytes_of(civ3::temp_str(c)), pattern);
	const file::Found first = file::find_first(civ3::Bytes(c, civ3::temp_str(c).ptr()).str());
	if (first.error != file::Error::none) return;
	file::Entry found = first.entry;
	do {
		if (found.directory) continue;
		civ3::storage_t<char[260]> name_storage{};
		const auto name = civ3::local_view<char[260]>(name_storage);
		put(civ3::bytes_of(name), found.name);
		list.name().set(name.ptr().as<int8_t>());
		list.unknown_20() = 0;
		list.tag() = tag;
		civ3::direct_at<civ3::ui::name_list_add>(c, depth, list, id++);
	} while (file::find_next(c, first.search, found) == file::Error::none);
	file::find_close(c, first.search);
}

// An object deleted through its virtual base, the base at the offset that
// the vbtable at its start gives: the base's slot 0 with 1.
template <class Object> void delete_object(Cpu& c, uint32_t depth, Object object) {
	const civ3::ArenaVirtualBase base = object.vbtable().template virtual_base<civ3::ArenaVirtualBase>(1);
	base.destroy_at(c, depth, 1);
}

} // namespace

void civ3::scenario_list::fill(Cpu& c, ScenarioScreen screen) {
	constexpr uint32_t depth = 0x154, name_at = 0x114;
	const auto [biq, bix, bic] = lists(c);
	const std::string any = text(c, ::civ3::source_literals::str_any_extension.ptr());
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
	for (const NameList list : {bic, bix, biq}) civ3::direct_at<civ3::ui::name_list_sort>(c, depth,
		list, 1);
}

bool civ3::scenario_list::find(Cpu& c, ScenarioScreen screen, gaddr<const char> name) {
	constexpr uint32_t depth = 0x158, name_at = 0x114, path_size = 0x104;
	const NameList list = conquests_list(c);
	// The list is a static of the original's, made at its first call.
	const uint8_t made = conquests_list_made(c).get();
	if (!(made & 1)) {
		conquests_list_made(c) = made | 1;
		civ3::direct_at<civ3::ui::name_list_construct>(c, depth, list, 1);
		platform::lifetime::on_exit(&ui::conquests_scenario_list_destruct);
	}
	civ3::bytes_of(screen.path()).fill(0, path_size);
	int32_t id = 0;
	list_files(c, depth, name_at, list,
	           folder(c, screen) + text(c, ::civ3::source_literals::str_any_extension.ptr()) + extension(c, Extension::biq), tag_conquests,
	           id);
	list.rewind();
	for (int32_t i = 0; i < list.count(); ++i) {
		if (Bytes(c, list.current().name().get()).str().find(Bytes(c, name).str()) != std::string_view::npos) {
			// strcpy's, which a path longer than `path` overruns as the
			// original's does.
			put(civ3::bytes_of(civ3::temp_str(c)), folder(c, screen) + text(c, list.current().name().get()));
			put(civ3::bytes_of(screen.path()), text(c, civ3::temp_str(c).ptr()));
			return true;
		}
		list.advance();
	}
	// None: the list emptied, each item's name freed by the list's slot 4,
	// and the item and its node deleted.
	if (list.first()) {
		for (int32_t k = 0; k < list.count(); ++k) {
			const NameNode n(c, list.first());
			list.cursor() = n.next().get();
			const NameItem item = *n.item();
			list.free_item_at(c, depth, item);
			if (item) delete_object(c, depth, item);
			NameNode(c, list.first()).item() = 0;
			if (list.first()) delete_object(c, depth, NameNode(c, list.first()));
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
	screen.path().bytes()[0] = 0;
	const civ3::Sprite frame[] = {
		pane_top_left(c), pane_top_right(c), pane_bottom_left(c),
		pane_bottom_right(c), pane_top(c), pane_bottom(c),
		pane_left(c), pane_right(c), pane_middle(c)};
	for (uint32_t k = 0; k < 9; ++k) screen.frame()[k] = frame[k];
	screen.unknown_598() = 7;
	direct<civ3::ui::list_box_clear>(c, box);
	const ListBoxBase base = box.base();
	civ3::direct<civ3::ui::list_part_set_bounds>(c, base, 0x49, 0x73, 0x190, 0x21c, 0);
	box.row_draw() = code_of<&ui::scenario_row_draw>().as<void(Form, int32_t, int32_t, int32_t, int32_t, int32_t)>();
	// The rows 1.5 times as high as the wider of the BIC and BIX icons is
	// wide, truncated.
	const int32_t icon = std::max(icon_bic(c).width().get(),
	                              icon_bix(c).width().get());
	base.text_indent() = static_cast<int32_t>(static_cast<uint32_t>(icon) * 3) / 2;
	base.unknown_4c() = 0x1e;
	box.unknown_40() = 0;
	box.frame() = screen.frame().ptr().as<civ3::SurfaceFrame>();
	box.unknown_18() = -1;
	// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
	// for each, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	box.row_color() = 0x80002507;
	box.unknown_20() = 0x24;
	const DrawingFont font = ui::font_get_at(c, 0, 0x12, 0, 0);
	civ3::direct<civ3::ui::list_part_set_fonts>(c, base, font, civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	civ3::direct<civ3::ui::list_set_normal_text_style>(c, base,
		static_cast<int32_t>(0x80007fd9), static_cast<int32_t>(0xffffffff), 1, 1);
	for (const NameList list : lists(c)) {
		list.rewind();
		for (int32_t i = 0; i < list.count(); ++i) {
			civ3::gaddr<const char> name = nullptr;
			uint32_t id = 0;
			if (list.first()) {
				id = static_cast<uint32_t>(list.at_cursor().id().get());
				name = list.current().name().get().as<const char>();
			}
			direct<civ3::ui::list_box_add>(c, box, name, static_cast<int32_t>(id), 0u);
			list.advance();
		}
	}
	(void)base.attach_to(c, screen.as<Window>(), 0x49, 0x73, 0x20);
	// lstrcpynA's: at most 0x103 bytes of it.
	const std::string latest =
		text(c, direct<prefs::read_string>(c, ::civ3::source_literals::str_latest_scenario.ptr().as<const char>(),
		                                   ::civ3::source_literals::str_none.ptr().as<const char>(), 0)
		            )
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
				put(civ3::bytes_of(civ3::temp_str(c)), path);
				if (strcasecmp(path.c_str(), latest.c_str()) == 0)
					id = list.first() ? list.at_cursor().id().get() : 0;
				list.advance();
			}
		}
	}
	screen.previewed() = 0;
	box.selecting() = 1;
	if (id != -1)
		direct<civ3::ui::list_box_select>(c, box, id);
	else if (box.base().rows().count() > 0)
		direct<civ3::ui::list_box_select>(c, box, 0);
	box.selecting() = 0;
}

void civ3::scenario_list::choose(Cpu& c, ScenarioScreen screen, int32_t id) {
	constexpr uint32_t depth = 0x24, mask_words = 5;
	screen.path().bytes()[0] = 0;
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
				put(civ3::bytes_of(screen.path()),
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
	civ3::storage_t<uint32_t[mask_words]> mask_storage{};
	const auto mask = civ3::local_view<uint32_t[mask_words]>(mask_storage);
	for (uint32_t k = 0; k < mask_words; ++k) mask[k] = 0xffffffff;
	screen.previewed() = 0;
	if (static_cast<uint32_t>(civ3::direct_at<civ3::scenario::reload>(c, depth, civ3::the_scenario(c), screen.path().ptr(),
		mask.ptr()))) return;
	screen.previewed() = 1;
	(void)screen.as<Window>().refresh_at(c, depth);
	screen.as<Window>().present_at(c, depth);
	civ3::direct_at<civ3::ui::scenario_screen_describe>(c, depth, screen);
	(void)screen.as<Window>().refresh_at(c, depth);
}

CIV3_ADAPTER(scenario_lists_fill, civ3::scenario_list::fill);
CIV3_ADAPTER(conquests_scenario_find, civ3::scenario_list::find);
CIV3_ADAPTER(scenario_screen_list, civ3::scenario_list::show);
CIV3_ADAPTER(scenario_screen_choose, civ3::scenario_list::choose);
