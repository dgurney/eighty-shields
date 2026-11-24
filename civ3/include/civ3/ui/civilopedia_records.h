// The Civilopedia's entries of the scenario's resources, governments,
// buildings, unit types, techs, terrains and worker jobs
// (civ3/include/civ3/ui/civilopedia.h has the entry). Each class has the
// same six methods, its vtable's slots (a terrain's has no link, and only a
// tech's a leave of its own):
//
// - delete (flags): its destructor, and the entry freed where flags' bit 0
//   says so; returns the entry.
// - destruct: its two texts' lines and their arrays freed, and its list of
//   what it allows.
// - page: its page drawn on the form. Its record found again; the bar of
//   its kind, its large picture and its name; its two texts read from the
//   texts' file where they are not yet; then its second text, where the
//   page shows it and it has one, or what it requires (its tech and what
//   else its record names, each a link to that entry), its record's
//   figures, its text and what it allows, and a cover-up over each part it
//   has nothing of.
// - link: the entry put into the list of what each entry it requires
//   allows, as far as those have one.
// - picture (x, y): its large picture's file drawn on the form, or where it
//   names none, the record's own picture scaled up to 0x80.
// - icon (x, y, window): a square of the class's colour on the window, and
//   the small picture's file on it, or the record's own picture scaled to
//   0x20.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/civilopedia.h"

namespace civ3 {

CIV3_GLOBAL(the_tech_tree, tech_tree, Form);
CIV3_GLOBAL(tech_icons, tech_icons, gaddr<Sprite>);
}

namespace civ3::ui {

// A resource's (vtable 0x0066b01c): it requires its tech, shows its tile
// bonus, and lists what it allows by kind in the text, the buildings that
// are spaceship parts as one link to the spaceship's concept.
// The constructor (0x004ce710) takes the GOOD record's index: the kind is
// the record's (a luxury's 2, a strategic one's 3, else 1), the name and key
// its, cut to 0x3f bytes.
CivilopediaEntry civilopedia_good_construct(rc::Cpu& c, CivilopediaEntry self, int32_t record);
CivilopediaEntry civilopedia_good_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags);
void civilopedia_good_destruct(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_good_page(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_good_link(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_good_picture(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y);
void civilopedia_good_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window);
// The Civilopedia's section of a resource (0x004c9820), which its links
// name: 2 for a luxury, 3 for a strategic one, else 1.
int32_t resource_pedia_section(rc::Cpu& c, int32_t good);

// A government's (vtable 0x0066af8c): it requires its tech, and shows what
// it allows as links in a row. Without picture files it shows its tech's
// pictures, and without a tech the concepts'.
CivilopediaEntry civilopedia_government_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags);
void civilopedia_government_destruct(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_government_page(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_government_link(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_government_picture(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y);
void civilopedia_government_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window);

// A building's (vtable 0x0066b034): it requires its tech, building,
// resources (up to the first of the two that is none) and government, and
// shows its government, cost, maintenance, culture and the tech that makes
// it obsolete.
// The constructor (0x004d04e0) takes the BLDG record's index: the kind is a
// great wonder's (0xa), a small wonder's (0xb) or an improvement's (5).
CivilopediaEntry civilopedia_building_construct(rc::Cpu& c, CivilopediaEntry self, int32_t record);
CivilopediaEntry civilopedia_building_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags);
void civilopedia_building_destruct(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_building_page(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_building_link(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_building_picture(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y);
void civilopedia_building_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window);

// A unit type's (vtable 0x0066afa4): it requires its tech and resources (up
// to the first of the three that is none), and shows its figures, its cost
// and the type it upgrades to: the first of its upgrades that the screen's
// player's civilization may build, or the barbarians' where it may not build
// this one.
CivilopediaEntry civilopedia_unit_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags);
void civilopedia_unit_destruct(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_unit_page(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_unit_link(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_unit_picture(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y);
void civilopedia_unit_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window);

// A tech's (vtable 0x0066afbc), made inline by the Civilopedia's reading. Its
// page shows the techs it requires, each a link in the box of as many; the
// techs it allows likewise (their names, each a link, where they are more
// than four); itself between them; and a row of links per run of a kind in
// the rest of what it allows, three rows of four at a time by the form's two
// scroll bars. The cover-ups go over the rows where it allows techs alone,
// and over its text where that has nothing to show. Its pictures are the
// tech's own: the large one tech_picture's, the small one the tech tree's.
CivilopediaEntry civilopedia_tech_delete(rc::Cpu& c, CivilopediaEntry self, uint32_t flags);
void civilopedia_tech_destruct(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_tech_page(rc::Cpu& c, CivilopediaEntry self);
// Its small picture at (x, y) of the page and its name, by style: beside
// the picture with its cost under it (1) or alone (2), under the picture to
// its right (3) or its left (4), cut with an ellipsis where it is wider than
// 0x82, on one line of that width (5), which is all its page asks for, or
// centred.
void civilopedia_tech_draw_link(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, int32_t style);
void civilopedia_tech_link(rc::Cpu& c, CivilopediaEntry self);
void civilopedia_tech_picture(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y);
void civilopedia_tech_icon(rc::Cpu& c, CivilopediaEntry self, int32_t x, int32_t y, uint32_t window);
// Slot 0x14, its page left: the two scroll bars closed and the rows back at
// their start.
void civilopedia_tech_leave(rc::Cpu& c, CivilopediaEntry self);

// A terrain's (vtable 0x0066b04c): its page shows its movement cost and
// defensive bonus, its yield of food, shields and commerce, each number by
// its icon, and the bonuses of irrigation, mining and roads.
// The constructor takes the TERR record's index, the entry's name the
// terrain's (terrain_name); or, where `made`, an index past the scenario's,
// for a record of its own: a river (0, 0 and 1 of food, shields and
// commerce), grassland with one more shield, or the coast with one more
// food, each with the bonuses, defence and movement of its terrain, clamped
// as a record's are. One further past has a record as constructed and no
// name.
CivilopediaMadeEntry civilopedia_terrain_construct(rc::Cpu& c, CivilopediaMadeEntry self, int32_t index, uint8_t made);
CivilopediaMadeEntry civilopedia_terrain_delete(rc::Cpu& c, CivilopediaMadeEntry self, uint32_t flags);
void civilopedia_terrain_destruct(rc::Cpu& c, CivilopediaMadeEntry self);
void civilopedia_terrain_page(rc::Cpu& c, CivilopediaMadeEntry self);
void civilopedia_terrain_picture(rc::Cpu& c, CivilopediaMadeEntry self, int32_t x, int32_t y);
void civilopedia_terrain_icon(rc::Cpu& c, CivilopediaMadeEntry self, int32_t x, int32_t y, uint32_t window);

// A worker job's (vtable 0x0066b064): it requires its tech and resources (up
// to the first of the two that is none), and shows its turns.
// The constructor takes the TFRM record's index; or, where `made`, the
// index past the scenario's, for a record of its own as constructed: "Build
// Colony", under TFRM_Build_Colony.
CivilopediaMadeEntry civilopedia_worker_job_construct(rc::Cpu& c, CivilopediaMadeEntry self, int32_t index, uint8_t made);
CivilopediaMadeEntry civilopedia_worker_job_delete(rc::Cpu& c, CivilopediaMadeEntry self, uint32_t flags);
void civilopedia_worker_job_destruct(rc::Cpu& c, CivilopediaMadeEntry self);
void civilopedia_worker_job_page(rc::Cpu& c, CivilopediaMadeEntry self);
void civilopedia_worker_job_link(rc::Cpu& c, CivilopediaMadeEntry self);
void civilopedia_worker_job_picture(rc::Cpu& c, CivilopediaMadeEntry self, int32_t x, int32_t y);
void civilopedia_worker_job_icon(rc::Cpu& c, CivilopediaMadeEntry self, int32_t x, int32_t y, uint32_t window);

void tech_picture(rc::Cpu& c, uint32_t, int32_t tech, Sprite sprite);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_construct, civilopedia_good_construct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_delete, civilopedia_good_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_destruct, civilopedia_good_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_page, civilopedia_good_page);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_link, civilopedia_good_link);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_picture, civilopedia_good_picture);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_good_icon, civilopedia_good_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_delete, civilopedia_government_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_destruct, civilopedia_government_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_page, civilopedia_government_page);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_link, civilopedia_government_link);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_picture, civilopedia_government_picture);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_government_icon, civilopedia_government_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_construct, civilopedia_building_construct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_delete, civilopedia_building_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_destruct, civilopedia_building_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_page, civilopedia_building_page);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_link, civilopedia_building_link);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_picture, civilopedia_building_picture);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_building_icon, civilopedia_building_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_delete, civilopedia_unit_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_destruct, civilopedia_unit_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_page, civilopedia_unit_page);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_link, civilopedia_unit_link);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_picture, civilopedia_unit_picture);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_unit_icon, civilopedia_unit_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_tech_delete, civilopedia_tech_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_tech_destruct, civilopedia_tech_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_tech_page, civilopedia_tech_page);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_tech_draw_link, civilopedia_tech_draw_link);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_tech_link, civilopedia_tech_link);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_tech_picture, civilopedia_tech_picture);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_tech_icon, civilopedia_tech_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_tech_leave, civilopedia_tech_leave);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_terrain_construct, civilopedia_terrain_construct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_terrain_delete, civilopedia_terrain_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_terrain_destruct, civilopedia_terrain_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_terrain_page, civilopedia_terrain_page);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_terrain_picture, civilopedia_terrain_picture);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_terrain_icon, civilopedia_terrain_icon);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_worker_job_construct, civilopedia_worker_job_construct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_worker_job_delete, civilopedia_worker_job_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_worker_job_destruct, civilopedia_worker_job_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_worker_job_page, civilopedia_worker_job_page);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_worker_job_link, civilopedia_worker_job_link);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_worker_job_picture, civilopedia_worker_job_picture);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_worker_job_icon, civilopedia_worker_job_icon);
CIV3_NATIVE(cdecl, civ3::ui::resource_pedia_section, resource_pedia_section);
CIV3_NATIVE(thiscall, civ3::ui::tech_picture, tech_picture);
