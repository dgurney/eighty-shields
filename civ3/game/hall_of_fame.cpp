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
using rc::Cpu;

std::string text(const Cpu& c, gaddr<const char> a) { return std::string(Bytes(c, a).str()); }

// strcpy's: the bytes and the NUL.
void put(Cpu& c, gaddr<char> to, std::string_view s) {
	const Bytes dest(c, to);
	dest.copy(s.data(), s.size());
	dest.at<uint8_t>(static_cast<uint32_t>(s.size())) = 0;
}

gaddr<const char> record_file(const Cpu& c) { return civ3::image_strings::campaign_record_file(c).get(); }

// An entry where the original's frame has one, `at` below the entry: made
// as its constructor makes it, a DataIO with the entry's vtable, "GMRC",
// cleared.
CampaignEntry make_entry(Cpu& c, uint32_t depth, CampaignEntry::Layout& storage) {
	const CampaignEntry e = civ3::local_view<CampaignEntry>(storage);
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, e.as<civ3::DataIO>());
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
	e.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_gmrc.get()), true);
	civ3::direct_at<civ3::game::campaign_entry_clear>(c, depth, e);
	return e;
}

// Its destructor, inlined: the entry's vtable again, and the DataIO's.
void entry_destruct(Cpu& c, uint32_t depth, CampaignEntry e) {
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
	civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, e.as<civ3::DataIO>());
}

// The vector made `target` entries long: copies of `fill` added at its end,
// or the entries past `target` erased (vector::resize, inlined). Every fill
// is entry_at's, whose DataIO's last_error the constructor leaves as the
// frame held it, so each entry's is a copy of a frame's that nothing set,
// moved with the entry where the insert grows the vector: nothing reads it
// (shadow_known.cpp's campaign_last_error).
void resize(Cpu& c, uint32_t depth, CampaignRecord record, int32_t target, CampaignEntry fill) {
	const civ3::CampaignEntries entries = record.entries();
	if (record.size() < target) {
		const gaddr<civ3::CampaignEntry> last = record.entries().last().get();
		civ3::direct_at<civ3::game::campaign_entries_insert>(c, depth, entries, last,
		                                                     static_cast<uint32_t>(target - record.size()), fill);

	} else if (record.size() > target) {
		civ3::direct_at<civ3::game::campaign_entries_erase>(c, depth, entries, record.entry(target).ptr(),
		                                                    entries.last().get());
	}
}

// The record's size in bytes, through its vtable, as the file's: 1.1 times
// it, truncated.
uint32_t file_size(Cpu& c, uint32_t depth, CampaignRecord record) {
	const int32_t size = static_cast<int32_t>(record.as<::civ3::DataIO>().record_size_at(c, depth));
	return static_cast<uint32_t>(
		civ3::ftol(static_cast<double>(size) * static_cast<double>(::civ3::source_literals::float_1_1.get())));
}

// The record read from its file through `mapped`, or the file made where it
// cannot be opened.
void read_or_create(Cpu& c, uint32_t depth, CampaignRecord record, MappedFile mapped) {
	const civ3::gaddr<uint8_t> view = civ3::direct_at<engine::mapped_file_open>(c, depth, mapped, record_file(c), 1u);
	if (!view) {
		civ3::direct_at<civ3::hall_of_fame::record_create>(c, depth, record);
		return;
	}
	record.as<::civ3::DataIO>().read_at(c, depth, view);
	civ3::direct_at<engine::mapped_file_close>(c, depth, mapped);
}

// The file made anew through `mapped` and the record written into it.
void write(Cpu& c, uint32_t depth, CampaignRecord record, MappedFile mapped) {
	civ3::direct_at<engine::mapped_file_construct>(c, depth, mapped);
	const uint32_t size = file_size(c, depth, record);
	const civ3::gaddr<uint8_t> view =
		civ3::direct_at<engine::mapped_file_create>(c, depth, mapped, record_file(c), size, 1u);
	record.as<::civ3::DataIO>().write_at(c, depth, view);
	civ3::direct_at<engine::mapped_file_close>(c, depth, mapped);
	civ3::direct_at<engine::mapped_file_destruct>(c, depth, mapped);
}

// The campaigns' labels of #CAMPAIGN_RECORD (Labels.txt), 0x104 bytes each:
// the screen's texts, then from the tenth the campaigns' names, which a
// scenario's file name starts with.
constexpr uint32_t label_size = 0x104, label_count = 19, first_campaign = 10, campaigns = 9;
CIV3_GLOBAL(campaign_labels, campaign_labels, char[label_count][label_size]);
CIV3_GLOBAL(campaign_labels_loaded, campaign_labels_loaded, uint8_t);

gaddr<char> label(const Cpu& c, uint32_t i) { return campaign_labels(c)[i].ptr(); }

// The score weighed by the difficulty, as the original's switch: twice it,
// 1.8, 1.6, 1.4, 1.2, as it is and 0.8 times it from the hardest down, 0.6
// times it for the first and any other, truncated.
int32_t weighed(Cpu&, uint32_t, int32_t score, int32_t difficulty) {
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
gaddr<char> difficulty_name(const Cpu& c, int32_t i) {
	return civ3::the_scenario(c).difficulties()[static_cast<uint32_t>(i)].name().ptr();
}
gaddr<const char> civilization_noun(Cpu& c, uint32_t depth, int32_t i) {
	const ::civ3::biq::Civilization civ = civ3::the_scenario(c).civilizations()[static_cast<uint32_t>(i)];
	return civ.get_noun_at(c, depth);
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

void civ3::hall_of_fame::record_destruct(Cpu& c, CampaignRecord record) {
	record.io().vtable() = CIV3_VTABLE(campaign_record_vtable);
	const CampaignEntries entries = record.entries();
	for (gaddr<CampaignEntry> e = entries.first().get(); e != entries.last().get(); e = e.plus(1))
		CampaignEntry(c, e).delete_instance(c, 0u);
	direct<crt::operator_delete>(c, entries.first().get());
	entries.first().set(nullptr);
	entries.last().set(nullptr);
	entries.end().set(nullptr);
	civ3::direct<civ3::engine::dataio_destruct>(c, record.as<civ3::DataIO>());
}

civ3::CampaignRecord civ3::hall_of_fame::record_construct(Cpu& c, CampaignRecord record) {
	civ3::storage_t<CampaignEntry> fill_storage{};
	civ3::storage_t<MappedFile> mapped_storage{};
	civ3::storage_t<TextReader> reader_storage{};
	constexpr uint32_t depth = 0x6cc;
	// The vector's allocator, an empty class's byte that nothing reads, is 0
	// (the original copies a byte of its frame that nothing writes).
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, record.as<civ3::DataIO>());
	const CampaignEntries entries = record.entries();
	entries.allocator() = 0;

	entries.first().set(0);
	entries.last().set(0);
	entries.end().set(0);
	const CampaignEntry fill = civ3::local_view<CampaignEntry>(fill_storage);
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, fill.as<civ3::DataIO>());
	fill.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
	direct_at<game::campaign_entry_set_fourcc>(c, depth, fill, ::civ3::source_literals::str_gmrc.ptr());
	civ3::direct_at<civ3::game::campaign_entry_clear>(c, depth, fill);
	direct_at<game::campaign_entries_resize>(c, depth, entries, CampaignEntries::least, fill);
	direct_at<game::campaign_entry_destruct>(c, depth, fill);
	record.io().vtable() = CIV3_VTABLE(campaign_record_vtable);
	const MappedFile mapped = civ3::local_view<MappedFile>(mapped_storage);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	if (!campaign_labels_loaded(c)) {
		const TextReader reader = civ3::local_view<TextReader>(reader_storage);
		civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
		civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, label_size);
		const gaddr<const char> labels = image_strings::labels_file(c).get();
		const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), labels, true);
		if (!civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, path,
			::source_literals::str_campaign_record.ptr())) {
			// lstrcpynA's: at most 0x103 bytes and a NUL. read_line is called
			// below lstrcpynA's count, which the original pushes first.
			for (uint32_t i = 0; i < label_count; ++i) {
				const gaddr<char> line = civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth + 4,
					reader);
				const std::string s = text(c, line);
				put(c, label(c, i), std::string_view(s).substr(0, label_size - 1));
			}
		}
		civ3::direct_at<civ3::engine::text_reader_close>(c, depth, reader);
		campaign_labels_loaded(c) = 1;
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
	}
	record.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_cmrc.get()), true);
	direct_at<game::campaign_entries_erase>(c, depth, entries, entries.first().get(), entries.last().get());
	CampaignEntry::Layout empty_storage{};
	const CampaignEntry empty = make_entry(c, depth, empty_storage);
	resize(c, depth, record, CampaignEntries::least, empty);
	direct_at<game::campaign_entry_destruct>(c, depth, empty);
	record.unknown_1c() = 0;
	record.count() = 0;
	if (direct_at<engine::mapped_file_open>(c, depth, mapped, record_file(c), 1u))
		direct_at<engine::mapped_file_close>(c, depth, mapped);
	else
		direct_at<record_create>(c, depth, record);
	direct_at<engine::mapped_file_destruct>(c, depth, mapped);
	return record;
}

bool civ3::hall_of_fame::record_create(Cpu& c, CampaignRecord record) {
	civ3::storage_t<MappedFile> mapped_storage{};
	// The calls are below a frame of their own (the original's is a dword
	// deeper once the search has found a file).
	constexpr uint32_t depth = 0x910;
	// The pattern: the folder of Conquests!' scenarios (0x00593f30's
	// constant), "*." and the extension, in the game's temporary string.
	put(c, civ3::temp_str(c).ptr(),
	    text(c, ::civ3::source_literals::str_conquests_folder.ptr()) + text(c, ::civ3::source_literals::str_any_extension.ptr()) +
	        text(c, ::civ3::image_strings::scenario_extension(c).get()));
	file::Entry found;
	const file::Found first = file::find_first(civ3::Bytes(c, civ3::temp_str(c).ptr()).str());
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
		const CampaignEntry e = make_entry(c, depth, e_storage);
		// The name without its folder and extension, where its last '.'
		// comes after the folder; else the whole name.
		const size_t slash = name.rfind('\\');
		const size_t base = slash == std::string::npos ? 0 : slash + 1;
		const size_t dot = name.rfind('.');
		put(c, e.name().ptr(), dot != std::string::npos && dot > base ? name.substr(base, dot - base) : name);
		bool campaign = false;
		for (uint32_t i = first_campaign; i < first_campaign + campaigns; ++i) {
			const std::string l = text(c, label(c, i));
			campaign = campaign || std::strncmp(l.c_str(), e.name().get().data(), l.size()) == 0;
		}
		if (campaign) {
			e.score() = CampaignEntry::no_score;
			e.campaign() = 1;
			if (record.size() <= record.count()) {
				CampaignEntry::Layout empty_storage{};
				const CampaignEntry empty = make_entry(c, depth, empty_storage);
				resize(c, depth, record, record.count() + 10, empty);
				entry_destruct(c, depth, empty);
			}
			const int32_t k = record.count();
			record.count() = k + 1;
			const CampaignEntry to = record.entry(k);
			game::campaign_entry_assign(c, to, e);
			write(c, depth, record, civ3::local_view<MappedFile>(mapped_storage));
			added = true;
		}
		entry_destruct(c, depth, e);
	} while (file::find_next(c, first.search, found) == file::Error::none);
	file::find_close(c, first.search);
	return added;
}

bool civ3::hall_of_fame::record_reload(Cpu& c, CampaignRecord record) {
	civ3::storage_t<MappedFile> mapped_storage{};
	constexpr uint32_t depth = 0x378;
	const MappedFile mapped = civ3::local_view<MappedFile>(mapped_storage);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	// The entries erased (erase(first, last), inlined): the copy of none of
	// them to the first, and what is left destroyed.
	const CampaignEntries entries = record.entries();
	const gaddr<civ3::CampaignEntry> last = entries.last().get();
	const gaddr<CampaignEntry> kept = direct_at<game::campaign_entries_copy>(c, depth, last, last, entries.first().get());
	direct_at<game::campaign_entries_destroy>(c, depth, entries, kept, last);
	entries.last().set(kept);
	CampaignEntry::Layout empty_storage{};
	const CampaignEntry empty = make_entry(c, depth, empty_storage);
	resize(c, depth, record, CampaignEntries::least, empty);
	entry_destruct(c, depth, empty);
	record.unknown_1c() = 0;
	record.count() = 0;
	read_or_create(c, depth, record, mapped);
	direct_at<engine::mapped_file_destruct>(c, depth, mapped);
	return true;
}

bool civ3::hall_of_fame::record_add(Cpu& c, CampaignRecord record, int32_t campaign, gaddr<const char> name,
                                    int32_t civilization, int32_t score, int32_t difficulty, int32_t victory,
                                    int32_t race) {
	civ3::storage_t<CampaignEntry> won_storage{};
	civ3::storage_t<MappedFile> mapped_storage{};
	constexpr uint32_t depth = 0x380;
	const CampaignEntry won = civ3::local_view<CampaignEntry>(won_storage);
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, won.as<civ3::DataIO>());
	won.io().vtable() = CIV3_VTABLE(campaign_entry_vtable);
	direct_at<game::campaign_entry_set_fourcc>(c, depth, won, ::civ3::source_literals::str_gmrc.ptr());
	civ3::direct_at<civ3::game::campaign_entry_clear>(c, depth, won);
	won.campaign() = campaign;
	put(c, won.name().ptr(), text(c, name));
	won.civilization() = civilization;
	won.score() = score;
	put(c, won.difficulty_name().ptr(), text(c, difficulty_name(c, difficulty)));
	put(c, won.civilization_name().ptr(), text(c, civilization_noun(c, depth, civilization)));
	const int32_t weight = weighed(c, depth, score, difficulty);
	const MappedFile mapped = civ3::local_view<MappedFile>(mapped_storage);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	civ3::direct_at<civ3::game::campaign_record_clear>(c, depth, record);
	read_or_create(c, depth, record, mapped);
	direct_at<engine::mapped_file_destruct>(c, depth, mapped);
	int32_t i = 0;
	while (i < record.count() && std::strcmp(record.entry(i).name().get().data(), won.name().get().data()) != 0) ++i;
	const CampaignEntry e = record.entry(i);
	// The campaign's entry takes the win where its own weighs no more.
	const auto old_weight = [&] {
		return direct_at<civ3::hall_of_fame::score>(c, depth, e.score().get(), e.difficulty().get());
	};
	if (i >= record.count() || old_weight() > weight) {
		entry_destruct(c, depth, won);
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
		put(c, won.difficulty_name().ptr(), text(c, difficulty_name(c, won.difficulty())));
	put(c, e.difficulty_name().ptr(), text(c, won.difficulty_name().ptr()));
	if (won.civilization_name().get().empty())
		put(c, won.civilization_name().ptr(), text(c, civilization_noun(c, depth, won.civilization())));
	put(c, e.civilization_name().ptr(), text(c, won.civilization_name().ptr()));
	write(c, depth, record, mapped);
	entry_destruct(c, depth, won);
	return true;
}

bool civ3::hall_of_fame::screen_init(Cpu& c, CampaignScreen screen, uint8_t show_next) {
	civ3::storage_t<Surface> surface_storage{};
	civ3::storage_t<MappedFile> mapped_storage{};
	civ3::storage_t<UiRect> rect_storage{};
	constexpr uint32_t depth = 0x308;
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	screen.show_next() = show_next;
	const CampaignRecord record = the_campaign_record(c);
	const MappedFile mapped = civ3::local_view<MappedFile>(mapped_storage);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	direct_at<game::campaign_entries_reset>(c, depth, record.entries());
	record.unknown_1c() = 0;
	record.count() = 0;
	read_or_create(c, depth, record, mapped);
	direct_at<engine::mapped_file_destruct>(c, depth, mapped);
	const auto resolve = [&](gaddr<const char> name) {
		return direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), name, true);
	};
	civ3::direct_at<civ3::engine::surface_init>(c, depth, surface,
		static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get()),
		static_cast<uint32_t>(civ3::the_scenario(c).screen_height().get()), 0, 1, 0, 0);
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface,
		resolve(::source_literals::str_campaign_background.ptr()), civ3::Palette::none(c), 0, 0x100, 1);
	// The background's sprite of the whole picture, by its image's size (the
	// surface's +4, an object of jgl's, whose vtable gives it).
	int32_t width = 0, height = 0;
	if (const JglSurface image(c, surface.jgl_surface()); image) {
		height = image.height_at(c, depth);
		width = image.width_at(c, depth);
	}
	direct_at<engine::sprite_copy_surface>(c, depth, screen.background(), surface, 0, 0, width, height, 1, 1);
	direct_at<engine::surface_release>(c, depth, surface);
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = the_scenario(c).screen_width().get();
	rect.bottom() = the_scenario(c).screen_height().get();
	direct_at<engine::window_set_rect>(c, depth, screen.form(), rect, nullptr, 0u,
	                                  Window(c, 0), Window(c, 0), engine::WindowFrameMetrics(c, 0));
	const auto half = [](int32_t dimension, int32_t size) {
		return static_cast<int32_t>(static_cast<uint32_t>(dimension) - static_cast<uint32_t>(size)) / 2;
	};
	const int32_t left = half(the_scenario(c).screen_width(), screen.width());
	const int32_t top = half(the_scenario(c).screen_height(), screen.height());

	// The four calls leave their arguments on the stack until the last.
	civ3::direct_at<civ3::engine::window_set_host>(c, depth, screen.as<civ3::Window>());
	civ3::direct_at<civ3::engine::window_show>(c, depth + 4, screen.as<civ3::Window>());
	civ3::direct_at<civ3::engine::window_set_host>(c, depth + 8, civ3::the_main_screen(c).as<civ3::Window>());
	civ3::direct_at<civ3::engine::window_show>(c, depth + 12, civ3::the_main_screen(c).as<civ3::Window>());
	const auto images = [](Button button, Array<Sprite, 3> sprites) {
		for (uint32_t k = 0; k < 3; ++k) button.images()[k] = sprites[k];
	};
	if (show_next) {
		const Button hall = screen.hall_of_fame_button();
		const Array<Sprite, 3> sprites = ok_button_sprites(c);
		direct_at<ui::button_create>(c, depth, hall, nullptr, 3, left + 0x3c0, top + 0x2da,
		                             sprites[0].width(), sprites[0].height(), screen.ptr(), 0);
		images(hall, sprites);
		direct_at<ui::button_set_tooltip>(c, depth, hall, label(c, 1));
		direct_at<engine::pcx_read>(c, depth, surface, resolve(::source_literals::str_campaign_buttons.ptr()),
		                           Palette::none(c), 0, 0x100, 2);
		const Array<Sprite, 3> next_images = screen.next_images();
		for (uint32_t k = 0; k < 3; ++k)
			direct_at<engine::sprite_from_surface>(c, depth, next_images[k], surface, 0,
			                                      static_cast<int32_t>(k * next_height), next_width, next_height, 1, 1);
		const Button next = screen.next_button();
		direct_at<ui::button_create>(c, depth, next, label(c, 8), 4, left + 200, top + 10,
		                             next_width, next_height, screen.ptr(), 0);
		images(next, next_images);
		direct_at<ui::button_set_tooltip>(c, depth, next, label(c, 9));
		next.control().form().window().close_at(c, depth);
	}
	const Button exit = screen.exit_button();
	const Array<Sprite, 3> sprites = close_button_sprites(c);
	direct_at<ui::button_create>(c, depth, exit, nullptr, 2, left + 0x3de, top + 0x2da,
	                             sprites[0].width(), sprites[0].height(), screen.ptr(), 0);
	images(exit, sprites);
	direct_at<ui::button_set_tooltip>(c, depth, exit, label(c, 2));
	direct_at<engine::surface_destruct>(c, depth, surface);
	return true;
}

namespace {

// fscanf(f, "%s %d %d %d %d %d\n", name, ...) (0x00540820's call): the name's
// bytes as they are read, its terminator, and each number into its target,
// up to the first that does not convert or the stream's end; what is not
// read keeps what it held.
void read_score(Cpu& c, uint32_t depth, gaddr<civ3::CrtFile> f, Bytes name, std::initializer_list<Local<int32_t>> targets) {
	namespace scan = crt::scan;
	scan::Stream in{c, depth, f};
	crt::lock_stream(c, depth, f);
	struct Unlock {
		Cpu& c;
		uint32_t depth;
		gaddr<civ3::CrtFile> f;
		~Unlock() { crt::unlock_stream(c, depth, f); }
	} unlock{c, depth, f};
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

void civ3::hall_of_fame::scores_write(Cpu& c, HallOfFame, int32_t victory, int32_t won) {
	civ3::storage_t<char[0x100]> buffer_storage{};
	// The calls are below the original's frame, which saves edi only around
	// the loop.
	constexpr uint32_t depth = 0x108;
	const civ3::gaddr<civ3::CrtFile> f = direct_at<crt::fopen>(c, depth, ::source_literals::str_high_scores.ptr().as<const char>(),
	                                         ::source_literals::str_append.ptr().as<const char>())
	                       ;
	const int32_t id = civ3::the_main_screen(c).screen_player();
	const Player p = player(c, static_cast<uint32_t>(id));
	std::string name = text(c, civ3::direct_at<civ3::players::leader_name>(c, depth, p));
	for (char& ch : name)
		if (ch == ' ') ch = '_';
	const Bytes buffer = civ3::bytes_of(civ3::local_view<char[0x100]>(buffer_storage));
	put(c, buffer.ptr<char>(), name);
	int32_t score;
	if (the_game(c).flags() & victory_point_flags) {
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
	crt::lock_stream(c, depth, gaddr<CrtFile>(f));
	crt::put_text(c, depth, gaddr<CrtFile>(f), line);
	crt::unlock_stream(c, depth, gaddr<CrtFile>(f));
	direct_at<crt::fclose>(c, depth, gaddr<CrtFile>(f));
}

void civ3::hall_of_fame::scores_read(Cpu& c, HallOfFame hall) {
	civ3::storage_t<HighScore> entry_storage{};
	civ3::storage_t<char[0x104]> name_storage{};
	civ3::storage_t<int32_t> race_storage{};
	civ3::storage_t<int32_t> score_storage{};
	civ3::storage_t<int32_t> difficulty_storage{};
	civ3::storage_t<int32_t> victory_storage{};
	civ3::storage_t<int32_t> won_storage{};
	// The calls are below the original's frame, a dword deeper once the
	// file is open.
	constexpr uint32_t depth = 0x244, reading = 0x248;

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
			if (list.first()) list.first()->delete_instance_at(c, depth, 1u);
			list.first().set(list.cursor().get());
		}
	}
	const gaddr<CrtFile> f =
		direct_at<crt::fopen>(c, depth, ::source_literals::str_high_scores.ptr().as<const char>(), ::source_literals::str_read.ptr().as<const char>())
			;
	if (!f || crt::at_eof(c, f)) return;

	const Bytes name = civ3::bytes_of(civ3::local_view<char[0x104]>(name_storage));
	const Local<int32_t> race = civ3::local_view<int32_t>(race_storage), score = civ3::local_view<int32_t>(score_storage),
	                     difficulty = civ3::local_view<int32_t>(difficulty_storage), victory = civ3::local_view<int32_t>(victory_storage),
	                     won = civ3::local_view<int32_t>(won_storage);
	do {
		read_score(c, reading, f, name, {race, score, difficulty, victory, won});
		std::string decoded(name.str());
		for (char& ch : decoded)
			if (ch == '_') ch = ' ';
		put(c, name.ptr<char>(), decoded);
		put(c, entry.name().ptr(), decoded);
		entry.race() = race.get();
		entry.score() = score.get();
		entry.difficulty() = difficulty.get();
		entry.victory() = victory.get();
		entry.won() = won.get();
		direct_at<scores_insert>(c, reading, hall.scores(), entry);
	} while (!crt::at_eof(c, f));
}

CIV3_ADAPTER(campaign_record_construct, civ3::hall_of_fame::record_construct);
CIV3_ADAPTER(campaign_record_destruct, civ3::hall_of_fame::record_destruct);
CIV3_ADAPTER(campaign_record_create, civ3::hall_of_fame::record_create);
CIV3_ADAPTER(campaign_record_reload, civ3::hall_of_fame::record_reload);
CIV3_ADAPTER(campaign_record_add, civ3::hall_of_fame::record_add);
CIV3_ADAPTER(campaign_screen_init, civ3::hall_of_fame::screen_init);
CIV3_ADAPTER(high_scores_write, civ3::hall_of_fame::scores_write);
CIV3_ADAPTER(high_scores_read, civ3::hall_of_fame::scores_read);

int32_t civ3::hall_of_fame::score(Cpu& c, int32_t score, int32_t difficulty) { return weighed(c, 0, score, difficulty); }

// Whether every campaign of the record, read again, is won: its score weighed
// by its difficulty at least 1. None where the read fails.
bool civ3::hall_of_fame::record_all_won(Cpu& c, CampaignRecord record) {
	if (!direct<record_reload>(c, record)) return false;
	const int32_t n = record.count();
	for (int32_t i = 0; i < n; ++i)
		if (weighed(c, 0, record.entry(i).score(), record.entry(i).difficulty()) < 1) return false;
	return true;
}

CIV3_ADAPTER(campaign_score, civ3::hall_of_fame::score);
CIV3_ADAPTER(campaign_record_all_won, civ3::hall_of_fame::record_all_won);

// An entry's scalar deleting destructor, slot 0 of its vtable.
civ3::CampaignEntry civ3::game::campaign_entry_delete(Cpu& c, CampaignEntry entry, uint32_t flags) {
	direct<campaign_entry_destruct>(c, entry);
	if (flags & 1) direct<crt::operator_delete>(c, entry.ptr());
	return entry;
}
CIV3_ADAPTER(campaign_entry_delete, civ3::game::campaign_entry_delete);

// An entry's read (DataIO::read_slot, slot 0xc) from `bytes`: its version's
// record, then the one of its fields from its name to its race, then, from
// version 1, its names'. The bytes read.
uint32_t civ3::game::campaign_entry_read(rc::Cpu& c, const civ3::CampaignEntry e, const gaddr<uint8_t> bytes) {
	const auto read = [&](const civ3::SavedRange<civ3::CampaignEntry>& r, gaddr<uint8_t> at) {
		return read_saved_record(c, e.io(), e, r, civ3::Bytes(c, at));
	};
	uint32_t n = read(civ3::campaign_entry_version, bytes);
	n += read(civ3::campaign_entry_fields, bytes + static_cast<int32_t>(n));
	if (e.version() >= 1) n += read(civ3::campaign_entry_names, bytes + static_cast<int32_t>(n));
	return n;
}
CIV3_ADAPTER(campaign_entry_read, civ3::game::campaign_entry_read);
