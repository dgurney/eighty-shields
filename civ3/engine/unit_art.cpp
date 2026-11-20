// A unit type's art's making and end (civ3/include/civ3/engine/animation.h),
// its lists' deleting destructors, and the units' art (globals::unit_art,
// civ3/include/civ3/engine/unit_art.h): its making and its end at the exit.
#include "civ3/crt/runtime.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/replay.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(animation_info_base_construct);
CIV3_HAND_WRITTEN(animation_info_construct);
CIV3_HAND_WRITTEN(animation_info_destruct);
CIV3_HAND_WRITTEN(unit_type_art_destruct);
CIV3_HAND_WRITTEN(unit_art_destruct);
CIV3_HAND_WRITTEN(unit_art_release_lists);
CIV3_HAND_WRITTEN(unit_art_free_shades);
CIV3_HAND_WRITTEN(sound_mixer_remove);
CIV3_HAND_WRITTEN(palette_destruct);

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
