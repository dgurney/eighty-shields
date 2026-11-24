//! Save round-trip verification (#459): loads every saved game in `saves/` with
//! one build, saves it again with no turn played, and checks that the resaved
//! file matches the original everywhere outside the bytes that loading and
//! saving change by design (and the heap-unset bytes of `save::UNSET` /
//! `save::NEVER_SET`).
//!
//! Needs no recompiler and no second build, so it keeps running after step 5.

use crate::play::{self, Job, Options};
use crate::save::{self, Record};
use crate::sessions;
use std::path::{Path, PathBuf};

/// Saves in `saves/` that cannot be loaded unattended, with their reason.
/// All 64 committed saves currently load and resave unattended (including the
/// hot-seat save `hotseat_vikings_3400bc.SAV`, whose turn-handoff popup is
/// dismissed by `sessions::LOAD_HANDED_OVER`), so this list is empty.
pub const SKIPPED: &[(&str, &str)] = &[];

/// The 17-byte empty turn-0 `RPLT` record that `replay::read` (`civ3/game/replay.cpp:335`,
/// 0x0058b400) prepends on every load via `replay::clear` (0x0058b2e0) ->
/// `add_first_turn` (`civ3/game/replay.cpp:161`): tag `"RPLT"`, block size 5
/// (`turn = 0`, `unknown_20 = 1`), and `entry_count = 0`.
const EMPTY_RPLT: [u8; 17] = [
    b'R', b'P', b'L', b'T',
    0x05, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x01,
    0x00, 0x00, 0x00, 0x00,
];

/// Header GUID byte range (`SaveHeader::guid`, file offsets 0x0e..=0x1d):
/// `save_game` (`civ3/game/save.cpp:401`, 0x00591bb0) generates a fresh GUID
/// via `platform::process::make_guid` whenever called without an explicit GUID.
const HEADER_GUID: (usize, usize) = (0x0e, 0x1d);

/// Record-local byte ranges (inclusive) that loading and immediately resaving
/// legitimately rewrites unconditionally, by FOURCC and record data size.
///
/// Each entry cites the hand-written code and original `Civ3Conquests.exe`
/// address that rewrites those exact bytes:
/// - `GAME` (`0x350`):
///   - `0x00..=0x03`: `Game::save_nonce` (`Game+0x1c`), drawn from `rand() % 1024`
///     on every save (`civ3/game/save_body.cpp:281`, `serialize_game_data` 0x00590030).
///   - `0x254..=0x257`: `Game::play_time` (`Game+0x270`), incremented by ticks
///     elapsed since `load_game` (`civ3/game/save.cpp:386,480`, `save_game` 0x00591bb0,
///     `load_game` 0x005920e0).
/// - `CNSL` (`0xe4`):
///   - `0xb4..=0xc3`: `MainScreen::screen_tile_{left,right,top,bottom}`
///     (`MainScreen+0x4e70..0x4e7f`) and `0xdc..=0xe3`: `MainScreen::scroll_{x,y}`
///     (`MainScreen+0x4e98..0x4e9f`), recomputed on load by `main_screen_center_on`
///     (0x004df9e0) / `main_screen_scroll_to` (0x004df700) from `load_game`
///     (`civ3/game/save.cpp:482-488`, 0x005920e0).
/// - `CITY` (`0x88`):
///   - `0x7c..=0x7f`: `City::resources` (`City+0x9c`), cleared and recomputed on
///     load by `rebuild_trade_network` (`civ3/game/save_body.cpp:400,419,421`,
///     0x005d2150) -> `trade_net::recompute_player_connections(..., false, -1)`
///     (0x0057d980, which ignores enemy units on sea trade routes, unlike
///     in-turn `recompute_city_connections(..., 1)`) and `trade_net::recompute_resources`
///     (`civ3/game/trade_net.cpp:522,473`, 0x0057e450).
/// - `CITY` (`0x10`):
///   - `0x00..=0x08`: `City::unhappiness[9]` (`City+0xcc..0xd4`), cleared and
///     recomputed on load by `trade_net::recompute_resources` ->
///     `cities::recompute_happiness` (`civ3/game/trade_net.cpp:574`,
///     `civ3/game/city_moods.cpp:78`, `civ3/game/city_yields.cpp:403-410`,
///     0x004bcff0). `disease_kind` (`0x0c..=0x0f`) stays compared.
/// - `CITY` (`0x24`):
///   - `0x00..=0x23`: `City::hud_icons[9]` (`City+0xf4..0x117`, three `(kind, x, y)`
///     screen-coordinate triples), cleared and rewritten on map redraw after load
///     by `cities::draw_hud_icon` (`civ3/game/city_queries.cpp:605,630-632`,
///     0x004b9c60).
/// - `CTZN` (`0x12c`):
///   - `0x108..=0x10b`: `Citizen::mood` (`Citizen+0x128`), recomputed on load by
///     `trade_net::recompute_resources` -> `cities::recompute_happiness`
///     (`civ3/game/trade_net.cpp:574`, `civ3/game/city_moods.cpp:87,90,190,197`,
///     0x004bcff0).
pub const ROUNDTRIP_RANGES: &[save::Unset] = &[
    (b"GAME", 0x350, &[(0x00, 0x03), (0x254, 0x257)]),
    (b"CNSL", 0xe4, &[(0xb4, 0xc3), (0xdc, 0xe3)]),
    (b"CITY", 0x88, &[(0x7c, 0x7f)]),
    (b"CITY", 0x10, &[(0x00, 0x08)]),
    (b"CITY", 0x24, &[(0x00, 0x23)]),
    (b"CTZN", 0x12c, &[(0x108, 0x10b)]),
];

// Conditional record-local exclusions (checked with stricter invariants than a
// plain byte mask):
// - `GAME` (`0x350`) `0x40..=0x43` (`Game::random`, `Game+0x5c`): reseeded on
//   load from `platform::timer::milliseconds` ONLY when `!(flags & keep_random_state)`
//   (`civ3/game/save_body.cpp:404`, 0x00590030; `flags` is at `GAME+0x08`,
//   `keep_random_state = 1 << 8`). When `keep_random_state` is set, the seed
//   must match byte-for-byte.
const GAME_FLAGS_OFFSET: usize = 0x08;
const KEEP_RANDOM_STATE: u32 = 1 << 8;
const GAME_RANDOM_OFFSET: usize = 0x40;

// - `TILE` (`0x24`) `0x08..=0x0b` (`Tile::unit`, `Tile+0x0c`): `tile_read`
//   (`civ3/game/tile.cpp:213`, 0x005d9ba0) resets it to -1, `empty_units`
//   (`civ3/game/save_body.cpp:258-265`) resets `the_tile_units` free list, and
//   `place_unit` -> `tile_units::enter` (`civ3/game/save_body.cpp:232`,
//   `civ3/game/unit.cpp:236`) assigns sequential compacted `TileUnits` slot
//   indices. Empty tiles stay -1 in both, so we enforce `(a == -1) == (b == -1)`
//   and mask only renumbered non-negative slot indices.
const TILE_UNIT_OFFSET: usize = 0x08;

// - `UNIT` (`0x1d8`) `0x3c` (`Unit::selected`, `Unit+0x5c`): `serialize_game_data`
//   (`civ3/game/save_body.cpp:250,405`) and `main_screen_select_unit`
//   (`civ3/ui/main_screen.cpp:386-387`, 0x004dba70) select an active unit after
//   load when none was selected. Only boolean values (`0` or `1`) are excused.
const UNIT_SELECTED_OFFSET: usize = 0x3c;

/// Counts needed from the scenario's BIQ data (embedded in the save, or falling
/// back to `Conquests/conquests.biq` for standard-rules saves) to walk `LEAD`'s
/// post-block dynamic arrays (`civ3/game/player.cpp:286-360`, 0x00559040).
#[derive(Clone, Copy, Debug)]
pub struct BiqCounts {
    pub buildings: usize,
    pub unit_types: usize,
    pub resources: usize,
    pub spaceship_parts: usize,
}

fn find_bytes(haystack: &[u8], needle: &[u8]) -> Option<usize> {
    haystack.windows(needle.len()).position(|w| w == needle)
}

fn rfind_bytes(haystack: &[u8], needle: &[u8]) -> Option<usize> {
    haystack.windows(needle.len()).rposition(|w| w == needle)
}

fn biq_section_count(biq: &[u8], tag: &[u8; 4]) -> Option<usize> {
    let at = find_bytes(biq, tag)?;
    (at + 8 <= biq.len()).then(|| save::u32_at(biq, at + 4) as usize)
}

fn biq_spaceship_parts(biq: &[u8]) -> Option<usize> {
    // RULE section: "RULE" (4) + count (4) + record_length (4) + city_level_names (0x60)
    // + spaceship_part_count (4), clamped to 0..=100 (`civ3/game/biq/game_rules.cpp:311-319`).
    let at = find_bytes(biq, b"RULE")?;
    let off = at + 12 + 0x60;
    (off + 4 <= biq.len()).then(|| {
        let raw = i32::from_le_bytes(biq[off..off + 4].try_into().unwrap());
        raw.clamp(0, 100) as usize
    })
}

/// Reads the default BIQ counts from `<game>/Conquests/conquests.biq`.
pub fn default_biq_counts(game: &Path) -> Result<BiqCounts, String> {
    let path = game.join("Conquests/conquests.biq");
    let raw = std::fs::read(&path).map_err(|e| format!("{}: {e}", path.display()))?;
    let biq = if raw.starts_with(b"BIC") {
        raw
    } else {
        save::explode(&raw).map_err(|e| format!("{}: {e}", path.display()))?
    };
    Ok(BiqCounts {
        buildings: biq_section_count(&biq, b"BLDG").ok_or_else(|| format!("{}: no BLDG", path.display()))?,
        unit_types: biq_section_count(&biq, b"PRTO").ok_or_else(|| format!("{}: no PRTO", path.display()))?,
        resources: biq_section_count(&biq, b"GOOD").ok_or_else(|| format!("{}: no GOOD", path.display()))?,
        spaceship_parts: biq_spaceship_parts(&biq).ok_or_else(|| format!("{}: no RULE", path.display()))?,
    })
}

fn counts_for_save(data: &[u8], game_pos: usize, defaults: BiqCounts) -> BiqCounts {
    let bic = &data[..game_pos];
    BiqCounts {
        buildings: biq_section_count(bic, b"BLDG").unwrap_or(defaults.buildings),
        unit_types: biq_section_count(bic, b"PRTO").unwrap_or(defaults.unit_types),
        resources: biq_section_count(bic, b"GOOD").unwrap_or(defaults.resources),
        spaceship_parts: biq_spaceship_parts(bic).unwrap_or(defaults.spaceship_parts),
    }
}

/// Strips the 17-byte empty turn-0 `RPLT` record that `replay::read` prepends on
/// load, verifying that `RPLS`'s turn count rose by exactly 1 and the prepended
/// bytes are exactly `EMPTY_RPLT`. Every remaining turn and entry is left intact.
fn strip_rpls_prepend(orig: &[u8], resaved: &mut Vec<u8>) -> Result<(), String> {
    let Some(idx_a) = rfind_bytes(orig, b"RPLS") else {
        return Err("original save has no RPLS record".into());
    };
    let Some(idx_b) = rfind_bytes(resaved, b"RPLS") else {
        return Err("resaved file has no RPLS record".into());
    };
    if idx_a + 8 > orig.len() || idx_b + 8 + EMPTY_RPLT.len() > resaved.len() {
        return Err("RPLS record truncated".into());
    }
    let count_a = save::u32_at(orig, idx_a + 4);
    let count_b = save::u32_at(resaved, idx_b + 4);
    if count_b != count_a.wrapping_add(1) {
        return Err(format!("RPLS turn count expected {} (original {} + 1), got {}", count_a.wrapping_add(1), count_a, count_b));
    }
    let prepended = &resaved[idx_b + 8..idx_b + 8 + EMPTY_RPLT.len()];
    if prepended != EMPTY_RPLT {
        return Err(format!("RPLS first turn is not the expected empty turn-0 RPLT: {}", save::hex(prepended)));
    }
    resaved[idx_b + 4..idx_b + 8].copy_from_slice(&count_a.to_le_bytes());
    resaved.drain(idx_b + 8..idx_b + 8 + EMPTY_RPLT.len());
    Ok(())
}

/// Locates and clears `Player::unknown_1614` (`0x60 * resources` bytes) and
/// `Player::spare_resources` (`resources` bytes) in each `LEAD` (`0x159c`)
/// record's post-block arrays (`civ3/game/player.cpp:286-360`, 0x00559040).
/// Both are rebuilt on load by `rebuild_trade_network` -> `trade_net::recompute_resources`
/// (`civ3/game/trade_net.cpp:504-519,484-493`, 0x0057e450).
///
/// Asserts that walking each `LEAD`'s post-block layout lands directly on its
/// `CULT` (`0x10`) sub-record so a layout shift fails loudly instead of masking
/// unrelated bytes.
fn clear_lead_resource_arrays(a: &mut [u8], b: &mut [u8], recs: &[Record], counts: BiqCounts) -> Result<(), String> {
    const LEAD_SIZE: usize = 0x159c;
    const LANDMASS_COUNT_OFF: usize = 0x19c - 0x1c;
    const ARRAYS_ALLOCATED_OFF: usize = 0x11b4 - 0x1c;
    for r in recs {
        if r.tag != *b"LEAD" || r.size != LEAD_SIZE {
            continue;
        }
        let data = r.at + 8;
        let lm_a = i32::from_le_bytes(a[data + LANDMASS_COUNT_OFF..data + LANDMASS_COUNT_OFF + 4].try_into().unwrap());
        let lm_b = i32::from_le_bytes(b[data + LANDMASS_COUNT_OFF..data + LANDMASS_COUNT_OFF + 4].try_into().unwrap());
        let alloc_a = a[data + ARRAYS_ALLOCATED_OFF];
        let alloc_b = b[data + ARRAYS_ALLOCATED_OFF];
        if lm_a != lm_b || alloc_a != alloc_b || lm_a < 0 {
            continue;
        }
        let walk = |buf: &[u8]| -> Option<(usize, usize, usize)> {
            let mut cur = data + r.size;
            for _ in 0..32 {
                if cur + 4 > buf.len() {
                    return None;
                }
                let n = i32::from_le_bytes(buf[cur..cur + 4].try_into().unwrap());
                cur += 4;
                if n > 0 {
                    cur = cur.checked_add(12 * (n as usize))?;
                }
            }
            let res_start = cur
                .checked_add(11 * counts.buildings)?
                .checked_add(6 * counts.unit_types)?
                .checked_add(2 * counts.spaceship_parts)?;
            let res_len = 0x61 * counts.resources;
            if alloc_a != 0 {
                cur = res_start.checked_add(res_len)?;
            }
            let cult = cur.checked_add(20 * (lm_a as usize))?;
            if cult + 8 > buf.len() {
                return None;
            }
            Some((res_start, res_len, cult))
        };
        let (Some((start_a, len_a, cult_a)), Some((start_b, len_b, cult_b))) = (walk(a), walk(b)) else {
            return Err(format!("LEAD at {:#x}: post-block truncated", r.at));
        };
        if cult_a != cult_b || &a[cult_a..cult_a + 8] != b"CULT\x10\x00\x00\x00" || &b[cult_b..cult_b + 8] != b"CULT\x10\x00\x00\x00" {
            return Err(format!("LEAD at {:#x}: post-block did not land on CULT(0x10)", r.at));
        }
        if alloc_a != 0 && start_a == start_b && len_a == len_b {
            a[start_a..start_a + len_a].fill(0);
            b[start_b..start_b + len_b].fill(0);
        }
    }
    Ok(())
}

fn clear_roundtrip_diffs(a: &mut [u8], b: &mut [u8], recs: &[Record], defaults: BiqCounts) -> Result<(), String> {
    if a.len() > HEADER_GUID.1 {
        a[HEADER_GUID.0..=HEADER_GUID.1].fill(0);
        b[HEADER_GUID.0..=HEADER_GUID.1].fill(0);
    }
    let Some(game_rec) = recs.iter().find(|r| r.tag == *b"GAME" && r.size == 0x350) else {
        return Err("no GAME(0x350) record found".into());
    };
    let counts = counts_for_save(a, game_rec.at, defaults);
    for r in recs {
        if let Some((_, _, ranges)) = ROUNDTRIP_RANGES.iter().find(|(t, s, _)| **t == r.tag && *s == r.size) {
            for (lo, hi) in *ranges {
                a[r.at + 8 + lo..=r.at + 8 + hi].fill(0);
                b[r.at + 8 + lo..=r.at + 8 + hi].fill(0);
            }
        }
        if r.tag == *b"GAME" && r.size == 0x350 {
            let flags_a = save::u32_at(a, r.at + 8 + GAME_FLAGS_OFFSET);
            let flags_b = save::u32_at(b, r.at + 8 + GAME_FLAGS_OFFSET);
            if flags_a == flags_b && (flags_a & KEEP_RANDOM_STATE) == 0 {
                let off = r.at + 8 + GAME_RANDOM_OFFSET;
                a[off..off + 4].fill(0);
                b[off..off + 4].fill(0);
            }
        } else if r.tag == *b"TILE" && r.size == 0x24 {
            let off = r.at + 8 + TILE_UNIT_OFFSET;
            let ua = i32::from_le_bytes(a[off..off + 4].try_into().unwrap());
            let ub = i32::from_le_bytes(b[off..off + 4].try_into().unwrap());
            if ua >= 0 && ub >= 0 {
                a[off..off + 4].fill(0);
                b[off..off + 4].fill(0);
            }
        } else if r.tag == *b"UNIT" && r.size == 0x1d8 {
            let off = r.at + 8 + UNIT_SELECTED_OFFSET;
            if a[off] <= 1 && b[off] <= 1 {
                a[off] = 0;
                b[off] = 0;
            }
        }
    }
    clear_lead_resource_arrays(a, b, recs, counts)
}

/// Compares an original saved game against its immediately resaved copy.
/// Returns `Ok(None)` when equal outside the documented round-trip exclusions
/// and unset heap bytes, or `Ok(Some(report))` describing what differs.
pub fn compare_bytes(mut orig: Vec<u8>, mut resaved: Vec<u8>, defaults: BiqCounts, verbose: bool) -> Result<Option<String>, String> {
    strip_rpls_prepend(&orig, &mut resaved)?;
    if orig.len() != resaved.len() {
        return Ok(Some(format!(
            "the files differ in size after RPLS normalization: {} and {} bytes",
            orig.len(),
            resaved.len()
        )));
    }
    let recs = save::records(&orig, &resaved);
    save::clear_unset(&mut orig, &recs);
    save::clear_unset(&mut resaved, &recs);
    clear_roundtrip_diffs(&mut orig, &mut resaved, &recs, defaults)?;
    let report = save::format_diff(&orig, &resaved, &recs, verbose);
    if report.is_empty() { Ok(None) } else { Ok(Some(report)) }
}

pub fn compare(orig_path: &Path, resaved_path: &Path, defaults: BiqCounts, verbose: bool) -> Result<Option<String>, String> {
    let orig = save::load(orig_path)?;
    let resaved = save::load(resaved_path)?;
    compare_bytes(orig, resaved, defaults, verbose)
}

/// Round-trips every save in `saves/` (or only those named in `only`) on one
/// build, returning `Ok(true)` when every non-skipped save matches.
pub fn run(build: &Path, only: &Option<Vec<String>>, keep: Option<&Path>, verbose: bool, base: &Options) -> Result<bool, String> {
    let all = sessions::save_sessions(&base.repo)?;
    if let Some(names) = only {
        for n in names {
            if !all.iter().any(|(stem, _)| stem == n) {
                return Err(format!("no save {n} in saves/"));
            }
        }
    }
    let mut chosen: Vec<(String, sessions::Session)> = Vec::new();
    let mut skipped = 0usize;
    for (stem, s) in all {
        if let Some(names) = only && !names.contains(&stem) {
            continue;
        }
        if let Some((_, why)) = SKIPPED.iter().find(|(n, _)| *n == stem) {
            println!("skip {stem}: {why}");
            skipped += 1;
            continue;
        }
        chosen.push((stem, s));
    }
    let defaults = default_biq_counts(&base.game)?;
    let saves_dir = keep.map_or_else(|| base.work.join("resaved"), Path::to_path_buf);
    std::fs::create_dir_all(&saves_dir).map_err(|e| format!("{}: {e}", saves_dir.display()))?;
    let o = Options {
        keep_saves: Some(saves_dir.clone()),
        unset: true,
        ..base.clone()
    };
    let exe = build.join(crate::check::ON);
    let jobs: Vec<Job> = chosen.iter().map(|(_, s)| Job { exe: &exe, session: s, options: &o, tag: String::new() }).collect();
    let reports = play::all(&jobs, o.jobs);
    let mut failed = 0usize;
    for ((stem, s), r) in chosen.iter().zip(&reports) {
        if let Some(e) = &r.error {
            eprintln!("FAIL {stem}: {e}");
            failed += 1;
            continue;
        }
        let orig = base.repo.join(s.save.as_ref().unwrap());
        let resaved: PathBuf = saves_dir.join(format!("{}-saved.SAV", s.name));
        match compare(&orig, &resaved, defaults, verbose) {
            Ok(None) => {}
            Ok(Some(diff)) => {
                eprintln!("FAIL {stem}:\n{diff}");
                failed += 1;
            }
            Err(e) => {
                eprintln!("FAIL {stem}: {e}");
                failed += 1;
            }
        }
    }
    if failed == 0 {
        println!(
            "roundtrip: {} of {} saves matched ({skipped} skipped)",
            chosen.len(),
            chosen.len() + skipped
        );
        Ok(true)
    } else {
        eprintln!(
            "roundtrip: {failed} of {} saves failed ({skipped} skipped)",
            chosen.len()
        );
        Ok(false)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const DEFAULTS: BiqCounts = BiqCounts { buildings: 2, unit_types: 2, resources: 2, spaceship_parts: 1 };

    fn push_rec(buf: &mut Vec<u8>, tag: &[u8; 4], data: &[u8]) {
        buf.extend_from_slice(tag);
        buf.extend_from_slice(&(data.len() as u32).to_le_bytes());
        buf.extend_from_slice(data);
    }

    /// Minimal synthetic save with header, GAME(0x350), TILE(0x24), UNIT(0x1d8),
    /// LEAD(0x159c)+arrays+CULT(0x10), and RPLS.
    fn synthetic_save(keep_random: bool) -> Vec<u8> {
        let mut s = Vec::new();
        s.extend_from_slice(b"CIV3\0\x1a");
        s.extend_from_slice(&24u32.to_le_bytes());
        s.extend_from_slice(&10u32.to_le_bytes());
        s.extend_from_slice(&[0x11u8; 16]); // GUID at 0x0e..=0x1d

        let mut game = vec![0u8; 0x350];
        if keep_random {
            game[GAME_FLAGS_OFFSET..GAME_FLAGS_OFFSET + 4].copy_from_slice(&KEEP_RANDOM_STATE.to_le_bytes());
        }
        game[GAME_RANDOM_OFFSET..GAME_RANDOM_OFFSET + 4].copy_from_slice(&0x1234_5678u32.to_le_bytes());
        push_rec(&mut s, b"GAME", &game);

        let mut tile = vec![0u8; 0x24];
        tile[TILE_UNIT_OFFSET..TILE_UNIT_OFFSET + 4].copy_from_slice(&5i32.to_le_bytes());
        push_rec(&mut s, b"TILE", &tile);

        let mut unit = vec![0u8; 0x1d8];
        unit[UNIT_SELECTED_OFFSET] = 0;
        push_rec(&mut s, b"UNIT", &unit);

        let mut lead = vec![0u8; 0x159c];
        lead[0x19c - 0x1c..0x19c - 0x1c + 4].copy_from_slice(&1i32.to_le_bytes()); // landmass_count = 1
        lead[0x11b4 - 0x1c] = 1; // arrays_allocated = 1
        push_rec(&mut s, b"LEAD", &lead);
        // 32 empty lists
        s.extend_from_slice(&vec![0u8; 32 * 4]);
        // 11*2 + 6*2 + 2*1 = 36 bytes before resource arrays, then 0x61*2 = 194 bytes of resource arrays
        s.extend_from_slice(&vec![0x22u8; 36]);
        s.extend_from_slice(&vec![0x33u8; 0x61 * 2]);
        // 20*1 landmass bytes
        s.extend_from_slice(&vec![0x44u8; 20]);
        push_rec(&mut s, b"CULT", &[0u8; 0x10]);

        // RPLS with 1 turn
        s.extend_from_slice(b"RPLS");
        s.extend_from_slice(&1u32.to_le_bytes());
        s.extend_from_slice(&EMPTY_RPLT);
        s
    }

    fn prepend_rplt(orig: &[u8]) -> Vec<u8> {
        let mut out = orig.to_vec();
        let idx = rfind_bytes(&out, b"RPLS").unwrap();
        let cnt = save::u32_at(&out, idx + 4);
        out[idx + 4..idx + 8].copy_from_slice(&(cnt + 1).to_le_bytes());
        out.splice(idx + 8..idx + 8, EMPTY_RPLT);
        out
    }

    #[test]
    fn accepts_expected_roundtrip_changes_and_rejects_state_corruption() {
        let orig = synthetic_save(false);
        let mut resaved = prepend_rplt(&orig);
        // Allowed changes: GUID, save_nonce, random (since !keep_random), play_time,
        // non-negative TILE::unit renumbering, UNIT::selected toggle, LEAD resource arrays.
        resaved[0x0e] ^= 0xff;
        let game = find_bytes(&resaved, b"GAME").unwrap() + 8;
        resaved[game] ^= 0x55;
        resaved[game + GAME_RANDOM_OFFSET] ^= 0xaa;
        resaved[game + 0x254] ^= 0x77;
        let tile = find_bytes(&resaved, b"TILE").unwrap() + 8;
        resaved[tile + TILE_UNIT_OFFSET..tile + TILE_UNIT_OFFSET + 4].copy_from_slice(&0i32.to_le_bytes());
        let unit = find_bytes(&resaved, b"UNIT").unwrap() + 8;
        resaved[unit + UNIT_SELECTED_OFFSET] = 1;
        let lead = find_bytes(&resaved, b"LEAD").unwrap() + 8;
        let res_at = lead + 0x159c + 32 * 4 + 36;
        resaved[res_at] ^= 1;
        assert_eq!(compare_bytes(orig.clone(), resaved.clone(), DEFAULTS, false).unwrap(), None);

        // Corrupting an unexcluded GAME field (e.g. unit_count at +0x18) must fail.
        let mut bad = resaved.clone();
        bad[game + 0x18] ^= 1;
        let diff = compare_bytes(orig.clone(), bad, DEFAULTS, false).unwrap().expect("must fail");
        assert!(diff.contains("GAME:"), "{diff}");

        // Changing TILE::unit from occupied (5) to empty (-1) must fail.
        let mut bad_tile = resaved.clone();
        bad_tile[tile + TILE_UNIT_OFFSET..tile + TILE_UNIT_OFFSET + 4].copy_from_slice(&(-1i32).to_le_bytes());
        let diff = compare_bytes(orig.clone(), bad_tile, DEFAULTS, false).unwrap().expect("must fail");
        assert!(diff.contains("TILE:"), "{diff}");

        // Corrupting LEAD building_counts (just before resource arrays) must fail.
        let mut bad_lead = resaved;
        bad_lead[res_at - 1] ^= 1;
        let diff = compare_bytes(orig, bad_lead, DEFAULTS, false).unwrap().expect("must fail");
        assert!(diff.contains("outside the records found: 1 bytes"), "{diff}");
    }

    #[test]
    fn enforces_random_seed_when_keep_random_state_is_set() {
        let orig = synthetic_save(true);
        let mut resaved = prepend_rplt(&orig);
        let game = find_bytes(&resaved, b"GAME").unwrap() + 8;
        resaved[game + GAME_RANDOM_OFFSET] ^= 1;
        let diff = compare_bytes(orig, resaved, DEFAULTS, false).unwrap().expect("must fail");
        assert!(diff.contains("GAME:") && diff.contains("0x40"), "{diff}");
    }
}
