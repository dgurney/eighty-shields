// The Civilopedia's entries of the scenario's resources, governments,
// buildings and unit types (civ3/include/civ3/ui/civilopedia.h has the
// entry). Each class has the same six methods, its vtable's slots:
//
// - delete (flags): its destructor, and the entry freed where flags' bit 0
//   says so; returns the entry.
// - destruct: its text's and description's paragraphs and their arrays
//   freed, and its "allows" list.
// - draw_page: its page drawn on the form. Its record found again; the bar
//   of its kind, its large picture and its name; its text and description
//   read from the texts' file where they are not yet; then its description,
//   where the page shows it and it has one, or what it requires (its tech
//   and what else its record names, each a link to that entry), its
//   record's figures, its text and what it allows, and a cover-up over each
//   part it has nothing of.
// - link_requirements: the entry put into the "allows" list of each entry
//   it requires, as far as those have one.
// - draw_large_icon (x, y): its large picture's file drawn on the form, or
//   where it names none, the record's own picture scaled up to 0x80.
// - draw_small_icon (x, y, window): a square of the class's colour on the
//   window, and the small picture's file on it, or the record's own picture
//   scaled to 0x20.
#pragma once

#include "civ3/native.h"
#include "civ3/ui/civilopedia.h"

namespace civ3::ui {

// A resource's (vtable 0x0066b01c): it requires its tech, shows its tile
// bonus, and lists what it allows by kind in the text, the buildings that
// are spaceship parts as one link to the spaceship's concept.
// The constructor (0x004ce710) takes the GOOD record's index: the kind is
// the record's (a luxury's 2, a strategic one's 3, else 1), the name and key
// its, cut to 0x3f bytes.
CivilopediaEntry civilopedia_good_construct(rc::Cpu& c, CivilopediaEntry self, int32_t record);
uint32_t civilopedia_good_delete(rc::Cpu& c, CivilopediaEntry self, int32_t flags);
void civilopedia_good_destruct(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_good_draw_page(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_good_link_requirements(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_good_draw_large_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y);
void civilopedia_good_draw_small_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window);

// A government's (vtable 0x0066af8c): it requires its tech, and shows what
// it allows as links in a row. Without picture files it shows its tech's
// pictures, and without a tech the concepts'.
uint32_t civilopedia_government_delete(rc::Cpu& c, CivilopediaEntry self, int32_t flags);
void civilopedia_government_destruct(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_government_draw_page(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_government_link_requirements(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_government_draw_large_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y);
void civilopedia_government_draw_small_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window);

// A building's (vtable 0x0066b034): it requires its tech, building,
// resources (up to the first of the two that is none) and government, and
// shows its government, cost, maintenance, culture and the tech that makes
// it obsolete.
// The constructor (0x004d04e0) takes the BLDG record's index: the kind is a
// great wonder's (0xa), a small wonder's (0xb) or an improvement's (5).
CivilopediaEntry civilopedia_building_construct(rc::Cpu& c, CivilopediaEntry self, int32_t record);
uint32_t civilopedia_building_delete(rc::Cpu& c, CivilopediaEntry self, int32_t flags);
void civilopedia_building_destruct(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_building_draw_page(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_building_link_requirements(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_building_draw_large_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y);
void civilopedia_building_draw_small_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window);

// A unit type's (vtable 0x0066afa4): it requires its tech and resources (up
// to the first of the three that is none), and shows its figures, its cost
// and the type it upgrades to: the first of its upgrades that the screen's
// player's civilization may build, or the barbarians' where it may not build
// this one.
uint32_t civilopedia_unit_delete(rc::Cpu& c, CivilopediaEntry self, int32_t flags);
void civilopedia_unit_destruct(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_unit_draw_page(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_unit_link_requirements(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_unit_draw_large_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y);
void civilopedia_unit_draw_small_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_construct, civilopedia_good_construct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_delete, civilopedia_good_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_destruct, civilopedia_good_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_draw_page, civilopedia_good_draw_page);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_link_requirements, civilopedia_good_link_requirements);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_draw_large_icon, civilopedia_good_draw_large_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_draw_small_icon, civilopedia_good_draw_small_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_delete, civilopedia_government_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_destruct, civilopedia_government_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_draw_page, civilopedia_government_draw_page);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_link_requirements, civilopedia_government_link_requirements);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_draw_large_icon, civilopedia_government_draw_large_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_draw_small_icon, civilopedia_government_draw_small_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_construct, civilopedia_building_construct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_delete, civilopedia_building_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_destruct, civilopedia_building_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_draw_page, civilopedia_building_draw_page);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_link_requirements, civilopedia_building_link_requirements);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_draw_large_icon, civilopedia_building_draw_large_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_draw_small_icon, civilopedia_building_draw_small_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_delete, civilopedia_unit_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_destruct, civilopedia_unit_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_draw_page, civilopedia_unit_draw_page);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_link_requirements, civilopedia_unit_link_requirements);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_draw_large_icon, civilopedia_unit_draw_large_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_draw_small_icon, civilopedia_unit_draw_small_icon);
