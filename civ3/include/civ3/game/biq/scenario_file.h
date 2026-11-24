// The scenario file read (civ3/game/biq/scenario_file.cpp): the load sequence,
// which explodes the file into a temporary one, loads it, and takes the default
// rules where it has none; the loader, which reads the sections in any order
// and skips those the request mask does not have; VER#'s reset and reader;
// and the sum of a file that tells conquests.biq's rules apart; the writer
// and VER#'s writer (civ3/game/biq/scenario_writer.cpp); and the scenario in
// a saved game, its "BIC " record and the BIQ data after it
// (civ3/game/biq/saved_scenario.cpp). The other sections' readers are
// section_readers.h's, their writers section_writers.h's.
//
// A request mask is five words of bits, as the scenario's sections_loaded
// has them: word 0 the rules' sections, 1 the
// map's, 2 GAME and LEAD, 4 VER#, which the loader reads whatever the mask.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

CIV3_GLOBAL(bic_input_path, bic_in_tmp_name, gaddr<const char>);
CIV3_GLOBAL(bic_output_path, bic_out_tmp_name, gaddr<const char>);

// The load sequence (path, mask): the words of sections_loaded that the mask
// has cleared, and with word 2 the players and the GAME section reset, with
// word 1 the map's records; the file exploded, as a BIQ file is, and loaded;
// then, for a scenario without rules, the default rules loaded (but where
// the scenario is their file), or its file's sum compared with
// conquests.mb's, and the first human player moved to the first place. An
// error box for each result but 0 and 1; the scenario's GAME name from the
// file's name for those. The loader's result, or 5 where a file of default
// rules has none.
int32_t load_sequence(rc::Cpu& c, Scenario s, gaddr<const char> path, gaddr<const uint32_t> mask);

// The loader (path, mask): the file at `path` read into the scenario, the
// sections that the mask has (and VER#) by their readers, each other one
// skipped by its records' lengths. 0, or 2 for a file shorter than its
// magic, 3 for one too large, 4 for a bad magic, 6 where it cannot be
// opened and 7 for a major version outside 2 to 12, which ends the reading.
int32_t load_file(rc::Cpu& c, Scenario s, gaddr<const char> path, gaddr<const uint32_t> mask);

// VER#'s record reset: none of it read, the version 12.8, an empty
// description and title (unknown_4 is left as it is).
void reset_version(rc::Cpu& c, BiqVersion version);

// VER#'s record from `file`: its length, then each field while what is left
// of it holds the field (after the first, with exactly 4 left, the major
// version rather than the next field), and a seek past the rest.
void read_version(rc::Cpu& c, BiqVersion version, gaddr<CrtFile> file);

// The Adler-32 of the file at `path` (paths::file_adler32), which the load
// sequence compares with conquests.mb's.
uint32_t file_adler32(rc::Cpu& c, Scenario s, gaddr<const char> path);

// The writer (path, mask): the file at `path` written anew, "BICQ", VER#
// with the version 12.8, then the sections that the mask has, in the
// original's order; biq_size the file's length. The mask's LEAD bit is
// cleared where the scenario has no LEAD records or no human player. 0, or 6
// where the file cannot be opened. Only the mask's first three words are
// read.
int32_t write_file(rc::Cpu& c, Scenario s, gaddr<const char> path, gaddr<uint32_t> mask);

// VER#'s record to `file`: its length, its fields after it, and then the
// length again, at its place, as the sum of what fwrite wrote of them
// (writer.h). Returns fseek's result.
int32_t write_version(rc::Cpu& c, BiqVersion version, gaddr<CrtFile> file);

// The "BIC " record's write (bytes): the record of the scenario's 0x124 to
// 0x32f (biq_size, the folder and the file) at `bytes`, the BIQ data after it
// (save_to_stream), then the record again, with biq_size the data's. The
// bytes of both, or 0 where the record cannot be written.
uint32_t write_bic_record(rc::Cpu& c, Scenario s, gaddr<uint8_t> bytes);

// The "BIC " record's read (bytes): the record at `bytes`, then the BIQ data
// after it loaded (load_from_stream), with path_changed whether the folder
// differs from the one before, without case. The default rules' kind stays
// where the record was whole and the scenario had one, or where the load
// loaded the default rules again, and is 0 otherwise. The bytes of both.
uint32_t read_bic_record(rc::Cpu& c, Scenario s, gaddr<const uint8_t> bytes);

// The scenario written to bic__out.tmp (the rules, unless the default rules
// are those the scenario loaded last, GAME and LEAD), and biq_size bytes of
// the file copied to `to`. biq_size, or 0 where the file cannot be written,
// opened or mapped.
uint32_t save_to_stream(rc::Cpu& c, Scenario s, gaddr<uint8_t> to);

// biq_size bytes from `from` written to bic__in_.tmp, which the scenario
// loader then loads with the same mask, unknown_331 set. biq_size, or 0
// where the file cannot be made at that size or mapped, or the loader fails.
uint32_t load_from_stream(rc::Cpu& c, Scenario s, gaddr<const uint8_t> from);

// bic__in_.tmp and bic__out.tmp removed: the scenario's destructor's, at
// the game's exit.
void remove_temp_files(rc::Cpu& c);

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::load_sequence, scenario_load_sequence);
CIV3_NATIVE(thiscall, civ3::biq::load_file, scenario_load_file);
CIV3_NATIVE(thiscall, civ3::biq::reset_version, biq_version_reset);
CIV3_NATIVE(thiscall, civ3::biq::read_version, biq_version_read);
CIV3_NATIVE(thiscall, civ3::biq::file_adler32, scenario_file_adler32);
CIV3_NATIVE(thiscall, civ3::biq::write_file, scenario_write_file);
CIV3_NATIVE(thiscall, civ3::biq::write_version, biq_version_write);
CIV3_NATIVE(thiscall, civ3::biq::write_bic_record, scenario_record_write);
CIV3_NATIVE(thiscall, civ3::biq::read_bic_record, scenario_record_read);
CIV3_NATIVE(thiscall, civ3::biq::save_to_stream, scenario_save_to_stream);
CIV3_NATIVE(thiscall, civ3::biq::load_from_stream, scenario_load_from_stream);
CIV3_NATIVE(cdecl, civ3::biq::remove_temp_files, scenario_remove_temp_files);
