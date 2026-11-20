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
#include "civ3/override.h"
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
	info.unknown_10() = 0;
	info.unknown_14() = 0;
	info.unknown_18() = 0;
	info.unknown_1c() = 0;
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
CIV3_RECOMPILED(unit_animation_path);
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
	const double seconds = rc::ldf32(c.mem, c.esp + 4);
	rc::fcom(c, seconds, rc::ldf32(c.mem, civ3::globals::float_half));
	const uint32_t step_at = units.addr + offsetof(civ3::UnitArtLayout, step);
	rc::wr32(c.mem, step_at, (c.fpu.sw & 0x4100) ? A(0) : rc::rd32(c.mem, units.addr + offsetof(civ3::UnitArtLayout, default_step)));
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
	const uint32_t vector = A(3);
	for (uint32_t k = 0;; ++k) {
		const uint32_t first = rc::rd32(c.mem, vector + 4);
		if (!first || k >= (rc::rd32(c.mem, vector + 8) - first) >> 2) break;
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
CIV3_RECOMPILED(animator_run);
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
