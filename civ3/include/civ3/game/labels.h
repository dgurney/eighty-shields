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
inline constexpr uint32_t no_city = off(0x7f0, 0x7ec);          // "no city"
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

} // namespace civ3::labels
