// A unit type's art's making and end (civ3/include/civ3/engine/animation.h),
// its lists' deleting destructors, and the units' art (globals::unit_art,
// civ3/include/civ3/engine/unit_art.h): its making and its end at the exit.
#include "civ3/engine/image_strings.h"
#include "civ3/engine/native/unit_art.h"
#include "civ3/engine/ini_file.h"
#include "civ3/engine/native/animation.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/flc.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_LITERAL(float_0_001, float, 0x1.0624de0000000p-10f);
CIV3_STRING(str_amb, "amb");
CIV3_STRING(str_animation_not_found, " Animation File not Found\n");
CIV3_STRING(str_ini_animations, "Animations");
CIV3_STRING(str_ini_fast_speed, "Fast Speed");
CIV3_STRING(str_ini_normal_speed, "Normal Speed");
CIV3_STRING(str_ini_palette, "PALETTE");
CIV3_STRING(str_ini_palette_section, "Palette");
CIV3_STRING(str_ini_show_attack_once, "ShowAttackAnimOnce");
CIV3_STRING(str_ini_show_drop, "ShowDrop");
CIV3_STRING(str_ini_show_launch, "ShowLaunch");
CIV3_STRING(str_ini_sound_effects, "Sound Effects");
CIV3_STRING(str_ini_speed, "Speed");
CIV3_STRING(str_ini_timing, "Timing");
CIV3_STRING(str_ini_version, "VERSION");
CIV3_STRING(str_ini_version_section, "Version");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "platform/process.h"
#include "civ3/ui/animator.h"

#include <bit>
#include <cstring>

namespace {
using civ3::DwordList;
using civ3::UnitTypeArt;

// A block of the heap freed: an array, a node, or an object.
void free_block(rc::Cpu& c, civ3::gaddr<const void> block) {
	civ3::direct<civ3::crt::operator_delete>(c, block.as<void>());
}
template <class V> requires requires { typename V::Layout; } void free_block(rc::Cpu& c, const V& object) {
	free_block(c, object.ptr());
}

template <class V> V delete_if(rc::Cpu& c, V self, uint32_t flags) {
	if (flags & 1) free_block(c, self);
	return self;
}

// An empty list of the art's: its vtable, no array.
void empty_list(const DwordList& list, civ3::Vtable vtable) {
	list.vtable() = vtable;
	list.array() = nullptr;
	list.capacity() = 0;
	list.count() = 0;
}

// A list's destructor, inlined: its vtable, its array freed and none.
void end_list(rc::Cpu& c, const DwordList& list, civ3::Vtable vtable) {
	list.vtable() = vtable;
	if (const civ3::gaddr<civ3::Word> array = list.array().get()) free_block(c, array);
	list.array() = nullptr;
}

} // namespace

// The animations' info's constructor (0x00405c10): its base's, its vtable,
// no path or palette, its 0xc -1 and the rest 0.
civ3::AnimationInfo civ3::engine::animation_info_construct(rc::Cpu& c, const civ3::AnimationInfo info) {
	direct<animation_info_base_construct>(c, info);
	info.vtable() = CIV3_VTABLE(animation_info_vtable);
	info.width() = 0;
	info.height() = 0;
	info.trimmed_width() = 0;
	info.trimmed_height() = 0;
	info.unknown_20() = 0;
	info.unknown_24() = 0;
	info.path() = nullptr;
	info.palette() = 0;
	info.unknown_0c() = -1;
	return info;
}
CIV3_ADAPTER(animation_info_construct, civ3::engine::animation_info_construct);

// A unit type's art's constructor (0x00404360): its info's, its lists empty,
// no sounds' paths, its INI's flags as unread (ShowLaunch and ShowDrop 1).
UnitTypeArt civ3::engine::unit_type_art_construct(rc::Cpu& c, UnitTypeArt art) {
	direct<animation_info_construct>(c, art.info());
	empty_list(art.flcs(), CIV3_VTABLE(unit_art_flcs_vtable));
	empty_list(art.flcs2(), CIV3_VTABLE(unit_art_flcs_vtable));
	empty_list(art.loaded(), CIV3_VTABLE(unit_art_flcs_vtable));
	empty_list(art.loaded2(), CIV3_VTABLE(unit_art_flcs_vtable));
	empty_list(art.sounds(), CIV3_VTABLE(unit_art_sounds_vtable));
	empty_list(art.frame_lengths(), CIV3_VTABLE(unit_art_lengths_vtable));
	empty_list(art.frame_counts(), CIV3_VTABLE(unit_art_counts_vtable));
	art.vtable() = CIV3_VTABLE(unit_type_art_vtable);
	for (uint32_t k = 0; k < 19; ++k) art.sound_paths()[k] = nullptr;
	for (uint32_t k = 0; k < 6; ++k) art.unknown_1f4()[k] = 0;
	art.show_launch() = 1;
	art.show_drop() = 1;
	art.users() = 0;
	art.release_countdown() = 0;
	art.show_attack_once() = 0;
	return art;
}
CIV3_ADAPTER(unit_type_art_construct, civ3::engine::unit_type_art_construct);

// Its reset before its INI is read (0x004046c0): no users, no countdown and
// the INI's flags as unread. 0.
uint32_t civ3::engine::unit_type_art_reset(rc::Cpu&, const civ3::UnitTypeArt art) {
	for (uint32_t k = 0; k < 6; ++k) art.unknown_1f4()[k] = 0;
	art.users() = 0;
	art.release_countdown() = 0;
	art.show_attack_once() = 0;
	art.show_launch() = 1;
	art.show_drop() = 1;
	return 0;
}
CIV3_ADAPTER(unit_type_art_reset, civ3::engine::unit_type_art_reset);

// Its destructor (0x004044b0): the FLCs it loaded deleted (their second ones
// too where its version is 0), its sounds' paths freed, its sounds taken out
// of the mixer (the null ones too) and deleted, then its lists ended, last
// to first, and its info's.
void civ3::engine::unit_type_art_destruct(rc::Cpu& c, const civ3::UnitTypeArt art) {
	art.vtable() = CIV3_VTABLE(unit_type_art_vtable);
	for (uint32_t k = 0; k < art.loaded().count(); ++k) {
		if (const Flc flc = *art.loaded().items<civ3::gaddr<Flc>>()[k]) flc.delete_with(c, 1);
		if (art.version() != 0) continue;
		if (const Flc flc = *art.loaded2().items<civ3::gaddr<Flc>>()[k]) flc.delete_with(c, 1);
	}
	for (uint32_t k = 0; k < 19; ++k) {
		if (!art.sound_paths()[k]) continue;
		free_block(c, art.sound_paths()[k].get());
		art.sound_paths()[k] = nullptr;
	}
	for (uint32_t k = 0; k < art.sounds().count(); ++k) {
		direct<sound_mixer_remove>(c, the_sound_wave_manager(c), *art.sounds().items<civ3::gaddr<SoundProxy>>()[k]);
		if (const SoundProxy sound = *art.sounds().items<civ3::gaddr<SoundProxy>>()[k]) sound.delete_sound(c, 1);
		art.sounds().array()[k] = 0;
	}
	if (const civ3::gaddr<civ3::Word> array = art.sounds().array().get()) free_block(c, array);
	art.sounds().array() = nullptr;
	art.sounds().capacity() = 0;
	art.sounds().count() = 0;
	end_list(c, art.frame_counts(), CIV3_VTABLE(unit_art_counts_vtable));
	end_list(c, art.frame_lengths(), CIV3_VTABLE(unit_art_lengths_vtable));
	end_list(c, art.sounds(), CIV3_VTABLE(unit_art_sounds_vtable));
	end_list(c, art.loaded2(), CIV3_VTABLE(unit_art_flcs_vtable));
	end_list(c, art.loaded(), CIV3_VTABLE(unit_art_flcs_vtable));
	end_list(c, art.flcs2(), CIV3_VTABLE(unit_art_flcs_vtable));
	end_list(c, art.flcs(), CIV3_VTABLE(unit_art_flcs_vtable));
	direct<animation_info_destruct>(c, art.info());
}
CIV3_ADAPTER(unit_type_art_destruct, civ3::engine::unit_type_art_destruct);

UnitTypeArt civ3::engine::unit_type_art_delete(rc::Cpu& c, UnitTypeArt self, uint32_t flags) {
	direct<unit_type_art_destruct>(c, self);
	delete_if(c, self, flags);
	return self;
}
CIV3_ADAPTER(unit_type_art_delete, civ3::engine::unit_type_art_delete);

// The deleting destructors of the art's lists (of the FLCs, the sounds, the
// frames' lengths and counts) and of the INI reader's list of the FLCs'
// names: the vtable, the array freed, then the block where the flags ask.
namespace {
DwordList delete_list(rc::Cpu& c, DwordList list, civ3::Vtable vtable, uint32_t flags) {
	end_list(c, list, vtable);
	delete_if(c, list, flags);
	return list;
}
} // namespace
DwordList civ3::engine::unit_art_flcs_delete(rc::Cpu& c, DwordList list, uint32_t flags) {
	return delete_list(c, list, CIV3_VTABLE(unit_art_flcs_vtable), flags);
}
CIV3_ADAPTER(unit_art_flcs_delete, civ3::engine::unit_art_flcs_delete);
DwordList civ3::engine::unit_art_sounds_delete(rc::Cpu& c, DwordList list, uint32_t flags) {
	return delete_list(c, list, CIV3_VTABLE(unit_art_sounds_vtable), flags);
}
CIV3_ADAPTER(unit_art_sounds_delete, civ3::engine::unit_art_sounds_delete);
DwordList civ3::engine::unit_art_lengths_delete(rc::Cpu& c, DwordList list, uint32_t flags) {
	return delete_list(c, list, CIV3_VTABLE(unit_art_lengths_vtable), flags);
}
CIV3_ADAPTER(unit_art_lengths_delete, civ3::engine::unit_art_lengths_delete);
DwordList civ3::engine::unit_art_counts_delete(rc::Cpu& c, DwordList list, uint32_t flags) {
	return delete_list(c, list, CIV3_VTABLE(unit_art_counts_vtable), flags);
}
CIV3_ADAPTER(unit_art_counts_delete, civ3::engine::unit_art_counts_delete);
DwordList civ3::engine::unit_art_names_delete(rc::Cpu& c, DwordList list, uint32_t flags) {
	return delete_list(c, list, CIV3_VTABLE(unit_art_names_vtable), flags);
}
CIV3_ADAPTER(unit_art_names_delete, civ3::engine::unit_art_names_delete);

namespace {

// A std::list's head node, made with operator new: its own next and
// previous.
civ3::ListNode make_head(rc::Cpu& c) {
	const civ3::ListNode head = civ3::ListNode(c, civ3::direct<civ3::crt::operator_new>(c, sizeof(civ3::ListNodeLayout)).as<civ3::ListNode>());
	const civ3::ListNode node = head;
	node.next() = head;
	node.prev() = head;
	return head;
}

// A node of a list unlinked and freed (ptr_list_erase's), its size one less.
void erase(rc::Cpu& c, civ3::ListNode node, civ3::Field<uint32_t> size) {
	const civ3::ListNode n = node;
	n.prev()->next() = n.next().get();
	n.next()->prev() = n.prev().get();
	free_block(c, node);
	size -= 1;
}

void erase_all(rc::Cpu& c, civ3::ListNode head, civ3::Field<uint32_t> size) {
	for (civ3::ListNode node = *head.next(); node != head;) {
		const civ3::ListNode next = *node.next();
		erase(c, node, size);
		node = next;
	}
}

} // namespace

// The units' art's constructor (0x00405d40): its two lists, each a head made
// with operator new, and its vtable. Each list's allocator, an empty class's
// byte that nothing reads, is 0 (the original copies bytes of its frame that
// nothing sets, 0x00405d58 and 0x00405d85).
civ3::UnitArt civ3::engine::unit_art_construct(rc::Cpu& c, const civ3::UnitArt art) {
	art.released_allocator() = 0;

	art.released().set(make_head(c));
	art.released_count() = 0;
	art.loaded_allocator() = 0;

	art.loaded().set(make_head(c));
	art.loaded_count() = 0;
	art.vtable() = CIV3_VTABLE(unit_art_vtable);
	return art;
}
CIV3_ADAPTER(unit_art_construct, civ3::engine::unit_art_construct);

// Its destructor (0x00405df0): the arts it loaded deleted and both lists
// emptied, its palettes ended, the palettes' and sheets' lists released and
// the dimmed colour tables freed, then each list's head freed.
void civ3::engine::unit_art_destruct(rc::Cpu& c, const civ3::UnitArt art) {
	art.vtable() = CIV3_VTABLE(unit_art_vtable);
	const civ3::ListNode loaded = ListNode(c, art.loaded().get());
	for (civ3::ListNode node = *loaded.next(); node != loaded; node = *node.next())
		if (const UnitTypeArt held = UnitTypeArt(c, node.value().get().as<UnitTypeArt>())) held.delete_with(c, 1);
	erase_all(c, loaded, art.loaded_count());
	erase_all(c, *art.released(), art.released_count());
	for (uint32_t k = 0; k < 32; ++k) {
		const Palette palette = *art.palettes()[k];
		if (!palette) continue;
		direct<palette_destruct>(c, palette);
		free_block(c, palette);
	}
	direct<unit_art_release_lists>(c);
	direct<unit_art_free_shades>(c);
	const auto end_list_of = [&](civ3::Ptr<civ3::ListNode> head, civ3::Field<uint32_t> size) {
		erase_all(c, *head, size);
		free_block(c, head.get());
		head = nullptr;
		size = 0;
	};
	end_list_of(art.loaded(), art.loaded_count());
	end_list_of(art.released(), art.released_count());
	return;
}
CIV3_ADAPTER(unit_art_destruct, civ3::engine::unit_art_destruct);

civ3::UnitArt civ3::engine::unit_art_delete(rc::Cpu& c, UnitArt self, uint32_t flags) {
	direct<unit_art_destruct>(c, self);
	delete_if(c, self, flags);
	return self;
}
CIV3_ADAPTER(unit_art_delete, civ3::engine::unit_art_delete);

// Its static initialiser's atexit destructor (0x00405d30).
void civ3::engine::unit_art_destroy(rc::Cpu& c) {
	direct<unit_art_destruct>(c, the_unit_art(c));
}
CIV3_ADAPTER(unit_art_destroy, civ3::engine::unit_art_destroy);

// The palettes' and the sheets' lists released (0x004039b0): each palette
// ended and freed, each sheet deleted (its slot 0), then each list deleted
// (its slot 0) and none. 0.
namespace {
struct SheetLayout { civ3::vptr vtable; };
struct Sheet : civ3::View<Sheet, SheetLayout> {
	using View::View;
	CIV3_VIRTUAL(delete_with, 0, void(uint32_t))
};
} // namespace

uint32_t civ3::engine::unit_art_release_lists(rc::Cpu& c) {
	if (const DwordList palettes = *unit_art_palette_list(c)) {
		for (uint32_t k = 0; k < palettes.count(); ++k) {
			const Palette palette = *palettes.items<civ3::gaddr<Palette>>()[k];
			if (!palette) continue;
			direct<palette_destruct>(c, palette);
			free_block(c, palette);
		}
		palettes.delete_with(c, 1);
		unit_art_palette_list(c) = nullptr;
	}
	if (const DwordList sheets = *unit_art_sheet_list(c)) {
		for (uint32_t k = 0; k < sheets.count(); ++k)
			if (const Sheet sheet = *sheets.items<civ3::gaddr<Sheet>>()[k]) sheet.delete_with(c, 1);
		sheets.delete_with(c, 1);
		unit_art_sheet_list(c) = nullptr;
	}
	return 0;
}
CIV3_ADAPTER(unit_art_release_lists, civ3::engine::unit_art_release_lists);

// The dimmed colour tables' block freed (0x00404330), its pointer left. 0.
uint32_t civ3::engine::unit_art_free_shades(rc::Cpu& c) {
	if (const civ3::gaddr<uint16_t> shades = resource_shades(c).get()) free_block(c, shades);
	return 0;
}
CIV3_ADAPTER(unit_art_free_shades, civ3::engine::unit_art_free_shades);

// ------------------------------------------------------------------ an animation's art

namespace {

// A node of `value` put at the end of a list (ptr_list_insert before the
// head, inlined), its size one more.
void push_back(rc::Cpu& c, civ3::gaddr<civ3::ListNode> head, civ3::Field<uint32_t> size, civ3::gaddr<void> value) {
	const civ3::ListNode h(c, head);
	const civ3::ListNode last = *h.prev();
	const civ3::ListNode node = civ3::ListNode(c, civ3::direct<civ3::crt::operator_new>(c, sizeof(civ3::ListNodeLayout)).as<civ3::ListNode>());
	const civ3::ListNode n = node;
	n.next() = head;
	n.prev() = last ? last : node;
	h.prev() = node;
	n.prev()->next() = node;
	if (n.value().ptr()) n.value() = value;
	size += 1;
}

// An animation's hold on its art let go: where it was the art's last user,
// the art goes to the released list, freed after ten refreshes; its sounds
// are released and it holds no art.
void let_go(rc::Cpu& c, civ3::UnitArt units, civ3::Animation a) {
	if (!a.holds_art()) return;
	const UnitTypeArt art = a.art();
	art.users() -= 1;
	if (art.users() == 0) {
		push_back(c, units.released().get(), units.released_count(), art.ptr());
		art.release_countdown() = 10;
	}
	civ3::direct<civ3::engine::animation_sounds_release>(c, a);
	a.holds_art() = 0;
}

} // namespace

// unit_animation_release(animation) (0x00406200): its hold on its art let go.
void civ3::engine::unit_animation_release(rc::Cpu& c, UnitArt units, Animation a) {
	let_go(c, units, a);
}
CIV3_ADAPTER(unit_animation_release, civ3::engine::unit_animation_release);

// The refresh (0x00406120): each released art's countdown one less, and an
// art whose countdown ends deleted (its slot 0) and taken out of the loaded
// list, and out of the released one.
void civ3::engine::unit_art_refresh(rc::Cpu& c, const civ3::UnitArt units) {
	for (civ3::ListNode node = *civ3::ListNode(c, units.released().get()).next(); node != units.released().get();) {
		const UnitTypeArt art = UnitTypeArt(c, node.value().get().as<UnitTypeArt>());
		art.release_countdown() -= 1;
		if (art.release_countdown() != 0) {
			node = *node.next();
			continue;
		}
		const civ3::ListNode loaded = ListNode(c, units.loaded().get());
		for (civ3::ListNode at = *loaded.next(); at != loaded; at = *at.next()) {
			if (!civ3::same_place(at.value().get(), art)) continue;
			if (const UnitTypeArt held = UnitTypeArt(c, at.value().get().as<UnitTypeArt>())) held.delete_with(c, 1);
			erase(c, at, units.loaded_count());
			break;
		}
		const civ3::ListNode next = *node.next();
		erase(c, node, units.released_count());
		node = next;
	}
	return;
}
CIV3_ADAPTER(unit_art_refresh, civ3::engine::unit_art_refresh);

// unit_art_load_animation(path, animation, player, flags, unused, sounds)
// (0x004062a0): the animation's old art let go; the unit type's art of the
// INI at `path` (as the scenario resolves it), the loaded one of that path
// (out of the released list, where it was, with its countdown ended) or one
// made and read now (none where its read fails), one user more; then the
// animation's flags, its owner's race and its art, which it holds, and,
// where asked, its kinds' sounds.
void civ3::engine::unit_art_load_animation(rc::Cpu& c, UnitArt units, gaddr<const char> path, Animation a,
                                          int32_t player, uint32_t flags, uint32_t, bool sounds) {
	let_go(c, units, a);
	const Bytes resolved(c, direct<paths::scenario_resolve>(c, the_scenario(c), path, true));
	UnitTypeArt art(c, 0);
	bool found = false;
	const civ3::ListNode loaded = ListNode(c, units.loaded().get());
	for (civ3::ListNode node = *loaded.next(); node != loaded; node = *node.next()) {
		const civ3::gaddr<const char> name = UnitTypeArt(c, node.value().get().as<UnitTypeArt>()).ini_path(c);
		if (Bytes(c, name).str() != resolved.str()) continue;
		const UnitTypeArt held = UnitTypeArt(c, node.value().get().as<UnitTypeArt>());
		if (held.release_countdown() > 0) {
			const civ3::ListNode released = ListNode(c, units.released().get());
			for (civ3::ListNode at = *released.next(); at != released;) {
				const civ3::ListNode next = *at.next();
				if (civ3::same_place(at.value().get(), held)) erase(c, at, units.released_count());
				at = next;
			}
			held.release_countdown() = 0;
		}
		held.users() += 1;
		art = held;
		found = true;
		break;
	}
	if (!found) {
		const UnitTypeArt block = UnitTypeArt(c, direct<crt::operator_new>(c, sizeof(UnitTypeArtLayout)).as<UnitTypeArt>());
		if (block) art = direct<unit_type_art_construct>(c, block);
		direct<unit_type_art_reset>(c, art);
		if (art.read_ini(c, path, flags) == 0) {
			push_back(c, units.loaded().get(), units.loaded_count(), art.ptr());
			art.users() += 1;
		} else {
			if (art) art.delete_with(c, 1);
			art = UnitTypeArt(c, 0);
		}
	}
	a.base_unknown_34() = static_cast<int32_t>(flags);
	civ3::direct<civ3::engine::animation_set_race>(c, a, civ3::player(c, player).race());
	direct<animation_set_info>(c, a, art);
	a.holds_art() = 1;
	if (sounds) civ3::direct<civ3::engine::animation_load_sounds>(c, a);
}
CIV3_ADAPTER(unit_art_load_animation, civ3::engine::unit_art_load_animation);

// unit_set_worker_animation(unit, job) (0x004068e0, `this` the units' art,
// which it reads not): the animation kind of a worker's job (worker_kind,
// the jump table at 0x00406984), which the unit's animation plays from a
// random frame of the C runtime's rand where it plays another; a unit whose
// kind is held (Unit::unknown_24d) has it queued instead.
namespace {
int32_t worker_kind(uint32_t job) {
	switch (job) {
	case 0: return 0x0e;
	case 1: case 8: return 0x0f;
	case 2: case 0xc: return 0x0b;
	case 3: case 4: return 0x0d;
	case 5: return 0x12;
	case 6: return 0x11;
	case 7: return 0x10;
	default: return 1;
	}
}
} // namespace
uint32_t civ3::engine::unit_set_worker_animation(rc::Cpu& c, UnitArt, Unit u, uint32_t job) {
	const int32_t kind = worker_kind(job);
	const civ3::Animation a = u.animation();
	if (a.kind() == kind) return static_cast<uint32_t>(kind);
	if (u.unknown_24d()) {
		a.queued_kind() = kind;
		return static_cast<uint32_t>(kind);
	}
	a.kind() = kind;
	const int32_t frames = civ3::direct<civ3::animations::art_frame_count>(c, a.info().get().as<civ3::UnitTypeArt>(), kind);
	const int32_t r = static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c));
	if (frames == 0) civ3::divide_error(c, "unit_set_worker_animation");
	a.frame() = r % frames;
	a.queued_kind() = 0;
	return 0;
}

CIV3_ADAPTER(unit_set_worker_animation, civ3::engine::unit_set_worker_animation);

// unit_clear_worker_animation(unit) (0x004069c0): the idle kind queued.
void civ3::engine::unit_clear_worker_animation(rc::Cpu&, UnitArt, Unit u) {
	u.animation().queued_kind() = Animation::idle;
}
CIV3_ADAPTER(unit_clear_worker_animation, civ3::engine::unit_clear_worker_animation);

// unit_refresh_art(unit) (0x00406b40): where the scenario gives the unit
// another animation's INI for its owner's era than its art's, the unit's hold
// on its art let go and the other loaded, with its sounds.
void civ3::engine::unit_refresh_art(rc::Cpu& c, UnitArt units, Unit u) {
	const int32_t owner = u.owner();
	const civ3::gaddr<char> path = temp_str(c).ptr();
	if (!direct<civ3::units::animation_path>(c, the_scenario(c), u, player(c, owner).era(), path, owner)) return;
	const Animation a = u.animation();
	const UnitTypeArt art = a.art();
	const Bytes resolved(c, direct<paths::scenario_resolve>(c, the_scenario(c), path.as<const char>(), true));
	const civ3::gaddr<const char> name = art.ini_path(c);
	if (Bytes(c, name).str() == resolved.str()) return;
	let_go(c, units, a);
	direct<unit_art_load_animation>(c, units, path.as<const char>(), a, u.owner(), 0xffffffffu, 1, true);
}
CIV3_ADAPTER(unit_refresh_art, civ3::engine::unit_refresh_art);

// animations_step(seconds, units, count, animations) (0x00405fc0): the step's
// seconds (the default step's for more than half a second, as the x87's
// compare leaves its condition codes), then the animator's marker, each unit
// of `units` with an id and its art held, an army's best defender where the
// unit is an army that is not dead (its id dropped where the list has no
// such unit holding its art) and each animation of the vector that holds its
// art, each stepped by its slot 4 (animation_update).
void civ3::engine::animations_step(rc::Cpu& c, UnitArt units, uint32_t seconds_bits, gaddr<gaddr<Unit>> list,
                                  int32_t count, PointerVector vector) {
	const double seconds = static_cast<double>(std::bit_cast<float>(seconds_bits));
	const double half = static_cast<double>(::civ3::source_literals::float_half.get());
	// fcom sets C0|C3 for <= or unordered (NaN), keeping the incoming bits.
	units.step_bits() = !(seconds > half) ? seconds_bits : units.default_step_bits().get();
	the_animator(c).marker().update(c, units.step_bits());
	const Array<Ptr<Unit>, 0> drawing_units = elements(c, list);
	const civ3::IdList ids = civ3::the_unit_list(c);
	for (int32_t i = 0; i < count; ++i) {
		const Unit u = *drawing_units[i];
		if (u.id() < 0) continue;
		if (u.animation().holds_art()) u.animation().update(c, units.step_bits());
		if (!civ3::direct<civ3::units::has_ability>(c, u, int32_t{civ3::biq::UnitType::army})) continue;
		const Unit again = *drawing_units[i];
		const int32_t left = civ3::direct<civ3::units::max_hit_points>(c, again) - again.damage();
		if (left <= 0) continue;
		const Unit army = *drawing_units[i];
		const int32_t top = army.army_top_defender();
		if (top == -1 || top < 0 || top > ids.last()) continue;
		const civ3::Unit defender = civ3::find_unit(ids, top);
		if (defender && defender.animation().holds_art()) defender.animation().update(c, units.step_bits());
		else army.army_top_defender() = -1;
	}
	for (uint32_t k = 0;; ++k) {
		const auto first = vector.first().get();
		if (!first || k >= vector.size()) break;
		const Array<Ptr<Animation>, 0> effects = elements(c, first.as<gaddr<Animation>>());
		const Animation a = *effects[k];
		if (a.holds_art()) a.update(c, units.step_bits());
	}
}
CIV3_ADAPTER(animations_step, civ3::engine::animations_step);

// The players' fortified units' animations (0x004f4ea0, at the turn's end):
// of the units of `player` but the screen's player's that are fortified and
// whose art has the fortify kind, those that play another play it from its
// last frame facing 3, or have it queued where their kind is held.
void civ3::engine::player_fortify_unit_animations(rc::Cpu& c, const int32_t player) {
	const civ3::IdList ids = civ3::the_unit_list(c);
	for (int32_t id = 0; id <= ids.last(); ++id) {
		const civ3::Unit u = civ3::find_unit(ids, id);
		if (!u) continue;
		const int32_t owner = u.owner();
		if (owner == civ3::the_main_screen(c).screen_player().get() || owner != player) continue;
		if (u.state() != civ3::Unit::fortified) continue;
		const civ3::Animation a = u.animation();
		if (!static_cast<uint8_t>(direct<unit_type_art_has>(c, a.art(), Animation::fortify)))
			continue;
		if (a.kind() == civ3::Animation::fortify) continue;
		if (u.unknown_24d()) {
			a.direction() = 3;
			a.queued_kind() = civ3::Animation::fortify;
			continue;
		}
		a.unknown_20() = 3;
		a.kind() = civ3::Animation::fortify;
		a.frame() = civ3::direct<civ3::animations::art_frame_count>(c, a.info().get().as<civ3::UnitTypeArt>(), int32_t{civ3::Animation::fortify}) - 1;
		a.queued_kind() = 0;
	}
	return;
}
CIV3_ADAPTER(player_fortify_unit_animations, civ3::engine::player_fortify_unit_animations);

// Their fortifications' ends (0x004f4f70, as the turn starts): of the same
// players' units, those that play the fortify kind play the idle one from
// its frame 1, no longer held at its last frame, or have it queued where
// their kind is held, in which case the animator runs once afterwards, as
// if animating.
void civ3::engine::player_reset_unit_animations(rc::Cpu& c, const int32_t player) {
	const civ3::IdList ids = civ3::the_unit_list(c);
	bool queued = false;
	for (int32_t id = 0; id <= ids.last(); ++id) {
		const civ3::Unit u = civ3::find_unit(ids, id);
		if (!u) continue;
		const int32_t owner = u.owner();
		if (owner == civ3::the_main_screen(c).screen_player().get() || owner != player) continue;
		const civ3::Animation a = u.animation();
		if (a.kind() != civ3::Animation::fortify) continue;
		if (u.unknown_24d()) {
			a.queued_kind() = civ3::Animation::idle;
			queued = true;
			continue;
		}
		a.kind() = civ3::Animation::idle;
		a.holds_last_frame() = 0;
		a.frame() = 1;
		a.queued_kind() = 0;
	}
	if (!queued) return;
	const civ3::Animator animator = civ3::the_animator(c);
	animator.animating() = 1;
	civ3::direct<civ3::ui::animator_run>(c, animator);
	animator.animating() = 0;
	return;
}
CIV3_ADAPTER(player_reset_unit_animations, civ3::engine::player_reset_unit_animations);

// The units' animations after a load (0x0058ff50): a fortified unit whose
// art has the fortify kind and that is in no army plays it from its last
// frame; another, with a job, of a type with the workers' AI strategy (bit
// 12), plays its job's (unit_set_worker_animation).
void civ3::engine::units_set_animations(rc::Cpu& c) {
	const civ3::IdList ids = civ3::the_unit_list(c);
	for (int32_t id = 0; id <= ids.last(); ++id) {
		const civ3::Unit u = civ3::find_unit(ids, id);
		if (!u) continue;
		const civ3::Animation a = u.animation();
		if (u.state() == civ3::Unit::fortified &&
		    static_cast<uint8_t>(direct<unit_type_art_has>(c, a.art(), Animation::fortify)) &&
		    !civ3::direct<civ3::units::containing_army>(c, u)) {
			a.kind() = civ3::Animation::fortify;
			a.frame() = civ3::direct<civ3::animations::art_frame_count>(c, a.info().get().as<civ3::UnitTypeArt>(), int32_t{civ3::Animation::fortify}) - 1;
			a.queued_kind() = 0;
			continue;
		}
		if (u.job() == -1) continue;
		if (!(civ3::the_scenario(c).unit_types()[static_cast<uint32_t>(u.type().get())].ai_strategies() >> 12 & 1)) continue;
		direct<unit_set_worker_animation>(c, the_unit_art(c), u, static_cast<uint32_t>(u.job()));
	}
}
CIV3_ADAPTER(units_set_animations, civ3::engine::units_set_animations);

// ------------------------------------------------------------------ a unit type's art's INI

namespace {
using civ3::Bytes;
using civ3::gaddr;

void append_dword(rc::Cpu& c, const DwordList& list, civ3::Word value, uint32_t depth = 0) {
	civ3::direct_at<civ3::int_vector::push_dword>(c, depth, list, value);
}

gaddr<char> resolve(rc::Cpu& c, civ3::gaddr<const char> name, uint32_t depth) {
	return civ3::direct_at<civ3::paths::scenario_resolve>(c, depth, civ3::the_scenario(c), name, true);
}

// Free a block below the frame the caller keeps.
void free_at(rc::Cpu& c, civ3::gaddr<void> block, uint32_t depth) {
	civ3::direct_at<civ3::crt::operator_delete>(c, depth, block);
}

// A copy of the string on the heap (operator new's of its length).
gaddr<int8_t> copy_of(rc::Cpu& c, Bytes text, uint32_t depth) {
	const uint32_t n = static_cast<uint32_t>(text.str().size()) + 1;
	const Bytes copy(c, civ3::direct_at<civ3::crt::operator_new>(c, depth, n));
	copy.strcpy(text);
	return copy.ptr<int8_t>();
}

} // namespace

// load_flc(path, flags) (0x00404710): an FLC made and opened (its player's
// cache where `flags` is -1), then the art's FLC of the next kind, its loaded
// FLC and the kind's frames (its header's frames_per_direction), and its
// palette the FLC's own; 0. Where the open fails, the FLC deleted, the kind
// without an FLC (none, and no second one), the debugger told, and 0x16.
uint32_t civ3::engine::unit_type_art_load_flc(rc::Cpu& c, UnitTypeArt art, gaddr<const char> path, uint32_t flags) {
	const Flc block = Flc(c, direct<crt::operator_new>(c, sizeof(FlcLayout)).as<Flc>());
	const Flc flc = block ? direct<flc_construct>(c, block) : block;
	if (direct<flc_open>(c, flc, path, flc.load_flags(), Palette::none(c), flags == 0xffffffffu ? 1u : 0u)) {
		flc.delete_with(c, 1);
		append_dword(c, art.flcs(), 0);
		append_dword(c, art.flcs2(), 0);
		platform::process::debug_output(c, civ3::host_text(c, path));
		platform::process::debug_output(c, civ3::host_text(c, ::source_literals::str_animation_not_found.ptr()));
		return 0x16;
	}
	append_dword(c, art.flcs(), flc);
	append_dword(c, art.loaded(), flc);
	append_dword(c, art.frame_counts(), flc.header()->frames_per_direction());
	art.palette() = flc.own_palette().get();
	return 0;
}
CIV3_ADAPTER(unit_type_art_load_flc, civ3::engine::unit_type_art_load_flc);

// The art's extent (0x00405830): the largest trimmed width and height and
// width and height of its kinds' FLCs' frames, kept where they are larger
// (its 0x18, 0x1c, 0x10 and 0x14). 0.
uint32_t civ3::engine::unit_type_art_finish(rc::Cpu&, const civ3::UnitTypeArt art) {
	const Array<Ptr<Flc>, 0> table = art.flcs().items<gaddr<Flc>>();
	const auto most = [](civ3::Field<int32_t> to, int32_t v) {
		if (v > to) to = v;
	};
	for (uint32_t k = 0; k < 19; ++k) {
		const Flc flc = *table[k];
		if (!flc) continue;
		const Sprite sprite = flc.player().sprite();
		most(art.trimmed_width(), sprite.trimmed_width());
		most(art.trimmed_height(), sprite.trimmed_height());
		most(art.width(), sprite.width());
		most(art.height(), sprite.height());
	}
	return 0;
}
CIV3_ADAPTER(unit_type_art_finish, civ3::engine::unit_type_art_finish);

// read_ini(path, flags) (0x00404ab0, its vtable's slot 8): the art of a
// unit type's INI, read through an INI file of the original's frame: its
// path (as the scenario resolves it), its Speed's speeds, its VERSION, its
// PALETTE (a file of the INI's folder), its ShowLaunch, ShowDrop and
// ShowAttackAnimOnce; then each kind's FLC (a file of the INI's folder): none
// for a kind that names none, the one loaded for an earlier kind of the same
// name (with its second one where the version is 0), or one loaded now; each
// kind's frame's seconds (the FLC's milliseconds a frame, by 0.001, or 0
// without its FLC); and each kind's sound: none, an AMB's path kept for the
// animation's load (animation_load_sounds), or a WAV loaded and added to the
// sound mixer. Then its extent. 0.
uint32_t civ3::engine::unit_type_art_read_ini(rc::Cpu& c, UnitTypeArt art, gaddr<const char> path, uint32_t flags) {
	constexpr uint32_t depth = 0x614;
	civ3::storage_t<IniFile> file_storage{};
	const IniFile file = civ3::local_view<IniFile>(file_storage);
	char folder_storage[0x400]{}, value_storage[100]{};
	const Bytes folder = bytes_of(local_view<char[0x400]>(folder_storage));
	const Bytes value = bytes_of(local_view<char[100]>(value_storage));
	civ3::storage_t<float> seconds_storage{};
	const Local<float> seconds = civ3::local_view<float>(seconds_storage);
	civ3::storage_t<DwordList> names_storage{};
	const DwordList names = civ3::local_view<DwordList>(names_storage);
	const civ3::gaddr<char> resolved = resolve(c, path, depth);
	folder.strcpy(Bytes(c, path));
	Bytes end = folder;
	const size_t slash = folder.str().rfind('\\');
	if (slash != std::string_view::npos) {
		end = folder + static_cast<uint32_t>(slash + 1);
		end.at<uint8_t>(0) = 0;
	}
	direct_at<ini_file::construct>(c, depth, file, resolved);
	art.path().set(copy_of(c, Bytes(c, resolved), depth));
	const auto section = [&](gaddr<const char> name) { direct_at<ini_file::set_section>(c, depth, file, name); };
	const auto number = [&](gaddr<const char> key, Field<int32_t> out, int32_t fallback) {
		direct_at<ini_file::read_int>(c, depth, file, key, out.ptr(), fallback);
	};
	const auto text = [&](gaddr<const char> key) {
		direct_at<ini_file::read_string>(c, depth, file, key, value.ptr<char>(), ::civ3::source_literals::str_none.ptr());
	};
	section(::source_literals::str_ini_speed.ptr());
	number(::source_literals::str_ini_normal_speed.ptr(), art.normal_speed(), 100);
	number(::source_literals::str_ini_fast_speed.ptr(), art.fast_speed(), 150);
	section(::source_literals::str_ini_version_section.ptr());
	number(::source_literals::str_ini_version.ptr(), art.version(), 0);
	section(::source_literals::str_ini_palette_section.ptr());
	text(::source_literals::str_ini_palette.ptr());
	const Bytes palette_path = civ3::bytes_of(art.palette_path());
	if (!value.at<uint8_t>(0)) {
		palette_path.strcpy(value);
	} else {
		end.strcpy(value);
		palette_path.strcpy(Bytes(c, resolve(c, folder.ptr<const char>(), depth)));
	}
	section(::source_literals::str_ini_animations.ptr());
	number(::source_literals::str_ini_show_launch.ptr(), art.show_launch(), 1);
	number(::source_literals::str_ini_show_drop.ptr(), art.show_drop(), 1);
	number(::source_literals::str_ini_show_attack_once.ptr(), art.show_attack_once(), 0);
	empty_list(names, CIV3_VTABLE(unit_art_names_vtable));
	const auto kind_name = [&c](uint32_t k) { return image_strings::animation_kind_names(c)[k].get(); };
	for (uint32_t k = 0; k < 19; ++k) {
		text(kind_name(k));
		end.strcpy(value);
		if (!value.at<uint8_t>(0)) {
			append_dword(c, art.flcs(), 0, depth);
			append_dword(c, art.flcs2(), 0, depth);
			append_dword(c, art.frame_counts(), 1, depth);
			continue;
		}
		uint32_t i = 0;
		while (i < names.count() && Bytes(c, names.items<gaddr<char>>()[i].get()).str() != folder.str()) ++i;
		if (i < names.count()) {
			const gaddr<Flc> flc = art.loaded().items<gaddr<Flc>>()[i].get();
			append_dword(c, art.flcs(), flc, depth);
			append_dword(c, art.flcs2(),
			             art.version() == 0 ? civ3::Word(art.loaded2().items<gaddr<Flc>>()[i].get()) : civ3::Word(0u), depth);
			append_dword(c, art.frame_counts(), art.loaded().items<gaddr<Flc>>()[i]->header()->frames_per_direction(), depth);
			continue;
		}
		const civ3::gaddr<char> animation_path = resolve(c, folder.ptr<const char>(), depth);
		if (direct_at<unit_type_art_load_flc>(c, depth, art, animation_path.as<const char>(), flags) == 0)
			append_dword(c, names, copy_of(c, folder, depth), depth);
		else
			append_dword(c, art.frame_counts(), 1, depth);
	}
	for (uint32_t i = 0; i < names.count(); ++i)
		if (const gaddr<char> name = names.items<gaddr<char>>()[i].get()) free_at(c, name, depth);
	section(::source_literals::str_ini_timing.ptr());
	for (uint32_t k = 0; k < 19; ++k) {
		direct_at<ini_file::read_float>(c, depth, file, kind_name(k), seconds.ptr(), 0x3f000000);
		const civ3::gaddr<civ3::Word> table = art.flcs().array().get();
		const Flc flc = table ? *art.flcs().items<gaddr<Flc>>()[k] : Flc::none(c);
		if (!flc) {
			append_dword(c, art.frame_lengths(), 0, depth);
			continue;
		}
		uint32_t ms = 0;
		if (flc.data().get()) {
			const FlcHeader header = *flc.header();
			const uint32_t frames = header.frames_per_direction();
			if (!frames) civ3::divide_error(c, "unit_type_art_read_ini");
			ms = header.direction_ms() / frames;
		}
		const float length =
		    static_cast<float>(static_cast<double>(ms) * static_cast<double>(::source_literals::float_0_001.get()));
		append_dword(c, art.frame_lengths(), std::bit_cast<uint32_t>(length), depth);
	}
	section(::source_literals::str_ini_sound_effects.ptr());
	for (uint32_t k = 0; k < 19; ++k) {
		text(kind_name(k));
		end.strcpy(value);
		if (!value.at<uint8_t>(0)) {
			append_dword(c, art.sounds(), 0, depth);
			continue;
		}
		if (value.str().find(::source_literals::str_amb.get()) != std::string_view::npos) {
			if (art.sound_paths()[k].get()) {
				free_at(c, art.sound_paths()[k].get(), depth);
				art.sound_paths()[k] = nullptr;
			}
			const civ3::gaddr<char> sound_path = resolve(c, folder.ptr<const char>(), depth);
			art.sound_paths()[k].set(copy_of(c, Bytes(c, sound_path), depth));
			append_dword(c, art.sounds(), 0, depth);
			continue;
		}
		const SoundProxy block = SoundProxy(c, direct_at<crt::operator_new>(c, depth, sizeof(SoundProxyLayout)).as<SoundProxy>());
		const SoundProxy sound = block ? direct_at<sound_wave_construct>(c, depth, block) : block;
		if (sound) {
			const civ3::gaddr<char> sound_path = resolve(c, folder.ptr<const char>(), depth);
			if (sound.open_wave_file_at(c, depth, sound_path.as<const char>(), 0) == 0) {
				direct_at<sound_mixer_add>(c, depth, the_sound_wave_manager(c), 1, sound);
				append_dword(c, art.sounds(), sound, depth);
				continue;
			}
			sound.delete_sound_at(c, depth, 1);
		}
		append_dword(c, art.sounds(), 0, depth);
	}
	direct_at<unit_type_art_finish>(c, depth, art);
	if (const civ3::gaddr<civ3::Word> array = names.array().get()) free_at(c, array, depth);
	direct_at<ini_file::destruct>(c, depth, file);
	return 0;
}
CIV3_ADAPTER(unit_type_art_read_ini, civ3::engine::unit_type_art_read_ini);
