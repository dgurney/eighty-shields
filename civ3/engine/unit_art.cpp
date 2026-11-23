// A unit type's art's making and end (civ3/include/civ3/engine/animation.h),
// its lists' deleting destructors, and the units' art (globals::unit_art,
// civ3/include/civ3/engine/unit_art.h): its making and its end at the exit.
#include "civ3/crt/runtime.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "platform/process.h"
#include "civ3/ui/animator.h"

#include <bit>
#include <cstring>

CIV3_HAND_WRITTEN(animation_info_base_construct);
CIV3_HAND_WRITTEN(animation_info_construct);
CIV3_HAND_WRITTEN(animation_info_destruct);
CIV3_HAND_WRITTEN(unit_type_art_destruct);
CIV3_HAND_WRITTEN(unit_art_destruct);
CIV3_HAND_WRITTEN(unit_art_release_lists);
CIV3_HAND_WRITTEN(unit_art_free_shades);
CIV3_HAND_WRITTEN(sound_mixer_remove);
CIV3_HAND_WRITTEN(palette_destruct);
CIV3_HAND_WRITTEN(animation_sounds_release);

namespace {
namespace g = civ3::globals;
using civ3::DwordList;
using civ3::UnitTypeArt;

void wr(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, at, v); }

void free_block(rc::Cpu& c, uint32_t block) {
	civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(block));
}

uint32_t delete_if(rc::Cpu& c, uint32_t self, uint32_t flags) {
	if (flags & 1) free_block(c, self);
	return self;
}

// An empty list of the art's: its vtable, no array.
void empty_list(const DwordList& list, uint32_t vtable) {
	list.vtable() = vtable;
	list.array() = nullptr;
	list.capacity() = 0;
	list.count() = 0;
}

// A list's destructor, inlined: its vtable, its array freed and none.
void end_list(rc::Cpu& c, const DwordList& list, uint32_t vtable) {
	list.vtable() = vtable;
	if (const uint32_t array = list.array().get()) free_block(c, array);
	list.array() = nullptr;
}

} // namespace

// The animations' info's constructor (0x00405c10): its base's, its vtable,
// no path or palette, its 0xc -1 and the rest 0.
CIV3_THISCALL(animation_info_construct, 0) {
	const civ3::AnimationInfo info(c, c.ecx);
	civ3::call_method(c, civ3_animation_info_base_construct, info.addr);
	info.vtable() = g::animation_info_vtable;
	info.width() = 0;
	info.height() = 0;
	info.trimmed_width() = 0;
	info.trimmed_height() = 0;
	info.unknown_20() = 0;
	info.unknown_24() = 0;
	info.path() = nullptr;
	info.palette() = 0;
	info.unknown_0c() = -1;
	return info.addr;
}

// A unit type's art's constructor (0x00404360): its info's, its lists empty,
// no sounds' paths, its INI's flags as unread (ShowLaunch and ShowDrop 1).
// It leaves ecx and edx 0.
CIV3_THISCALL(unit_type_art_construct, 0) {
	const UnitTypeArt art(c, c.ecx);
	civ3::call_method(c, civ3_animation_info_construct, art.addr);
	empty_list(art.flcs(), g::unit_art_flcs_vtable);
	empty_list(art.flcs2(), g::unit_art_flcs_vtable);
	empty_list(art.loaded(), g::unit_art_flcs_vtable);
	empty_list(art.loaded2(), g::unit_art_flcs_vtable);
	empty_list(art.sounds(), g::unit_art_sounds_vtable);
	empty_list(art.frame_lengths(), g::unit_art_lengths_vtable);
	empty_list(art.frame_counts(), g::unit_art_counts_vtable);
	art.vtable() = g::unit_type_art_vtable;
	for (uint32_t k = 0; k < 19; ++k) art.sound_paths()[k] = nullptr;
	for (uint32_t k = 0; k < 6; ++k) art.unknown_1f4()[k] = 0;
	art.show_launch() = 1;
	art.show_drop() = 1;
	art.users() = 0;
	art.release_countdown() = 0;
	art.show_attack_once() = 0;
	c.ecx = 0;
	c.edx = 0;
	return art.addr;
}

// Its reset before its INI is read (0x004046c0): no users, no countdown and
// the INI's flags as unread. 0.
CIV3_THISCALL(unit_type_art_reset, 0) {
	const UnitTypeArt art(c, c.ecx);
	for (uint32_t k = 0; k < 6; ++k) art.unknown_1f4()[k] = 0;
	art.users() = 0;
	art.release_countdown() = 0;
	art.show_attack_once() = 0;
	art.show_launch() = 1;
	art.show_drop() = 1;
	return 0;
}

// Its destructor (0x004044b0): the FLCs it loaded deleted (their second ones
// too where its version is 0), its sounds' paths freed, its sounds taken out
// of the mixer (the null ones too) and deleted, then its lists ended, last
// to first, and its info's.
CIV3_THISCALL(unit_type_art_destruct, 0) {
	const UnitTypeArt art(c, c.ecx);
	art.vtable() = g::unit_type_art_vtable;
	for (uint32_t k = 0; k < art.loaded().count(); ++k) {
		if (const uint32_t flc = art.loaded().array()[k].get()) civ3::call_virtual(c, flc, 0, {1});
		if (art.version() != 0) continue;
		if (const uint32_t flc = art.loaded2().array()[k].get()) civ3::call_virtual(c, flc, 0, {1});
	}
	for (uint32_t k = 0; k < 19; ++k) {
		if (!art.sound_paths()[k]) continue;
		free_block(c, art.sound_paths()[k].get());
		art.sound_paths()[k] = nullptr;
	}
	for (uint32_t k = 0; k < art.sounds().count(); ++k) {
		civ3::call_method(c, civ3_sound_mixer_remove, g::sound_wave_manager, {art.sounds().array()[k].get()});
		if (const uint32_t sound = art.sounds().array()[k].get()) civ3::call_virtual(c, sound, 0, {1});
		art.sounds().array()[k] = 0;
	}
	if (const uint32_t array = art.sounds().array().get()) free_block(c, array);
	art.sounds().array() = nullptr;
	art.sounds().capacity() = 0;
	art.sounds().count() = 0;
	end_list(c, art.frame_counts(), g::unit_art_counts_vtable);
	end_list(c, art.frame_lengths(), g::unit_art_lengths_vtable);
	end_list(c, art.sounds(), g::unit_art_sounds_vtable);
	end_list(c, art.loaded2(), g::unit_art_flcs_vtable);
	end_list(c, art.loaded(), g::unit_art_flcs_vtable);
	end_list(c, art.flcs2(), g::unit_art_flcs_vtable);
	end_list(c, art.flcs(), g::unit_art_flcs_vtable);
	return civ3::call_method(c, civ3_animation_info_destruct, art.addr);
}

CIV3_THISCALL(unit_type_art_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_unit_type_art_destruct, self);
	return delete_if(c, self, A(0));
}

// The deleting destructors of the art's lists (of the FLCs, the sounds, the
// frames' lengths and counts) and of the INI reader's list of the FLCs'
// names: the vtable, the array freed, then the block where the flags ask.
namespace {
uint32_t delete_list(rc::Cpu& c, uint32_t vtable, uint32_t flags) {
	const DwordList list(c, c.ecx);
	end_list(c, list, vtable);
	return delete_if(c, list.addr, flags);
}
} // namespace
CIV3_THISCALL(unit_art_flcs_delete, 1) { return delete_list(c, g::unit_art_flcs_vtable, A(0)); }
CIV3_THISCALL(unit_art_sounds_delete, 1) { return delete_list(c, g::unit_art_sounds_vtable, A(0)); }
CIV3_THISCALL(unit_art_lengths_delete, 1) { return delete_list(c, g::unit_art_lengths_vtable, A(0)); }
CIV3_THISCALL(unit_art_counts_delete, 1) { return delete_list(c, g::unit_art_counts_vtable, A(0)); }
CIV3_THISCALL(unit_art_names_delete, 1) { return delete_list(c, g::unit_art_names_vtable, A(0)); }

namespace {

// A std::list's head node, made with operator new: its own next and
// previous.
uint32_t make_head(rc::Cpu& c) {
	const uint32_t head = civ3::direct<civ3::crt::operator_new>(c, sizeof(civ3::ListNodeLayout)).addr;
	const civ3::ListNode node(c, head);
	node.next() = head;
	node.prev() = head;
	return head;
}

// A node of a list unlinked and freed (ptr_list_erase's), its size one less.
void erase(rc::Cpu& c, uint32_t node, civ3::Field<uint32_t> size) {
	const civ3::ListNode n(c, node);
	civ3::ListNode(c, n.prev()).next() = n.next().get();
	civ3::ListNode(c, n.next()).prev() = n.prev().get();
	free_block(c, node);
	size -= 1;
}

void erase_all(rc::Cpu& c, uint32_t head, civ3::Field<uint32_t> size) {
	for (uint32_t node = civ3::ListNode(c, head).next(); node != head;) {
		const uint32_t next = civ3::ListNode(c, node).next();
		erase(c, node, size);
		node = next;
	}
}

} // namespace

// The units' art's constructor (0x00405d40): its two lists, each a head made
// with operator new, and its vtable. Each list's allocator, an empty class's
// byte that nothing reads, is 0 (the original copies bytes of its frame that
// nothing sets, 0x00405d58 and 0x00405d85).
CIV3_THISCALL(unit_art_construct, 0) {
	const civ3::UnitArt art(c, c.ecx);
	art.released_allocator() = 0;
	civ3::dead_stack_copied(c, art.released_allocator().addr, 1);
	art.released().set(make_head(c));
	art.released_count() = 0;
	art.loaded_allocator() = 0;
	civ3::dead_stack_copied(c, art.loaded_allocator().addr, 1);
	art.loaded().set(make_head(c));
	art.loaded_count() = 0;
	art.vtable() = g::unit_art_vtable;
	return art.addr;
}

// Its destructor (0x00405df0): the arts it loaded deleted and both lists
// emptied, its palettes ended, the palettes' and sheets' lists released and
// the dimmed colour tables freed, then each list's head freed.
CIV3_THISCALL(unit_art_destruct, 0) {
	const civ3::UnitArt art(c, c.ecx);
	art.vtable() = g::unit_art_vtable;
	const uint32_t loaded = art.loaded().get();
	for (uint32_t node = civ3::ListNode(c, loaded).next(); node != loaded; node = civ3::ListNode(c, node).next())
		if (const uint32_t held = civ3::ListNode(c, node).value()) civ3::call_virtual(c, held, 0, {1});
	erase_all(c, loaded, art.loaded_count());
	erase_all(c, art.released().get(), art.released_count());
	for (uint32_t k = 0; k < 32; ++k) {
		const uint32_t palette = art.palettes()[k].get();
		if (!palette) continue;
		civ3::call_method(c, civ3_palette_destruct, palette);
		free_block(c, palette);
	}
	civ3::call(c, civ3_unit_art_release_lists);
	civ3::call(c, civ3_unit_art_free_shades);
	const auto end_list_of = [&](civ3::Ptr<civ3::ListNode> head, civ3::Field<uint32_t> size) {
		erase_all(c, head.get(), size);
		free_block(c, head.get());
		head = nullptr;
		size = 0;
	};
	end_list_of(art.loaded(), art.loaded_count());
	end_list_of(art.released(), art.released_count());
	return c.eax;
}

CIV3_THISCALL(unit_art_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_unit_art_destruct, self);
	return delete_if(c, self, A(0));
}

// Its static initialiser's atexit destructor (0x00405d30).
CIV3_CDECL(unit_art_destroy) { return civ3::call_method(c, civ3_unit_art_destruct, g::unit_art); }

// The palettes' and the sheets' lists released (0x004039b0): each palette
// ended and freed, each sheet deleted (its slot 0), then each list deleted
// (its slot 0) and none. 0.
CIV3_CDECL(unit_art_release_lists) {
	if (const DwordList palettes{c, rc::rd32(c.mem, g::unit_art_palettes)}) {
		for (uint32_t k = 0; k < palettes.count(); ++k) {
			const uint32_t palette = palettes.array()[k].get();
			if (!palette) continue;
			civ3::call_method(c, civ3_palette_destruct, palette);
			free_block(c, palette);
		}
		civ3::call_virtual(c, palettes.addr, 0, {1});
		wr(c, g::unit_art_palettes, 0);
	}
	if (const DwordList sheets{c, rc::rd32(c.mem, g::unit_art_sheets)}) {
		for (uint32_t k = 0; k < sheets.count(); ++k)
			if (const uint32_t sheet = sheets.array()[k].get()) civ3::call_virtual(c, sheet, 0, {1});
		civ3::call_virtual(c, sheets.addr, 0, {1});
		wr(c, g::unit_art_sheets, 0);
	}
	return 0;
}

// The dimmed colour tables' block freed (0x00404330), its pointer left. 0.
CIV3_CDECL(unit_art_free_shades) {
	if (const uint32_t shades = rc::rd32(c.mem, g::resource_shade)) free_block(c, shades);
	return 0;
}

// ------------------------------------------------------------------ an animation's art

namespace {

// A node of `value` put at the end of a list (ptr_list_insert before the
// head, inlined), its size one more.
void push_back(rc::Cpu& c, uint32_t head, civ3::Field<uint32_t> size, uint32_t value) {
	const civ3::ListNode h(c, head);
	const uint32_t last = h.prev();
	const uint32_t node = civ3::direct<civ3::crt::operator_new>(c, sizeof(civ3::ListNodeLayout)).addr;
	const civ3::ListNode n(c, node);
	n.next() = head;
	n.prev() = last ? last : node;
	h.prev() = node;
	civ3::ListNode(c, n.prev()).next() = node;
	if (node + 8) n.value() = value;
	size += 1;
}

// An animation's hold on its art let go: where it was the art's last user,
// the art goes to the released list, freed after ten refreshes; its sounds
// are released and it holds no art.
void let_go(rc::Cpu& c, civ3::UnitArt units, civ3::Animation a) {
	if (!a.holds_art()) return;
	const UnitTypeArt art(c, a.info().get());
	art.users() -= 1;
	if (art.users() == 0) {
		push_back(c, units.released().get(), units.released_count(), art.addr);
		art.release_countdown() = 10;
	}
	civ3::call_method(c, civ3_animation_sounds_release, a.addr);
	a.holds_art() = 0;
}

} // namespace

CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(unit_type_art_has);
CIV3_HAND_WRITTEN(unit_art_load_animation);
CIV3_HAND_WRITTEN(unit_set_worker_animation);
CIV3_HAND_WRITTEN(unit_animation_path);
CIV3_HAND_WRITTEN(animation_set_race);
CIV3_HAND_WRITTEN(animation_set_info);
CIV3_HAND_WRITTEN(animation_load_sounds);
CIV3_HAND_WRITTEN(unit_type_art_construct);
CIV3_HAND_WRITTEN(unit_type_art_reset);

// unit_animation_release(animation) (0x00406200): its hold on its art let go.
CIV3_THISCALL(unit_animation_release, 1) {
	let_go(c, civ3::UnitArt(c, c.ecx), civ3::Animation(c, A(0)));
	return c.eax;
}

// The refresh (0x00406120): each released art's countdown one less, and an
// art whose countdown ends deleted (its slot 0) and taken out of the loaded
// list, and out of the released one.
CIV3_THISCALL(unit_art_refresh, 0) {
	const civ3::UnitArt units(c, c.ecx);
	for (uint32_t node = civ3::ListNode(c, units.released().get()).next(); node != units.released().get();) {
		const UnitTypeArt art(c, civ3::ListNode(c, node).value());
		art.release_countdown() -= 1;
		if (art.release_countdown() != 0) {
			node = civ3::ListNode(c, node).next();
			continue;
		}
		const uint32_t loaded = units.loaded().get();
		for (uint32_t at = civ3::ListNode(c, loaded).next(); at != loaded; at = civ3::ListNode(c, at).next()) {
			if (civ3::ListNode(c, at).value() != art.addr) continue;
			if (const uint32_t held = civ3::ListNode(c, at).value()) civ3::call_virtual(c, held, 0, {1});
			erase(c, at, units.loaded_count());
			break;
		}
		const uint32_t next = civ3::ListNode(c, node).next();
		erase(c, node, units.released_count());
		node = next;
	}
	return c.eax;
}

// unit_art_load_animation(path, animation, player, flags, unused, sounds)
// (0x004062a0): the animation's old art let go; the unit type's art of the
// INI at `path` (as the scenario resolves it), the loaded one of that path
// (out of the released list, where it was, with its countdown ended) or one
// made and read now (none where its read fails), one user more; then the
// animation's flags, its owner's race and its art, which it holds, and,
// where asked, its kinds' sounds.
CIV3_THISCALL(unit_art_load_animation, 6) {
	const civ3::UnitArt units(c, c.ecx);
	const uint32_t path = A(0), flags = A(3);
	const civ3::Animation a(c, A(1));
	const int32_t player = static_cast<int32_t>(A(2));
	const bool sounds = static_cast<uint8_t>(A(5)) != 0;
	let_go(c, units, a);
	const uint32_t resolved =
	    civ3::direct<civ3::paths::scenario_resolve>(c, civ3::the_scenario(c), civ3::gaddr<const char>(path), true).addr;
	uint32_t art = 0;
	bool found = false;
	const uint32_t loaded = units.loaded().get();
	for (uint32_t node = civ3::ListNode(c, loaded).next(); node != loaded; node = civ3::ListNode(c, node).next()) {
		const uint32_t name = civ3::call_virtual(c, civ3::ListNode(c, node).value(), 0x18);
		if (std::strcmp(civ3::ptr(c, name), civ3::ptr(c, resolved)) != 0) continue;
		const UnitTypeArt held(c, civ3::ListNode(c, node).value());
		if (held.release_countdown() > 0) {
			const uint32_t released = units.released().get();
			for (uint32_t at = civ3::ListNode(c, released).next(); at != released;) {
				const uint32_t next = civ3::ListNode(c, at).next();
				if (civ3::ListNode(c, at).value() == held.addr) erase(c, at, units.released_count());
				at = next;
			}
			held.release_countdown() = 0;
		}
		held.users() += 1;
		art = held.addr;
		found = true;
		break;
	}
	if (!found) {
		const uint32_t block = civ3::direct<civ3::crt::operator_new>(c, sizeof(civ3::UnitTypeArtLayout)).addr;
		art = block ? civ3::call_method(c, civ3_unit_type_art_construct, block) : 0;
		civ3::call_method(c, civ3_unit_type_art_reset, art);
		if (civ3::call_virtual(c, art, 8, {path, flags}) == 0) {
			push_back(c, units.loaded().get(), units.loaded_count(), art);
			UnitTypeArt(c, art).users() += 1;
		} else {
			if (art) civ3::call_virtual(c, art, 0, {1});
			art = 0;
		}
	}
	a.base_unknown_34() = static_cast<int32_t>(flags);
	civ3::call_method(c, civ3_animation_set_race, a.addr, {static_cast<uint32_t>(civ3::player(c, static_cast<uint32_t>(player)).race().get())});
	civ3::call_method(c, civ3_animation_set_info, a.addr, {art});
	a.holds_art() = 1;
	if (sounds) civ3::call_method(c, civ3_animation_load_sounds, a.addr);
	return c.eax;
}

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
CIV3_THISCALL(unit_set_worker_animation, 2) {
	const civ3::Unit u(c, A(0));
	const int32_t kind = worker_kind(A(1));
	const civ3::Animation a = u.animation();
	if (a.kind() == kind) return static_cast<uint32_t>(kind);
	if (u.unknown_24d()) {
		a.queued_kind() = kind;
		return static_cast<uint32_t>(kind);
	}
	a.kind() = kind;
	const int32_t frames = civ3::direct<civ3::animations::art_frame_count>(c, a.info().get(), kind);
	const int32_t r = static_cast<int32_t>(civ3::call(c, civ3_rand));
	if (frames == 0) civ3::divide_error(c, "unit_set_worker_animation");
	a.frame() = r % frames;
	a.queued_kind() = 0;
	return 0;
}

// unit_clear_worker_animation(unit) (0x004069c0): the idle kind queued.
CIV3_THISCALL(unit_clear_worker_animation, 1) {
	civ3::Unit(c, A(0)).animation().queued_kind() = civ3::Animation::idle;
	return c.eax;
}

// unit_refresh_art(unit) (0x00406b40): where the scenario gives the unit
// another animation's INI for its owner's era than its art's, the unit's hold
// on its art let go and the other loaded, with its sounds.
CIV3_THISCALL(unit_refresh_art, 1) {
	const civ3::UnitArt units(c, c.ecx);
	const civ3::Unit u(c, A(0));
	const int32_t owner = u.owner();
	const uint32_t path = civ3::globals::temp_str;
	if (!static_cast<uint8_t>(civ3::call_method(c, civ3_unit_animation_path, civ3::globals::scenario,
	                                            {u.addr, static_cast<uint32_t>(civ3::player(c, static_cast<uint32_t>(owner)).era().get()), path, static_cast<uint32_t>(owner)})))
		return c.eax;
	const civ3::Animation a = u.animation();
	const uint32_t art = a.info().get();
	const uint32_t resolved =
	    civ3::direct<civ3::paths::scenario_resolve>(c, civ3::the_scenario(c), civ3::gaddr<const char>(path), true).addr;
	const uint32_t name = civ3::call_virtual(c, art, 0x18);
	if (std::strcmp(civ3::ptr(c, name), civ3::ptr(c, resolved)) == 0) return 0;
	let_go(c, units, a);
	return civ3::call_method(c, civ3_unit_art_load_animation, units.addr,
	                         {path, a.addr, static_cast<uint32_t>(u.owner().get()), 0xffffffffu, 1, 1});
}

// animations_step(seconds, units, count, animations) (0x00405fc0): the step's
// seconds (the default step's for more than half a second, as the x87's
// compare leaves its condition codes), then the animator's marker, each unit
// of `units` with an id and its art held, an army's best defender where the
// unit is an army that is not dead (its id dropped where the list has no
// such unit holding its art) and each animation of the vector that holds its
// art, each stepped by its slot 4 (animation_update).
CIV3_THISCALL(animations_step, 4) {
	const civ3::UnitArt units(c, c.ecx);
	const double seconds = static_cast<double>(std::bit_cast<float>(A(0)));
	const double half = static_cast<double>(civ3::load<float>(c.mem, civ3::globals::float_half));
	const uint32_t step_at = units.addr + offsetof(civ3::UnitArtLayout, step);
	// fcom sets C0|C3 for <= or unordered (NaN), keeping A(0).
	rc::wr32(c.mem, step_at, !(seconds > half) ? A(0) : rc::rd32(c.mem, units.addr + offsetof(civ3::UnitArtLayout, default_step)));
	const auto step = [&] { return rc::rd32(c.mem, step_at); };
	civ3::call_virtual(c, civ3::the_animator(c).marker().addr, 4, {step()});
	const uint32_t list = A(1);
	const civ3::IdList ids = civ3::the_unit_list(c);
	for (int32_t i = 0; i < static_cast<int32_t>(A(2)); ++i) {
		const civ3::Unit u(c, rc::rd32(c.mem, list + 4 * static_cast<uint32_t>(i)));
		if (u.id() < 0) continue;
		if (u.animation().holds_art()) civ3::call_virtual(c, u.animation().addr, 4, {step()});
		if (!civ3::direct<civ3::units::has_ability>(c, u, int32_t{civ3::biq::UnitType::army})) continue;
		const civ3::Unit again(c, rc::rd32(c.mem, list + 4 * static_cast<uint32_t>(i)));
		const int32_t left = civ3::direct<civ3::units::max_hit_points>(c, again) - again.damage();
		if (left <= 0) continue;
		const civ3::Unit army(c, rc::rd32(c.mem, list + 4 * static_cast<uint32_t>(i)));
		const int32_t top = army.army_top_defender();
		if (top == -1 || top < 0 || top > ids.last()) continue;
		const civ3::Unit defender = civ3::find_unit(ids, top);
		if (defender.addr && defender.animation().holds_art()) civ3::call_virtual(c, defender.animation().addr, 4, {step()});
		else army.army_top_defender() = -1;
	}
	const civ3::biq::IntVector vector(c, A(3));
	for (uint32_t k = 0;; ++k) {
		const uint32_t first = vector.first().get();
		if (!first || k >= (vector.last().get() - first) >> 2) break;
		const civ3::Animation a(c, rc::rd32(c.mem, first + 4 * k));
		if (a.holds_art()) civ3::call_virtual(c, a.addr, 4, {step()});
	}
	return c.eax;
}

// The players' fortified units' animations (0x004f4ea0, at the turn's end):
// of the units of `player` but the screen's player's that are fortified and
// whose art has the fortify kind, those that play another play it from its
// last frame facing 3, or have it queued where their kind is held.
CIV3_CDECL(player_fortify_unit_animations) {
	const int32_t player = static_cast<int32_t>(A(0));
	const civ3::IdList ids = civ3::the_unit_list(c);
	for (int32_t id = 0; id <= ids.last(); ++id) {
		const civ3::Unit u = civ3::find_unit(ids, id);
		if (!u.addr) continue;
		const int32_t owner = u.owner();
		if (owner == static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::screen_player)) || owner != player) continue;
		if (u.state() != civ3::Unit::fortified) continue;
		const civ3::Animation a = u.animation();
		if (!static_cast<uint8_t>(civ3::call_method(c, civ3_unit_type_art_has, a.info().get(), {civ3::Animation::fortify})))
			continue;
		if (a.kind() == civ3::Animation::fortify) continue;
		if (u.unknown_24d()) {
			a.direction() = 3;
			a.queued_kind() = civ3::Animation::fortify;
			continue;
		}
		a.unknown_20() = 3;
		a.kind() = civ3::Animation::fortify;
		a.frame() = civ3::direct<civ3::animations::art_frame_count>(c, a.info().get(), int32_t{civ3::Animation::fortify}) - 1;
		a.queued_kind() = 0;
	}
	return c.eax;
}

// Their fortifications' ends (0x004f4f70, as the turn starts): of the same
// players' units, those that play the fortify kind play the idle one from
// its frame 1, no longer held at its last frame, or have it queued where
// their kind is held, in which case the animator runs once afterwards, as
// if animating.
CIV3_HAND_WRITTEN(animator_run);
CIV3_CDECL(player_reset_unit_animations) {
	const int32_t player = static_cast<int32_t>(A(0));
	const civ3::IdList ids = civ3::the_unit_list(c);
	bool queued = false;
	for (int32_t id = 0; id <= ids.last(); ++id) {
		const civ3::Unit u = civ3::find_unit(ids, id);
		if (!u.addr) continue;
		const int32_t owner = u.owner();
		if (owner == static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::screen_player)) || owner != player) continue;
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
	if (!queued) return c.eax;
	const civ3::Animator animator = civ3::the_animator(c);
	animator.animating() = 1;
	civ3::call_method(c, civ3_animator_run, animator.addr);
	animator.animating() = 0;
	return c.eax;
}

// The units' animations after a load (0x0058ff50): a fortified unit whose
// art has the fortify kind and that is in no army plays it from its last
// frame; another, with a job, of a type with the workers' AI strategy (bit
// 12), plays its job's (unit_set_worker_animation).
CIV3_CDECL(units_set_animations) {
	const civ3::IdList ids = civ3::the_unit_list(c);
	for (int32_t id = 0; id <= ids.last(); ++id) {
		const civ3::Unit u = civ3::find_unit(ids, id);
		if (!u.addr) continue;
		const civ3::Animation a = u.animation();
		if (u.state() == civ3::Unit::fortified &&
		    static_cast<uint8_t>(civ3::call_method(c, civ3_unit_type_art_has, a.info().get(), {civ3::Animation::fortify})) &&
		    !civ3::direct<civ3::units::containing_army>(c, u).addr) {
			a.kind() = civ3::Animation::fortify;
			a.frame() = civ3::direct<civ3::animations::art_frame_count>(c, a.info().get(), int32_t{civ3::Animation::fortify}) - 1;
			a.queued_kind() = 0;
			continue;
		}
		if (u.job() == -1) continue;
		if (!(civ3::the_scenario(c).unit_types()[static_cast<uint32_t>(u.type().get())].ai_strategies() >> 12 & 1)) continue;
		civ3::call_method(c, civ3_unit_set_worker_animation, civ3::globals::unit_art, {u.addr, static_cast<uint32_t>(u.job().get())});
	}
	return c.eax;
}

// ------------------------------------------------------------------ a unit type's art's INI

CIV3_HAND_WRITTEN(flc_construct);
CIV3_HAND_WRITTEN(flc_open);
CIV3_HAND_WRITTEN(dword_list_push);
CIV3_HAND_WRITTEN(sound_wave_construct);
CIV3_HAND_WRITTEN(sound_mixer_add);
CIV3_HAND_WRITTEN(ini_file_construct);
CIV3_HAND_WRITTEN(ini_file_destruct);
CIV3_HAND_WRITTEN(ini_file_set_section);
CIV3_HAND_WRITTEN(ini_file_read_int);
CIV3_HAND_WRITTEN(ini_file_read_float);
CIV3_HAND_WRITTEN(ini_file_read_string);
CIV3_HAND_WRITTEN(unit_type_art_load_flc);
CIV3_HAND_WRITTEN(unit_type_art_finish);

namespace {

void push(rc::Cpu& c, const DwordList& list, uint32_t value, uint32_t depth = 0) {
	civ3::method_at(c, depth, civ3_dword_list_push, list.addr, {value});
}

uint32_t resolve(rc::Cpu& c, uint32_t name, uint32_t depth) {
	return civ3::direct_at<civ3::paths::scenario_resolve>(c, depth, civ3::the_scenario(c), civ3::gaddr<const char>(name), true)
	    .addr;
}

// operator delete's of `block`, from `depth` below c.esp: under a frame the
// caller keeps.
void free_at(rc::Cpu& c, uint32_t block, uint32_t depth) {
	civ3::direct_at<civ3::crt::operator_delete>(c, depth, civ3::gaddr<void>(block));
}

// A copy of the string on the heap (operator new's of its length).
uint32_t copy_of(rc::Cpu& c, uint32_t text, uint32_t depth) {
	const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, text))) + 1;
	const uint32_t copy = civ3::direct_at<civ3::crt::operator_new>(c, depth, n).addr;
	civ3::guest_strcpy(c, copy, text);
	return copy;
}

} // namespace

// load_flc(path, flags) (0x00404710): an FLC made and opened (its player's
// cache where `flags` is -1), then the art's FLC of the next kind, its loaded
// FLC and the kind's frames (its header's frames_per_direction), and its
// palette the FLC's own; 0. Where the open fails, the FLC deleted, the kind
// without an FLC (none, and no second one), the debugger told, and 0x16.
CIV3_THISCALL(unit_type_art_load_flc, 2) {
	const UnitTypeArt art(c, c.ecx);
	const uint32_t path = A(0), flags = A(1);
	const uint32_t block = civ3::direct<civ3::crt::operator_new>(c, sizeof(civ3::FlcLayout)).addr;
	const civ3::Flc flc(c, block ? civ3::call_method(c, civ3_flc_construct, block) : 0);
	if (civ3::call_method(c, civ3_flc_open, flc.addr, {path, flc.load_flags(), 0, flags == 0xffffffffu ? 1u : 0u})) {
		civ3::call_virtual(c, flc.addr, 0, {1});
		push(c, art.flcs(), 0);
		push(c, art.flcs2(), 0);
		platform::process::debug_output(c, path);
		platform::process::debug_output(c, civ3::globals::str_animation_not_found);
		return 0x16;
	}
	push(c, art.flcs(), flc.addr);
	push(c, art.loaded(), flc.addr);
	push(c, art.frame_counts(), flc.header()->frames_per_direction());
	art.palette() = flc.own_palette().get();
	return 0;
}

// The art's extent (0x00405830): the largest trimmed width and height and
// width and height of its kinds' FLCs' frames, kept where they are larger
// (its 0x18, 0x1c, 0x10 and 0x14). 0.
CIV3_THISCALL(unit_type_art_finish, 0) {
	const UnitTypeArt art(c, c.ecx);
	const uint32_t table = art.flcs().array().get();
	const auto most = [](civ3::Field<int32_t> to, int32_t v) {
		if (v > to) to = v;
	};
	for (uint32_t k = 0; k < 19; ++k) {
		const uint32_t flc = rc::rd32(c.mem, table + 4 * k);
		if (!flc) continue;
		const civ3::Sprite sprite = civ3::Flc(c, flc).player().sprite();
		most(art.trimmed_width(), sprite.trimmed_width());
		most(art.trimmed_height(), sprite.trimmed_height());
		most(art.width(), sprite.width());
		most(art.height(), sprite.height());
	}
	return 0;
}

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
CIV3_THISCALL(unit_type_art_read_ini, 2) {
	constexpr uint32_t depth = 0x614;
	const UnitTypeArt art(c, c.ecx);
	const uint32_t path = A(0), flags = A(1), entry = c.esp;
	const uint32_t file = entry - 0x474, folder = entry - 0x574, value = entry - 0x5d8, seconds = entry - 0x5dc;
	const DwordList names(c, entry - 0x5f4);
	const uint32_t resolved = resolve(c, path, depth);
	civ3::guest_strcpy(c, folder, path);
	uint32_t end = folder;
	if (const char* slash = std::strrchr(civ3::ptr(c, folder), '\\')) {
		end = folder + static_cast<uint32_t>(slash - civ3::ptr(c, folder)) + 1;
		rc::wr8(c.mem, end, 0);
	}
	civ3::method_at(c, depth, civ3_ini_file_construct, file, {resolved});
	art.path().set(copy_of(c, resolved, depth));
	const auto section = [&](uint32_t name) { civ3::method_at(c, depth, civ3_ini_file_set_section, file, {name}); };
	const auto number = [&](uint32_t key, uint32_t out, uint32_t fallback) {
		civ3::method_at(c, depth, civ3_ini_file_read_int, file, {key, out, fallback});
	};
	const auto text = [&](uint32_t key) {
		civ3::method_at(c, depth, civ3_ini_file_read_string, file, {key, value, civ3::globals::str_none});
	};
	const auto field = [&](size_t offset) { return art.addr + static_cast<uint32_t>(offset); };
	section(civ3::globals::str_ini_speed);
	number(civ3::globals::str_ini_normal_speed, field(offsetof(civ3::UnitTypeArtLayout, normal_speed)), 100);
	number(civ3::globals::str_ini_fast_speed, field(offsetof(civ3::UnitTypeArtLayout, fast_speed)), 150);
	section(civ3::globals::str_ini_version_section);
	number(civ3::globals::str_ini_version, field(offsetof(civ3::UnitTypeArtLayout, version)), 0);
	section(civ3::globals::str_ini_palette_section);
	text(civ3::globals::str_ini_palette);
	if (!rc::rd8(c.mem, value)) {
		civ3::guest_strcpy(c, art.palette_path().addr, value);
	} else {
		civ3::guest_strcpy(c, end, value);
		civ3::guest_strcpy(c, art.palette_path().addr, resolve(c, folder, depth));
	}
	section(civ3::globals::str_ini_animations);
	number(civ3::globals::str_ini_show_launch, field(offsetof(civ3::UnitTypeArtLayout, show_launch)), 1);
	number(civ3::globals::str_ini_show_drop, field(offsetof(civ3::UnitTypeArtLayout, show_drop)), 1);
	number(civ3::globals::str_ini_show_attack_once, field(offsetof(civ3::UnitTypeArtLayout, show_attack_once)), 0);
	empty_list(names, g::unit_art_names_vtable);
	const auto kind_name = [&](uint32_t k) { return rc::rd32(c.mem, civ3::globals::animation_kind_names + 4 * k); };
	for (uint32_t k = 0; k < 19; ++k) {
		text(kind_name(k));
		civ3::guest_strcpy(c, end, value);
		if (!rc::rd8(c.mem, value)) {
			push(c, art.flcs(), 0, depth);
			push(c, art.flcs2(), 0, depth);
			push(c, art.frame_counts(), 1, depth);
			continue;
		}
		uint32_t i = 0;
		while (i < names.count() && std::strcmp(civ3::ptr(c, names.array()[i].get()), civ3::ptr(c, folder)) != 0) ++i;
		if (i < names.count()) {
			const uint32_t flc = art.loaded().array()[i].get();
			push(c, art.flcs(), flc, depth);
			push(c, art.flcs2(), art.version() == 0 ? art.loaded2().array()[i].get() : 0u, depth);
			push(c, art.frame_counts(), civ3::Flc(c, art.loaded().array()[i].get()).header()->frames_per_direction(), depth);
			continue;
		}
		if (civ3::method_at(c, depth, civ3_unit_type_art_load_flc, art.addr, {resolve(c, folder, depth), flags}) == 0)
			push(c, names, copy_of(c, folder, depth), depth);
		else
			push(c, art.frame_counts(), 1, depth);
	}
	for (uint32_t i = 0; i < names.count(); ++i)
		if (const uint32_t name = names.array()[i].get()) free_at(c, name, depth);
	section(civ3::globals::str_ini_timing);
	for (uint32_t k = 0; k < 19; ++k) {
		civ3::method_at(c, depth, civ3_ini_file_read_float, file, {kind_name(k), seconds, 0x3f000000});
		const uint32_t table = art.flcs().array().get();
		const uint32_t flc = table ? rc::rd32(c.mem, table + 4 * k) : 0;
		if (!flc) {
			push(c, art.frame_lengths(), 0, depth);
			continue;
		}
		uint32_t ms = 0;
		if (civ3::Flc(c, flc).data().get()) {
			const civ3::FlcHeader header = *civ3::Flc(c, flc).header();
			const uint32_t frames = header.frames_per_direction();
			if (!frames) civ3::divide_error(c, "unit_type_art_read_ini");
			ms = header.direction_ms() / frames;
		}
		const float length =
		    static_cast<float>(static_cast<double>(ms) * static_cast<double>(civ3::load<float>(c.mem, civ3::globals::float_0_001)));
		push(c, art.frame_lengths(), std::bit_cast<uint32_t>(length), depth);
	}
	section(civ3::globals::str_ini_sound_effects);
	for (uint32_t k = 0; k < 19; ++k) {
		text(kind_name(k));
		civ3::guest_strcpy(c, end, value);
		if (!rc::rd8(c.mem, value)) {
			push(c, art.sounds(), 0, depth);
			continue;
		}
		if (std::strstr(civ3::ptr(c, value), civ3::ptr(c, civ3::globals::str_amb))) {
			if (art.sound_paths()[k].get()) {
				free_at(c, art.sound_paths()[k].get(), depth);
				art.sound_paths()[k] = nullptr;
			}
			art.sound_paths()[k].set(copy_of(c, resolve(c, folder, depth), depth));
			push(c, art.sounds(), 0, depth);
			continue;
		}
		const uint32_t block = civ3::direct_at<civ3::crt::operator_new>(c, depth, 0x6c).addr;
		const uint32_t sound = block ? civ3::method_at(c, depth, civ3_sound_wave_construct, block) : 0;
		if (sound) {
			if (civ3::virtual_at(c, depth, sound, 0x90, {resolve(c, folder, depth), 0}) == 0) {
				civ3::method_at(c, depth, civ3_sound_mixer_add, g::sound_wave_manager, {1, sound});
				push(c, art.sounds(), sound, depth);
				continue;
			}
			civ3::virtual_at(c, depth, sound, 0, {1});
		}
		push(c, art.sounds(), 0, depth);
	}
	civ3::method_at(c, depth, civ3_unit_type_art_finish, art.addr);
	if (const uint32_t array = names.array().get()) civ3::direct_at<civ3::crt::operator_delete>(c, depth, civ3::gaddr<void>(array));
	civ3::method_at(c, depth, civ3_ini_file_destruct, file);
	return 0;
}
