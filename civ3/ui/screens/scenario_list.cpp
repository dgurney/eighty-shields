// The scenario list (civ3/include/civ3/ui/scenario_list.h).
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
#include "civ3/engine/state.h"
#include "civ3/game/image_strings.h"
#include "civ3/game/scenario_load.h"
#include "civ3/text.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/scenario_screen.h"
#include "civ3/game/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/ui/scenario_list.h"

#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/crt/host.h"
#include "civ3/ui/state.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/flc.h"
#include "civ3/game/scenario.h"
#include "platform/file.h"
#include "civ3/game/state.h"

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

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(scenario_extensions, scenario_extensions, gaddr<const char>[3], {
	str_scenario_extensions_0.ptr(),
	str_scenario_extensions_1.ptr(),
	str_scenario_extensions_2.ptr()
});

} // namespace
} // namespace civ3::image_strings

#endif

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
CIV3_GLOBAL(conquests_list_made, conquests_scenario_list_made, uint8_t);
std::string text(civ3::gaddr<const char> a) { return std::string(civ3::cstr::view(civ3::chars(a))); }
// A list item's name, as its layout types it.
std::string text(civ3::gaddr<const int8_t> a) { return text(a.as<const char>()); }

// strcpy into the screen's path (0x104 bytes): the originals' longer paths
// (a folder of up to 0x103 bytes and a file name) run on into the labels
// after it, so the spill is written into them in turn.
void put_path(const ScenarioScreen& screen, std::string_view s) {
	std::string text(s.substr(0, s.find('\0')));
	text += '\0';
	std::string_view rest = text;
	const auto fill = [&](civ3::FixedString<0x104>& field) {
		const size_t n = std::min(rest.size(), field.capacity);
		std::memcpy(field.data(), rest.data(), n);
		rest.remove_prefix(n);
	};
	fill(screen.path());
	for (uint32_t k = 0; k < screen.labels().count && !rest.empty(); ++k) fill(screen.labels()[k]);
	if (!rest.empty()) platform::fatal("a scenario path past the scenario screen's labels");
}

// The three lists, in the order the originals go through them: the
// current folder's BIQ files, the BIX files and the other folders' BIQs,
// and the BIC files.
std::array<NameList, 3> lists() {
	return {civ3::scenario_biq_files(), civ3::scenario_bix_files(), civ3::scenario_bic_files()};
}

// The folder the screen lists: Conquests!' (0x00593f30's) or the Scenarios
// folders (0x00593f20's).
std::string folder(ScenarioScreen screen) {
	return text(screen.scenarios() ? ::source_literals::str_scenarios.ptr() : ::civ3::source_literals::str_conquests_folder.ptr());
}

// The scenario files' extensions, by the pointers to "BIC", "BIX" and
// "BIQ".
enum class Extension : uint32_t { bic, bix, biq };
std::string extension(Extension e) {
	return text(::civ3::image_strings::scenario_extensions()[static_cast<uint32_t>(e)].get());
}

// The folder of the game a tag names, which the scenario keeps:
// Civilization III's for "BIC ", Play the World's for "BICX", none for the
// current folder's.
std::string root(uint32_t tag) {
	if (tag == civ3::tag_civ3)
		return text(paths::scenario_civ3_folder(civ3::the_scenario()));
	if (tag == civ3::tag_ptw)
		return text(paths::scenario_ptw_folder(civ3::the_scenario()));
	return {};
}

// The files that `pattern` finds, but the directories, added to `list`
// with `tag` and the next ids, the pattern in the game's temporary string.
// Each name goes where the originals' find data has its cFileName, `name_at`
// below c.esp, for the list's `name`.
void list_files(uint32_t, NameList list, const std::string& pattern, uint32_t tag, int32_t& id) {
	civ3::temp_str().assign(pattern);
	file::Found first = file::find_first(civ3::cstr::view(civ3::chars(civ3::temp_str().ptr())));
	if (first.error != file::Error::none) return;
	file::Entry found = first.entry;
	do {
		if (found.directory) continue;
		civ3::FixedString<260> name{};
		name.assign(found.name);
		list.name().set(name.ptr().as<int8_t>());
		list.unknown_20() = 0;
		list.tag() = tag;
		civ3::ui::name_list_add(list, id++);
	} while (file::find_next(first.search, found));
}

// An object deleted through its virtual base, the base at the offset that
// the vbtable at its start gives: the base's slot 0 with 1.
template <class Object> void delete_object(Object object) {
	const civ3::ArenaVirtualBase base = object.vbtable().template virtual_base<civ3::ArenaVirtualBase>(1);
	base.destroy(1);
}

} // namespace

void civ3::scenario_list::fill(ScenarioScreen screen) {
	constexpr uint32_t name_at = 0x114;
	const auto [biq, bix, bic] = lists();
	const std::string any = text(::civ3::source_literals::str_any_extension.ptr());
	int32_t id = 0;
	// Each folder's root asked for before the folder is listed.
	const auto search = [&](uint32_t tag, Extension e, NameList list) {
		const std::string r = root(tag);
		list_files(name_at, list, r + folder(screen) + any + extension(e), tag, id);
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
	for (const NameList list : {bic, bix, biq}) civ3::ui::name_list_sort(list, 1);
}

bool civ3::scenario_list::find(ScenarioScreen screen, gaddr<const char> name) {
	constexpr uint32_t name_at = 0x114, path_size = 0x104;
	const NameList list = civ3::the_conquests_scenario_list();
	// The list is a static of the original's, made at its first call.
	const uint8_t made = conquests_list_made().get();
	if (!(made & 1)) {
		conquests_list_made() = made | 1;
		civ3::ui::name_list_construct(list, 1);
		platform::lifetime::on_exit(&ui::conquests_scenario_list_destruct);
	}
	std::memset(screen.path().data(), 0, path_size);
	int32_t id = 0;
	list_files(name_at, list, folder(screen) + text(::civ3::source_literals::str_any_extension.ptr()) + extension(Extension::biq), tag_conquests, id);
	list.rewind();
	for (int32_t i = 0; i < list.count(); ++i) {
		if (civ3::cstr::view(civ3::chars(list.current().name().get().as<const char>())).find(civ3::cstr::view(civ3::chars(name))) != std::string_view::npos) {
			civ3::temp_str().assign(folder(screen) + text(list.current().name().get()));
			put_path(screen, civ3::temp_str());
			return true;
		}
		list.advance();
	}
	// None: the list emptied, each item's name freed by the list's slot 4,
	// and the item and its node deleted.
	if (list.first()) {
		for (int32_t k = 0; k < list.count(); ++k) {
			const NameNode n(list.first());
			list.cursor() = n.next().get();
			const NameItem item = *n.item();
			list.free_item(item);
			if (item) delete_object(item);
			NameNode(list.first()).item() = 0;
			if (list.first()) delete_object(NameNode(list.first()));
			list.first() = list.cursor().get();
		}
		list.first() = 0;
		list.count() = 0;
	}
	list.index() = 0;
	return false;
}

void civ3::scenario_list::show(ScenarioScreen screen) {
	const ListBox box = screen.list();
	screen.path()[0] = 0;
	const civ3::Sprite frame[] = {
		civ3::scenario_pane_top_left(), civ3::scenario_pane_top_right(), civ3::scenario_pane_bottom_left(),
		civ3::scenario_pane_bottom_right(), civ3::scenario_pane_top(), civ3::scenario_pane_bottom(),
		civ3::scenario_pane_left(), civ3::scenario_pane_right(), civ3::scenario_pane_middle().as<civ3::Sprite>()};
	for (uint32_t k = 0; k < 9; ++k) screen.frame()[k] = frame[k];
	screen.unknown_598() = 7;
	civ3::ui::list_box_clear(box);
	const ListBoxBase base = box.base();
	civ3::ui::list_part_set_bounds(base, 0x49, 0x73, 0x190, 0x21c, 0);
	box.row_draw() = code_of<&ui::scenario_row_draw>().as<void(Form, int32_t, int32_t, int32_t, int32_t, int32_t)>();
	// The rows 1.5 times as high as the wider of the BIC and BIX icons is
	// wide, truncated.
	const int32_t icon = std::max(civ3::scenario_icon_bic().width().get(),
	                              civ3::scenario_icon_bix().width().get());
	base.text_indent() = static_cast<int32_t>(static_cast<uint32_t>(icon) * 3) / 2;
	base.unknown_4c() = 0x1e;
	box.unknown_40() = 0;
	box.frame() = screen.frame().ptr().as<civ3::SurfaceFrame>();
	box.unknown_18() = -1;
	// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
	// for each, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	box.row_color() = 0x80002507;
	box.unknown_20() = 0x24;
	const DrawingFont font = ui::font_get(0x12, 0);
	civ3::ui::list_part_set_fonts(base, font, civ3::DrawingFont(0), civ3::DrawingFont(0));
	civ3::ui::list_set_normal_text_style(base, static_cast<int32_t>(0x80007fd9), static_cast<int32_t>(0xffffffff), 1, 1);
	for (const NameList list : lists()) {
		list.rewind();
		for (int32_t i = 0; i < list.count(); ++i) {
			civ3::gaddr<const char> name = nullptr;
			uint32_t id = 0;
			if (list.first()) {
				id = static_cast<uint32_t>(list.at_cursor().id().get());
				name = list.current().name().get().as<const char>();
			}
			civ3::ui::list_box_add(box, name, static_cast<int32_t>(id), 0u);
			list.advance();
		}
	}
	(void)base.attach_to(screen.as<Window>(), 0x49, 0x73, 0x20);
	// lstrcpynA's: at most 0x103 bytes of it.
	const std::string latest =
		text(prefs::read_string(::civ3::source_literals::str_latest_scenario.ptr().as<const char>(), ::civ3::source_literals::str_none.ptr().as<const char>(), 0))
			.substr(0, 0x103);
	// The file whose path, as the list box's choice makes it, is Latest
	// Scenario without case; every list's cursor goes back to its first.
	int32_t id = -1;
	if (!latest.empty()) {
		for (const NameList list : lists()) {
			list.rewind();
			for (int32_t i = 0; id == -1 && i < list.count(); ++i) {
				std::string path;
				if (list.first()) path = root(list.current().tag());
				path += folder(screen);
				if (list.first()) path += text(list.current().name().get());
				civ3::temp_str().assign(path);
				if (strcasecmp(path.c_str(), latest.c_str()) == 0)
					id = list.first() ? list.at_cursor().id().get() : 0;
				list.advance();
			}
		}
	}
	screen.previewed() = 0;
	box.selecting() = 1;
	if (id != -1)
		civ3::ui::list_box_select(box, id);
	else if (box.base().rows().count() > 0)
		civ3::ui::list_box_select(box, 0);
	box.selecting() = 0;
}

void civ3::scenario_list::choose(ScenarioScreen screen, int32_t id) {
	constexpr uint32_t mask_words = 5;
	screen.path()[0] = 0;
	// Each list searched from its first node, its cursor left on the file
	// or back on the first, its index past the last.
	bool found = false;
	for (const NameList list : lists()) {
		if (!list.first()) continue;
		list.index() = 0;
		list.cursor() = list.first().get();
		for (int32_t i = 0; i < list.count() && !found; ++i) {
			if (list.at_cursor().id() == id) {
				const NameItem item = list.current();
				put_path(screen,
				    root(item.tag()) + folder(screen) + text(list.current().name().get()));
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
	if (static_cast<uint32_t>(civ3::scenario::reload(civ3::the_scenario(), screen.path().ptr(), mask.ptr()))) return;
	screen.previewed() = 1;
	(void)screen.as<Window>().refresh();
	screen.as<Window>().present();
	civ3::ui::scenario_screen_describe(screen);
	(void)screen.as<Window>().refresh();
}

