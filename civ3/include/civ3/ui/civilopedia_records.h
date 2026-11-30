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

namespace civ3::ui {

// A resource's (vtable 0x0066b01c): it requires its tech, shows its tile
// bonus, and lists what it allows by kind in the text, the buildings that
// are spaceship parts as one link to the spaceship's concept.
// The constructor (0x004ce710) takes the GOOD record's index: the kind is
// the record's (a luxury's 2, a strategic one's 3, else 1), the name and key
// its, cut to 0x3f bytes.
CivilopediaEntry* civilopedia_good_construct(CivilopediaEntry* self, int32_t record);
void civilopedia_good_destruct(CivilopediaEntry* self);
// The Civilopedia's section of a resource (0x004c9820), which its links
// name: 2 for a luxury, 3 for a strategic one, else 1.
int32_t resource_pedia_section(int32_t good);

void civilopedia_government_destruct(CivilopediaEntry* self);

// A building's (vtable 0x0066b034): it requires its tech, building,
// resources (up to the first of the two that is none) and government, and
// shows its government, cost, maintenance, culture and the tech that makes
// it obsolete.
// The constructor (0x004d04e0) takes the BLDG record's index: the kind is a
// great wonder's (0xa), a small wonder's (0xb) or an improvement's (5).
CivilopediaEntry* civilopedia_building_construct(CivilopediaEntry* self, int32_t record);
void civilopedia_building_destruct(CivilopediaEntry* self);

void civilopedia_unit_destruct(CivilopediaEntry* self);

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
CivilopediaMadeEntry* civilopedia_terrain_construct(CivilopediaMadeEntry* self, int32_t index, uint8_t made);

// A worker job's (vtable 0x0066b064): it requires its tech and resources (up
// to the first of the two that is none), and shows its turns.
// The constructor takes the TFRM record's index; or, where `made`, the
// index past the scenario's, for a record of its own as constructed: "Build
// Colony", under TFRM_Build_Colony.
CivilopediaMadeEntry* civilopedia_worker_job_construct(CivilopediaMadeEntry* self, int32_t index, uint8_t made);

void tech_picture(Form* tree, int32_t tech, Sprite* sprite);

} // namespace civ3::ui

