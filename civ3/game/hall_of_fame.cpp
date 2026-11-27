// The campaigns' record and the high scores
// (civ3/include/civ3/game/hall_of_fame.h).
//
// The record's file goes through the mapped file (civ3/engine/files.cpp), a
// copy of the file's bytes on the platform's files: create makes it at 1.1
// times the size of the record's records and the record's vtable writes them
// into its view, which the close writes back; a read gives the view to the
// vtable's read. The record's create lists the folder of Conquests!'
// scenarios with the platform's directory search, as the original does with
// FindFirstFileA, whose find data nothing else reads.
// The high scores are a text file of the C runtime's streams, a line of
// "%s %d %d %d %d %d\n" (str_high_score_format) each, written as fprintf
// writes it, which the host's formatting does for a string and integers,
// and read as fscanf reads it (civ3/crt/scan.h), byte by byte through the
// stream as _input does, as the player can edit the file; the read never
// closes its file, as the original does not.
//
// The locals whose addresses go to the callees stay where the originals'
// frames have them (the entries, the mapped files, the text reader, the
// surface, the targets of the read's fields), and the calls go from the
// originals' depths but in the record's create, once its search has found a
// file. What else the frames hold nothing reads: the copies of the file
// names that the create makes before it compares them, and the find data.

#include "civ3/engine/saved_fields.h"
#include "civ3/game/image_strings.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/startup.h"
#include "civ3/image_strings.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_host.h"
#include "civ3/guest/frame.h"
#include "civ3/game/native/hall_of_fame.h"
#include "civ3/game/native/campaign_entries.h"
#include "civ3/ui/controls.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/game/hall_of_fame.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/scan.h"
#include "civ3/engine/files.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/game.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "platform/file.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>

namespace {
namespace source_literals {

CIV3_LITERAL(float_0_6, float, 0x1.3333340000000p-1f);
CIV3_LITERAL(float_0_8, float, 0x1.99999a0000000p-1f);
CIV3_LITERAL(float_1_2, float, 0x1.3333340000000p+0f);
CIV3_LITERAL(float_1_6, float, 0x1.99999a0000000p+0f);
CIV3_LITERAL(float_1_8, float, 0x1.cccccc0000000p+0f);
CIV3_STRING(str_append, "a");
CIV3_STRING(str_campaign_background, "art\\Advisors\\CampRecBG.pcx");
CIV3_STRING(str_campaign_buttons, "art\\interface\\campRec.pcx");
CIV3_STRING(str_campaign_record, "CAMPAIGN_RECORD");
CIV3_STRING(str_cmrc, "CMRC");
CIV3_STRING(str_high_score_format, "%s %d %d %d %d %d\n");
CIV3_LITERAL(str_high_scores, char[16], "HighScores.cv3");
CIV3_STRING(str_read, "r");

} // namespace source_literals
} // namespace

namespace {

namespace crt = civ3::crt;
namespace engine = civ3::engine;
namespace file = platform::file;

using civ3::Bytes;
using civ3::Local;
using civ3::CampaignEntry;
using civ3::CampaignRecord;
using civ3::gaddr;
using civ3::MappedFile;
std::string text(gaddr<const char> a) { return std::string(Bytes(a).str()); }

// strcpy's: the bytes and the NUL.
void put(gaddr<char> to, std::string_view s) {
	const Bytes dest(to);
	dest.copy(s.data(), s.size());
	dest.at<uint8_t>(static_cast<uint32_t>(s.size())) = 0;
}

gaddr<const char> record_file() { return civ3::image_strings::campaign_record_file().get(); }

// An entry where the original's frame has one, `at` below the entry: made
// as its constructor makes it, a DataIO with the entry's vtable, "GMRC",
// cleared.
CampaignEntry make_entry(CampaignEntry::Layout& storage) {
	const CampaignEntry e = civ3::local_view<CampaignEntry>(storage);
	civ3::engine::dataio_construct(e.as<civ3::DataIO>());
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
	e.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_gmrc.get()), true);
	civ3::game::campaign_entry_clear(e);
	return e;
}

// Its destructor, inlined: the entry's vtable again, and the DataIO's.
void entry_destruct(CampaignEntry e) {
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
	civ3::engine::dataio_destruct(e.as<civ3::DataIO>());
}

// The vector made `target` entries long: copies of `fill` added at its end,
// or the entries past `target` erased (vector::resize, inlined). Every fill
// is entry_at's, whose DataIO's last_error the constructor leaves as the
// frame held it, so each entry's is a copy of a frame's that nothing set,
// moved with the entry where the insert grows the vector: nothing reads it
// (shadow_known.cpp's campaign_last_error).
void resize(CampaignRecord record, int32_t target, CampaignEntry fill) {
	const civ3::CampaignEntries entries = record.entries();
	if (record.size() < target) {
		const gaddr<civ3::CampaignEntry> last = record.entries().last().get();
		civ3::game::campaign_entries_insert(entries, last, static_cast<uint32_t>(target - record.size()), fill);

	} else if (record.size() > target) {
		civ3::game::campaign_entries_erase(entries, record.entry(target).ptr(), entries.last().get());
	}
}

// The record's size in bytes, through its vtable, as the file's: 1.1 times
// it, truncated.
uint32_t file_size(CampaignRecord record) {
	const int32_t size = static_cast<int32_t>(record.as<::civ3::DataIO>().record_size());
	return static_cast<uint32_t>(
		civ3::ftol(static_cast<double>(size) * static_cast<double>(::civ3::source_literals::float_1_1.get())));
}

// The record read from its file through `mapped`, or the file made where it
// cannot be opened.
void read_or_create(CampaignRecord record, MappedFile mapped) {
	const civ3::gaddr<uint8_t> view = engine::mapped_file_open(mapped, record_file(), 1u);
	if (!view) {
		civ3::hall_of_fame::record_create(record);
		return;
	}
	record.as<::civ3::DataIO>().read(view);
	engine::mapped_file_close(mapped);
}

// The file made anew through `mapped` and the record written into it.
void write(CampaignRecord record, MappedFile mapped) {
	engine::mapped_file_construct(mapped);
	const uint32_t size = file_size(record);
	const civ3::gaddr<uint8_t> view =
		engine::mapped_file_create(mapped, record_file(), size, 1u);
	record.as<::civ3::DataIO>().write(view);
	engine::mapped_file_close(mapped);
	engine::mapped_file_destruct(mapped);
}

// The campaigns' labels of #CAMPAIGN_RECORD (Labels.txt), 0x104 bytes each:
// the screen's texts, then from the tenth the campaigns' names, which a
// scenario's file name starts with.
constexpr uint32_t label_size = 0x104, label_count = 19, first_campaign = 10, campaigns = 9;
CIV3_GLOBAL(campaign_labels, campaign_labels, char[label_count][label_size]);
CIV3_GLOBAL(campaign_labels_loaded, campaign_labels_loaded, uint8_t);

gaddr<char> label(uint32_t i) { return campaign_labels()[i].ptr(); }

// The score weighed by the difficulty, as the original's switch: twice it,
// 1.8, 1.6, 1.4, 1.2, as it is and 0.8 times it from the hardest down, 0.6
// times it for the first and any other, truncated.
int32_t weighed(uint32_t, int32_t score, int32_t difficulty) {
	const float factors[] = {
		::source_literals::float_0_8.get(), 1.0f, ::source_literals::float_1_2.get(),
		::civ3::source_literals::float_1_4.get(), ::source_literals::float_1_6.get(),
		::source_literals::float_1_8.get(),
	};
	double v = static_cast<double>(score);
	const uint32_t k = static_cast<uint32_t>(difficulty) - 1;
	if (k == 6) v += v;
	else if (k > 6) v *= static_cast<double>(::source_literals::float_0_6.get());
	else if (k != 1) v *= static_cast<double>(factors[k]);
	return civ3::ftol(v);
}

// The difficulty's name, the civilization's noun.
gaddr<char> difficulty_name(int32_t i) {
	return civ3::the_scenario().difficulties()[static_cast<uint32_t>(i)].name().ptr();
}
gaddr<const char> civilization_noun(int32_t i) {
	const ::civ3::biq::Civilization civ = civ3::the_scenario().civilizations()[static_cast<uint32_t>(i)];
	return civ.get_noun();
}

// The Campaigns screen's pieces: jgl's image's vtable slots of its height
// and width; a sprite's bytes and its width and height; the Next button's
// size and its sprites' in campRec.pcx, one below the other; a button's
// vtable slot that the set-up calls last [guess: enable].
constexpr uint32_t next_width = 0x56, next_height = 0x18;

// Game::flags under which a player's score is its victory points
// [guess: victory point scoring's].
constexpr uint32_t victory_point_flags = 0x26000;

} // namespace

void civ3::hall_of_fame::record_destruct(CampaignRecord record) {
	record.io().vtable() = CIV3_VTABLE(campaign_record_vtable);
	const CampaignEntries entries = record.entries();
	for (gaddr<CampaignEntry> e = entries.first().get(); e != entries.last().get(); e = e.plus(1))
		CampaignEntry(e).delete_instance(0u);
	crt::operator_delete(entries.first().get());
	entries.first().set(nullptr);
	entries.last().set(nullptr);
	entries.end().set(nullptr);
	civ3::engine::dataio_destruct(record.as<civ3::DataIO>());
}

civ3::CampaignRecord civ3::hall_of_fame::record_construct(CampaignRecord record) {
	civ3::storage_t<CampaignEntry> fill_storage{};
	civ3::storage_t<MappedFile> mapped_storage{};
	civ3::storage_t<TextReader> reader_storage{};
	// The vector's allocator, an empty class's byte that nothing reads, is 0
	// (the original copies a byte of its frame that nothing writes).
	civ3::engine::dataio_construct(record.as<civ3::DataIO>());
	const CampaignEntries entries = record.entries();
	entries.allocator() = 0;

	entries.first().set(0);
	entries.last().set(0);
	entries.end().set(0);
	const CampaignEntry fill = civ3::local_view<CampaignEntry>(fill_storage);
	civ3::engine::dataio_construct(fill.as<civ3::DataIO>());
	fill.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
	game::campaign_entry_set_fourcc(fill, ::civ3::source_literals::str_gmrc.ptr());
	civ3::game::campaign_entry_clear(fill);
	game::campaign_entries_resize(entries, CampaignEntries::least, fill);
	game::campaign_entry_destruct(fill);
	record.io().vtable() = CIV3_VTABLE(campaign_record_vtable);
	const MappedFile mapped = civ3::local_view<MappedFile>(mapped_storage);
	engine::mapped_file_construct(mapped);
	if (!campaign_labels_loaded()) {
		const TextReader reader = civ3::local_view<TextReader>(reader_storage);
		civ3::engine::text_reader_construct(reader);
		civ3::engine::text_reader_init(reader, label_size);
		const gaddr<const char> labels = image_strings::labels_file().get();
		const gaddr<char> path = paths::scenario_resolve(the_scenario(), labels, true);
		if (!civ3::engine::text_reader_open(reader, path, ::source_literals::str_campaign_record.ptr())) {
			// lstrcpynA's: at most 0x103 bytes and a NUL. read_line is called
			// below lstrcpynA's count, which the original pushes first.
			for (uint32_t i = 0; i < label_count; ++i) {
				const gaddr<char> line = civ3::engine::text_reader_read_line(reader);
				const std::string s = text(line);
				put(label(i), std::string_view(s).substr(0, label_size - 1));
			}
		}
		civ3::engine::text_reader_close(reader);
		campaign_labels_loaded() = 1;
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::engine::text_reader_base_destruct(reader);
	}
	record.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_cmrc.get()), true);
	game::campaign_entries_erase(entries, entries.first().get(), entries.last().get());
	CampaignEntry::Layout empty_storage{};
	const CampaignEntry empty = make_entry(empty_storage);
	resize(record, CampaignEntries::least, empty);
	game::campaign_entry_destruct(empty);
	record.unknown_1c() = 0;
	record.count() = 0;
	if (engine::mapped_file_open(mapped, record_file(), 1u))
		engine::mapped_file_close(mapped);
	else
		record_create(record);
	engine::mapped_file_destruct(mapped);
	return record;
}

bool civ3::hall_of_fame::record_create(CampaignRecord record) {
	civ3::storage_t<MappedFile> mapped_storage{};
	// The calls are below a frame of their own (the original's is a dword
	// deeper once the search has found a file).
	// The pattern: the folder of Conquests!' scenarios (0x00593f30's
	// constant), "*." and the extension, in the game's temporary string.
	put(civ3::temp_str().ptr(), text(::civ3::source_literals::str_conquests_folder.ptr()) + text(::civ3::source_literals::str_any_extension.ptr()) +
	        text(::civ3::image_strings::scenario_extension().get()));
	file::Entry found;
	const file::Found first = file::find_first(civ3::Bytes(civ3::temp_str().ptr()).str());
	if (first.error != file::Error::none) return false;
	found = first.entry;
	bool added = false;
	do {
		const std::string& name = found.name;
		bool known = false;
		for (int32_t i = 0; i < record.count() && !known; ++i)
			known = std::strcmp(record.entry(i).name().get().data(), name.c_str()) == 0;
		if (known) continue;
		CampaignEntry::Layout e_storage{};
		const CampaignEntry e = make_entry(e_storage);
		// The name without its folder and extension, where its last '.'
		// comes after the folder; else the whole name.
		const size_t slash = name.rfind('\\');
		const size_t base = slash == std::string::npos ? 0 : slash + 1;
		const size_t dot = name.rfind('.');
		put(e.name().ptr(), dot != std::string::npos && dot > base ? name.substr(base, dot - base) : name);
		bool campaign = false;
		for (uint32_t i = first_campaign; i < first_campaign + campaigns; ++i) {
			const std::string l = text(label(i));
			campaign = campaign || std::strncmp(l.c_str(), e.name().get().data(), l.size()) == 0;
		}
		if (campaign) {
			e.score() = CampaignEntry::no_score;
			e.campaign() = 1;
			if (record.size() <= record.count()) {
				CampaignEntry::Layout empty_storage{};
				const CampaignEntry empty = make_entry(empty_storage);
				resize(record, record.count() + 10, empty);
				entry_destruct(empty);
			}
			const int32_t k = record.count();
			record.count() = k + 1;
			const CampaignEntry to = record.entry(k);
			game::campaign_entry_assign(to, e);
			write(record, civ3::local_view<MappedFile>(mapped_storage));
			added = true;
		}
		entry_destruct(e);
	} while (file::find_next(first.search, found) == file::Error::none);
	file::find_close(first.search);
	return added;
}

bool civ3::hall_of_fame::record_reload(CampaignRecord record) {
	civ3::storage_t<MappedFile> mapped_storage{};
	const MappedFile mapped = civ3::local_view<MappedFile>(mapped_storage);
	engine::mapped_file_construct(mapped);
	// The entries erased (erase(first, last), inlined): the copy of none of
	// them to the first, and what is left destroyed.
	const CampaignEntries entries = record.entries();
	const gaddr<civ3::CampaignEntry> last = entries.last().get();
	const gaddr<CampaignEntry> kept = game::campaign_entries_copy(last, last, entries.first().get());
	game::campaign_entries_destroy(entries, kept, last);
	entries.last().set(kept);
	CampaignEntry::Layout empty_storage{};
	const CampaignEntry empty = make_entry(empty_storage);
	resize(record, CampaignEntries::least, empty);
	entry_destruct(empty);
	record.unknown_1c() = 0;
	record.count() = 0;
	read_or_create(record, mapped);
	engine::mapped_file_destruct(mapped);
	return true;
}

bool civ3::hall_of_fame::record_add(CampaignRecord record, int32_t campaign, gaddr<const char> name, int32_t civilization, int32_t score, int32_t difficulty, int32_t victory, int32_t race) {
	civ3::storage_t<CampaignEntry> won_storage{};
	civ3::storage_t<MappedFile> mapped_storage{};
	constexpr uint32_t depth = 0x380;
	const CampaignEntry won = civ3::local_view<CampaignEntry>(won_storage);
	civ3::engine::dataio_construct(won.as<civ3::DataIO>());
	won.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
	game::campaign_entry_set_fourcc(won, ::civ3::source_literals::str_gmrc.ptr());
	civ3::game::campaign_entry_clear(won);
	won.campaign() = campaign;
	put(won.name().ptr(), text(name));
	won.civilization() = civilization;
	won.score() = score;
	put(won.difficulty_name().ptr(), text(difficulty_name(difficulty)));
	put(won.civilization_name().ptr(), text(civilization_noun(civilization)));
	const int32_t weight = weighed(depth, score, difficulty);
	const MappedFile mapped = civ3::local_view<MappedFile>(mapped_storage);
	engine::mapped_file_construct(mapped);
	civ3::game::campaign_record_clear(record);
	read_or_create(record, mapped);
	engine::mapped_file_destruct(mapped);
	int32_t i = 0;
	while (i < record.count() && std::strcmp(record.entry(i).name().get().data(), won.name().get().data()) != 0) ++i;
	const CampaignEntry e = record.entry(i);
	// The campaign's entry takes the win where its own weighs no more.
	const auto old_weight = [&] {
		return civ3::hall_of_fame::score(e.score().get(), e.difficulty().get());
	};
	if (i >= record.count() || old_weight() > weight) {
		entry_destruct(won);
		return false;
	}
	e.score() = score;
	e.civilization() = civilization;
	e.race() = race;
	e.victory() = victory;
	e.difficulty() = difficulty;
	// Names that the scenario left empty are asked for again: the
	// difficulty's by the entry's own, which is the first.
	if (won.difficulty_name().get().empty())
		put(won.difficulty_name().ptr(), text(difficulty_name(won.difficulty())));
	put(e.difficulty_name().ptr(), text(won.difficulty_name().ptr()));
	if (won.civilization_name().get().empty())
		put(won.civilization_name().ptr(), text(civilization_noun(won.civilization())));
	put(e.civilization_name().ptr(), text(won.civilization_name().ptr()));
	write(record, mapped);
	entry_destruct(won);
	return true;
}

bool civ3::hall_of_fame::screen_init(CampaignScreen screen, uint8_t show_next) {
	civ3::storage_t<Surface> surface_storage{};
	civ3::storage_t<MappedFile> mapped_storage{};
	civ3::storage_t<UiRect> rect_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	screen.show_next() = show_next;
	const CampaignRecord record = the_campaign_record();
	const MappedFile mapped = civ3::local_view<MappedFile>(mapped_storage);
	engine::mapped_file_construct(mapped);
	game::campaign_entries_reset(record.entries());
	record.unknown_1c() = 0;
	record.count() = 0;
	read_or_create(record, mapped);
	engine::mapped_file_destruct(mapped);
	const auto resolve = [&](gaddr<const char> name) {
		return paths::scenario_resolve(the_scenario(), name, true);
	};
	civ3::engine::surface_init(surface, static_cast<uint32_t>(civ3::the_scenario().screen_width().get()), static_cast<uint32_t>(civ3::the_scenario().screen_height().get()), 0, 1, 0, 0);
	civ3::engine::pcx_read(surface, resolve(::source_literals::str_campaign_background.ptr()), civ3::Palette::none(), 0, 0x100, 1);
	// The background's sprite of the whole picture, by its image's size (the
	// surface's +4, an object of jgl's, whose vtable gives it).
	int32_t width = 0, height = 0;
	if (const JglSurface image(surface.jgl_surface()); image) {
		height = image.height();
		width = image.width();
	}
	engine::sprite_copy_surface(screen.background(), surface, 0, 0, width, height, 1, 1);
	engine::surface_release(surface);
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = the_scenario().screen_width().get();
	rect.bottom() = the_scenario().screen_height().get();
	engine::window_set_rect(screen.form(), rect, nullptr, 0u, Window(0), Window(0), engine::WindowFrameMetrics(0));
	const auto half = [](int32_t dimension, int32_t size) {
		return static_cast<int32_t>(static_cast<uint32_t>(dimension) - static_cast<uint32_t>(size)) / 2;
	};
	const int32_t left = half(the_scenario().screen_width(), screen.width());
	const int32_t top = half(the_scenario().screen_height(), screen.height());

	// The four calls leave their arguments on the stack until the last.
	civ3::engine::window_set_host(screen.as<civ3::Window>());
	civ3::engine::window_show(screen.as<civ3::Window>());
	civ3::engine::window_set_host(civ3::the_main_screen().as<civ3::Window>());
	civ3::engine::window_show(civ3::the_main_screen().as<civ3::Window>());
	const auto images = [](Button button, Array<Sprite, 3> sprites) {
		for (uint32_t k = 0; k < 3; ++k) button.images()[k] = sprites[k];
	};
	if (show_next) {
		const Button hall = screen.hall_of_fame_button();
		const Array<Sprite, 3> sprites = ok_button_sprites();
		ui::button_create(hall, nullptr, 3, left + 0x3c0, top + 0x2da, sprites[0].width(), sprites[0].height(), screen.ptr(), 0);
		images(hall, sprites);
		ui::button_set_tooltip(hall, label(1));
		engine::pcx_read(surface, resolve(::source_literals::str_campaign_buttons.ptr()), Palette::none(), 0, 0x100, 2);
		const Array<Sprite, 3> next_images = screen.next_images();
		for (uint32_t k = 0; k < 3; ++k)
			engine::sprite_from_surface(next_images[k], surface, 0, static_cast<int32_t>(k * next_height), next_width, next_height, 1, 1);
		const Button next = screen.next_button();
		ui::button_create(next, label(8), 4, left + 200, top + 10, next_width, next_height, screen.ptr(), 0);
		images(next, next_images);
		ui::button_set_tooltip(next, label(9));
		next.control().form().window().close();
	}
	const Button exit = screen.exit_button();
	const Array<Sprite, 3> sprites = close_button_sprites();
	ui::button_create(exit, nullptr, 2, left + 0x3de, top + 0x2da, sprites[0].width(), sprites[0].height(), screen.ptr(), 0);
	images(exit, sprites);
	ui::button_set_tooltip(exit, label(2));
	engine::surface_destruct(surface);
	return true;
}

namespace {

// fscanf(f, "%s %d %d %d %d %d\n", name, ...) (0x00540820's call): the name's
// bytes as they are read, its terminator, and each number into its target,
// up to the first that does not convert or the stream's end; what is not
// read keeps what it held.
void read_score(uint32_t depth, gaddr<civ3::CrtFile> f, Bytes name, std::initializer_list<Local<int32_t>> targets) {
	namespace scan = crt::scan;
	scan::Stream in{depth, f};
	crt::lock_stream(f);
	struct Unlock {
				uint32_t depth;
		gaddr<civ3::CrtFile> f;
		~Unlock() { crt::unlock_stream(f); }
	} unlock{depth, f};
	uint32_t at = 0;
	const scan::Read word = scan::word(in, [&](uint8_t b) { name.at<uint8_t>(at++) = b; });
	if (!word.converted) return;
	name.at<uint8_t>(at) = 0;
	if (word.ended) return;
	for (const Local<int32_t>& target : targets) {
		scan::white(in);
		int32_t v;
		const scan::Read r = scan::decimal(in, v);
		if (!r.converted) return;
		target.set(v);
		if (r.ended) return;
	}
	scan::white_at_end(in);
}

} // namespace

void civ3::hall_of_fame::scores_write(HallOfFame, int32_t victory, int32_t won) {
	civ3::storage_t<char[0x100]> buffer_storage{};
	// The calls are below the original's frame, which saves edi only around
	// the loop.
	const civ3::gaddr<civ3::CrtFile> f = crt::fopen(::source_literals::str_high_scores.ptr().as<const char>(), ::source_literals::str_append.ptr().as<const char>())
	                       ;
	const int32_t id = civ3::the_main_screen().screen_player();
	const Player p = player(static_cast<uint32_t>(id));
	std::string name = text(civ3::players::leader_name(p));
	for (char& ch : name)
		if (ch == ' ') ch = '_';
	const Bytes buffer = civ3::bytes_of(civ3::local_view<char[0x100]>(buffer_storage));
	put(buffer.ptr<char>(), name);
	int32_t score;
	if (the_game().flags() & victory_point_flags) {
		score = p.victory_points()[0];
	} else {
		score = civ3::ftol(static_cast<double>(p.score().get()));
	}
	const char* format = ::source_literals::str_high_score_format.get();
	const int32_t race = p.race(), difficulty = p.difficulty();
	const int n = std::snprintf(nullptr, 0, format, buffer.str().data(), race, score, difficulty, victory, won);
	std::string line(static_cast<size_t>(n) + 1, '\0');
	std::snprintf(line.data(), line.size(), format, buffer.str().data(), race, score, difficulty, victory, won); // raw: a host string
	line.pop_back();
	crt::lock_stream(gaddr<CrtFile>(f));
	crt::put_text(gaddr<CrtFile>(f), line);
	crt::unlock_stream(gaddr<CrtFile>(f));
	crt::fclose(gaddr<CrtFile>(f));
}

void civ3::hall_of_fame::scores_read(HallOfFame hall) {
	civ3::storage_t<HighScore> entry_storage{};
	civ3::storage_t<char[0x104]> name_storage{};
	civ3::storage_t<int32_t> race_storage{};
	civ3::storage_t<int32_t> score_storage{};
	civ3::storage_t<int32_t> difficulty_storage{};
	civ3::storage_t<int32_t> victory_storage{};
	civ3::storage_t<int32_t> won_storage{};
	// The calls are below the original's frame, a dword deeper once the
	// file is open.
	constexpr uint32_t reading = 0x248;

	const HighScore entry = civ3::local_view<HighScore>(entry_storage);
	entry.vtable() = CIV3_VTABLE(high_score_vtable);
	entry.name().bytes()[0] = 0;
	entry.race() = -1;
	entry.score() = -1;
	entry.difficulty() = -1;
	entry.victory() = -1;
	entry.won() = -1;
	entry.next() = 0;
	// Both lists emptied, each node deleted through its vtable.
	for (const HighScoreList list : {hall.scores(), hall.shown()}) {
		list.cursor().set(list.first().get());
		while (list.cursor()) {
			list.cursor().set(list.cursor()->next());
			if (list.first()) list.first()->delete_instance(1u);
			list.first().set(list.cursor().get());
		}
	}
	const gaddr<CrtFile> f =
		crt::fopen(::source_literals::str_high_scores.ptr().as<const char>(), ::source_literals::str_read.ptr().as<const char>())
			;
	if (!f || crt::at_eof(f)) return;

	const Bytes name = civ3::bytes_of(civ3::local_view<char[0x104]>(name_storage));
	const Local<int32_t> race = civ3::local_view<int32_t>(race_storage), score = civ3::local_view<int32_t>(score_storage),
	                     difficulty = civ3::local_view<int32_t>(difficulty_storage), victory = civ3::local_view<int32_t>(victory_storage),
	                     won = civ3::local_view<int32_t>(won_storage);
	do {
		read_score(reading, f, name, {race, score, difficulty, victory, won});
		std::string decoded(name.str());
		for (char& ch : decoded)
			if (ch == '_') ch = ' ';
		put(name.ptr<char>(), decoded);
		put(entry.name().ptr(), decoded);
		entry.race() = race.get();
		entry.score() = score.get();
		entry.difficulty() = difficulty.get();
		entry.victory() = victory.get();
		entry.won() = won.get();
		scores_insert(hall.scores(), entry);
	} while (!crt::at_eof(f));
}

int32_t civ3::hall_of_fame::score(int32_t score, int32_t difficulty) { return weighed(0, score, difficulty); }

// Whether every campaign of the record, read again, is won: its score weighed
// by its difficulty at least 1. None where the read fails.
bool civ3::hall_of_fame::record_all_won(CampaignRecord record) {
	if (!record_reload(record)) return false;
	const int32_t n = record.count();
	for (int32_t i = 0; i < n; ++i)
		if (weighed(0, record.entry(i).score(), record.entry(i).difficulty()) < 1) return false;
	return true;
}

// An entry's scalar deleting destructor, slot 0 of its vtable.
civ3::CampaignEntry civ3::game::campaign_entry_delete(CampaignEntry entry, uint32_t flags) {
	campaign_entry_destruct(entry);
	if (flags & 1) crt::operator_delete(entry.ptr());
	return entry;
}
// An entry's read (DataIO::read_slot, slot 0xc) from `bytes`: its version's
// record, then the one of its fields from its name to its race, then, from
// version 1, its names'. The bytes read.
uint32_t civ3::game::campaign_entry_read(const civ3::CampaignEntry e, const gaddr<uint8_t> bytes) {
	const auto read = [&](const civ3::SavedRange<civ3::CampaignEntry>& r, gaddr<uint8_t> at) {
		return read_saved_record(e.io(), e, r, civ3::Bytes(at));
	};
	uint32_t n = read(civ3::campaign_entry_version, bytes);
	n += read(civ3::campaign_entry_fields, bytes + static_cast<int32_t>(n));
	if (e.version() >= 1) n += read(civ3::campaign_entry_names, bytes + static_cast<int32_t>(n));
	return n;
}
