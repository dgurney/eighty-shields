// The text labels (Text\labels.txt's #LABELS) as the game keeps them: a
// table of pointers to their lines, by their order in the file, which
// globals::text_labels points to. Hand-written code reads a label by its
// byte offset in the table. Steam's file has a label ("Unknown", at 0x134)
// that GOG's lacks, so the offsets of the labels after it are 4 lower in
// GOG; those of the labels before it are the same and are written in place.
#pragma once

#include "civ3/view.h"

#include <cstdint>

namespace civ3::labels {

inline constexpr uint32_t autosave = off(0x304, 0x300);         // "Autosave"
inline constexpr uint32_t space_available = off(0x318, 0x314);  // "Space available:"
inline constexpr uint32_t troops = off(0x320, 0x31c);           // "Troops"
inline constexpr uint32_t new_city = off(0x350, 0x34c);         // "New"
inline constexpr uint32_t turn = off(0x370, 0x36c);             // "turn"
inline constexpr uint32_t turns = off(0x374, 0x370);            // "turns"
inline constexpr uint32_t ok = off(0x378, 0x374);               // "OK"
inline constexpr uint32_t cancel = off(0x37c, 0x378);           // "Cancel"
inline constexpr uint32_t gold = off(0x57c, 0x578);             // "gold"
// The United Nations' ballot ("Abstain") and its results' "abstains" and
// "votes for".
inline constexpr uint32_t abstain = off(0x584, 0x580);
inline constexpr uint32_t abstains = off(0x588, 0x584);
inline constexpr uint32_t votes_for = off(0x58c, 0x588);
inline constexpr uint32_t no_city = off(0x7f0, 0x7ec);
inline constexpr uint32_t enter_seed = off(0x80c, 0x808);       // "Enter Seed: "          // "no city"
// The end of the game's popup: a victory of each kind, from "a Domination
// Victory"; a humiliating defeat ("a humiliating loss", then each kind's)
// and an embarrassing one ("an embarrassing defeat", then each kind's).
inline constexpr uint32_t victories = off(0x8f0, 0x8ec);
inline constexpr uint32_t humiliating_losses = off(0x90c, 0x908);
inline constexpr uint32_t embarrassing_defeats = off(0x930, 0x92c);
inline constexpr uint32_t colony = off(0xad0, 0xacc);           // "Colony"
// The progress of a scenario's and a new game's set-up.
inline constexpr uint32_t configuring_scenario = off(0xae0, 0xadc);
inline constexpr uint32_t initializing_game = off(0xae4, 0xae0);
inline constexpr uint32_t initializing_players = off(0xae8, 0xae4);
inline constexpr uint32_t configuring_barbarians = off(0xaec, 0xae8);
inline constexpr uint32_t configuring_human = off(0xaf0, 0xaec);
inline constexpr uint32_t configuring_ai = off(0xaf4, 0xaf0);
inline constexpr uint32_t customizing_players = off(0xaf8, 0xaf4);
inline constexpr uint32_t assigning_colors = off(0xafc, 0xaf8);
// The names and orders of the worker jobs that the TFRM fix-up adds, in
// pairs from the airfield's name ("Airfield").
inline constexpr uint32_t worker_jobs = off(0xc38, 0xc34);
// "Bombardment failed.  Cannot bombard until current combat is resolved."
inline constexpr uint32_t bombard_in_combat = off(0xd88, 0xd84);

// The tile's menu (main_screen_open_right_click_menu) and its info box
// (open_tile_info).
inline constexpr uint32_t conduct_espionage = off(0x290, 0x28c);             // "Conduct Espionage"
inline constexpr uint32_t continue_label = off(0x280, 0x27c);                 // "Continue"
inline constexpr uint32_t wake_all = off(0x284, 0x280);                      // "Wake All"
inline constexpr uint32_t wake_transported = off(0x288, 0x284);              // "Wake Transported"
inline constexpr uint32_t fortify_all = off(0x28c, 0x288);                   // "Fortify All"
inline constexpr uint32_t disorder_report = off(0x294, 0x290);               // "Disorder Report"
inline constexpr uint32_t change_production = off(0x298, 0x294);             // "Change Production"
inline constexpr uint32_t hurry_production = off(0x29c, 0x298);              // "Hurry Production"
inline constexpr uint32_t draft_citizen = off(0x2a4, 0x2a0);                 // "Draft Citizen"
inline constexpr uint32_t contact_governor = off(0x2ac, 0x2a8);              // "Contact Governor"
inline constexpr uint32_t set_rally_point = off(0x2b0, 0x2ac);               // "Set Rally Point"
inline constexpr uint32_t clear_rally_point = off(0x2b4, 0x2b0);             // "Clear Rally Point"
inline constexpr uint32_t abandon_city = off(0x2b8, 0x2b4);                  // "Abandon City"
inline constexpr uint32_t civilopedia_entry_for = off(0x2bc, 0x2b8);         // "View Civilopedia entry for"
inline constexpr uint32_t aerial_view = off(0x2c8, 0x2c4);                   // "Aerial View"
inline constexpr uint32_t to = off(0x3e0, 0x3dc);                            // "to"
inline constexpr uint32_t zoom = off(0x3ec, 0x3e8);                          // "Zoom"
inline constexpr uint32_t terrain_info = off(0x40c, 0x408);                  // "Terrain Info"
inline constexpr uint32_t description = off(0x3f4, 0x3f0);                   // "Description"
inline constexpr uint32_t back = off(0x410, 0x40c);                          // "Back"
inline constexpr uint32_t set_continental_rally_point = off(0x414, 0x410);   // "Set Continental Rally Point"
inline constexpr uint32_t clear_continental_rally_point = off(0x418, 0x414); // "Clear Continental Rally Point"
inline constexpr uint32_t food = off(0x528, 0x524);                          // "Food:"
inline constexpr uint32_t shields = off(0x52c, 0x528);                       // "Shields:"
inline constexpr uint32_t gold_yield = off(0x530, 0x52c);                    // "Gold:"
inline constexpr uint32_t no_information = off(0x548, 0x544);                // "No information available"
inline constexpr uint32_t units = off(0x590, 0x58c);                         // "units"
inline constexpr uint32_t rename = off(0x7f4, 0x7f0);                        // "Rename"

// The diplomacy screen's gold ("in treasury") and resources ("extra").
inline constexpr uint32_t in_treasury = off(0x574, 0x570);                   // "in treasury"
inline constexpr uint32_t extra = off(0x578, 0x574);                         // "extra"
// The city screen's buttons' tooltips and its culture line ("Expand in 3
// turns").
inline constexpr uint32_t production = off(0x25c, 0x258);                    // "Production"
// The Civilopedia's sections (civilopedia_read), and its entry of what
// has no text ("INVALID").
inline constexpr uint32_t civilopedia_main = off(0x598, 0x594);              // "Main"
inline constexpr uint32_t game_concepts = off(0x59c, 0x598);                 // "Game Concepts"
inline constexpr uint32_t city_improvements = off(0x5a0, 0x59c);             // "City Improvements"
inline constexpr uint32_t governments = off(0x5a4, 0x5a0);                   // "Governments"
inline constexpr uint32_t civilization_advances = off(0x5a8, 0x5a4);         // "Civilization Advances"
inline constexpr uint32_t worker_actions = off(0x5b0, 0x5ac);                // "Worker Actions"
inline constexpr uint32_t terrain = off(0x5b4, 0x5b0);                       // "Terrain"
inline constexpr uint32_t units_section = off(0x5b8, 0x5b4);                 // "Units"
inline constexpr uint32_t great_wonders = off(0x5bc, 0x5b8);                 // "Great Wonders"
inline constexpr uint32_t small_wonders = off(0x5c0, 0x5bc);                 // "Small Wonders"
inline constexpr uint32_t tribes = off(0x5c4, 0x5c0);                        // "Tribes"
inline constexpr uint32_t civilopedia_index = off(0x5c8, 0x5c4);             // "Index"
inline constexpr uint32_t bonus_resources = off(0x5cc, 0x5c8);               // "Bonus Resources"
inline constexpr uint32_t luxury_resources = off(0x5d0, 0x5cc);              // "Luxury Resources"
inline constexpr uint32_t strategic_resources = off(0x5d4, 0x5d0);           // "Strategic Resources"
inline constexpr uint32_t resource_index = off(0x5d8, 0x5d4);                // "Resource Index"
inline constexpr uint32_t invalid = off(0x6c0, 0x6bc);                       // "INVALID"
inline constexpr uint32_t resources = off(0x6dc, 0x6d8);                     // "Resources"
inline constexpr uint32_t city_view = off(0xad4, 0xad0);                     // "City View"
inline constexpr uint32_t next_city = off(0xad8, 0xad4);                     // "Next City"
inline constexpr uint32_t previous_city = off(0xadc, 0xad8);                 // "Previous City"
inline constexpr uint32_t expand = off(0x234, 0x230);                        // "Expand"
inline constexpr uint32_t in = off(0x308, 0x304);                            // "in"

// The copyright's four lines under the title.
inline constexpr uint32_t copyright_1 = off(0xac0, 0xabc);
inline constexpr uint32_t copyright_2 = off(0xac4, 0xac0);
inline constexpr uint32_t copyright_3 = off(0xac8, 0xac4);
inline constexpr uint32_t copyright_4 = off(0xacc, 0xac8);

} // namespace civ3::labels
