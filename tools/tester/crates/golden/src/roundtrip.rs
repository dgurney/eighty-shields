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
///   - `0x254..=0x257`: `Game::play_time` (`Game+0x270`), incremented by ticks
///     elapsed since `load_game` (`civ3/game/save.cpp:386,480`, `save_game` 0x00591bb0,
///     `load_game` 0x005920e0).
///     (`Game::save_nonce` at `0x00..=0x03` is checked conditionally below with
///     its `0..1024` range invariant from `civ3/game/save_body.cpp:281`.)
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
pub const ROUNDTRIP_RANGES: &[save::Unset] = &[
    (b"GAME", 0x350, &[(0x254, 0x257)]),
    (b"CNSL", 0xe4, &[(0xb4, 0xc3), (0xdc, 0xe3)]),
    (b"CITY", 0x88, &[(0x7c, 0x7f)]),
    (b"CITY", 0x10, &[(0x00, 0x08)]),
    (b"CITY", 0x24, &[(0x00, 0x23)]),
];

// Conditional record-local exclusions (checked with stricter invariants than a
// plain byte mask):
// - `GAME` (`0x350`) `0x00..=0x03` (`Game::save_nonce`, `Game+0x1c`): drawn from
//   `rand() % 1024` on every save (`civ3/game/save_body.cpp:281`). Excused only
//   when the resaved nonce is strictly below 1024 (and original < 1024).
const GAME_NONCE_OFFSET: usize = 0x00;
const GAME_NONCE_BOUND: u32 = 1024;
// - `GAME` (`0x350`) `0x40..=0x43` (`Game::random`, `Game+0x5c`): reseeded on
//   load from `platform::timer::milliseconds` ONLY when `!(flags & keep_random_state)`
//   (`civ3/game/save_body.cpp:404`, 0x00590030; `flags` is at `GAME+0x08`,
//   `keep_random_state = 1 << 8`). When `keep_random_state` is set, the seed
//   must match byte-for-byte.
const GAME_FLAGS_OFFSET: usize = 0x08;
const KEEP_RANDOM_STATE: u32 = 1 << 8;
const GAME_RANDOM_OFFSET: usize = 0x40;
const GAME_PLAYER_BITS_OFFSET: usize = 0x4c; // Game+0x68 - 0x1c

// - `TILE` (`0x24`) `0x08..=0x0b` (`Tile::unit`, `Tile+0x0c`): `tile_read`
//   (`civ3/game/tile.cpp:213`, 0x005d9ba0) resets it to -1, `empty_units`
//   (`civ3/game/save_body.cpp:258-265`) resets `the_tile_units` free list, and
//   `place_unit` -> `tile_units::enter` (`civ3/game/save_body.cpp:232`,
//   `civ3/game/unit.cpp:236`) assigns sequential slots in UNIT record order.
//   The last unit placed on each tile becomes the head of its chain.
const TILE_UNIT_OFFSET: usize = 0x08;
const UNIT_X_OFFSET: usize = 0x04;
const UNIT_Y_OFFSET: usize = 0x08;

// - `UNIT` (`0x1d8`) `0x3c` (`Unit::selected`, `Unit+0x5c`): `serialize_game_data`
//   (`civ3/game/save_body.cpp:250,405`) and `main_screen_select_unit`
//   (`civ3/ui/main_screen.cpp:386-387`, 0x004dba70) select at most one active
//   unit after load. Excused only when every value is boolean (`0` or `1`) and
//   at most one unit is selected in the resaved file.
const UNIT_SELECTED_OFFSET: usize = 0x3c;

// CTZN's saved block starts at Citizen::status (city.cpp, city_read).
// recompute_happiness (0x004bcff0) updates mood only for ordinary workers
// who do not resist, and only to happy, content, or unhappy (0, 1, or 2).
const CITIZEN_MOOD_OFFSET: usize = 0x108;
const CITIZEN_WORKER_TYPE_OFFSET: usize = 0x11c;

/// Counts and resource tradability flags needed from the scenario's BIQ data
/// (embedded in the save's `BIC ` payload, or falling back to
/// `Conquests/conquests.biq` for standard-rules saves) to walk `LEAD`'s
/// post-block dynamic arrays (`civ3/game/player.cpp:286-360`, 0x00559040) and
/// mask only tradable resources recomputed by `trade_net::recompute_resources`
/// (`civ3/game/trade_net.cpp:504-519`, 0x0057e450).
#[derive(Clone, Debug)]
pub struct BiqCounts {
    pub buildings: usize,
    pub unit_types: usize,
    pub resources: usize,
    pub spaceship_parts: usize,
    pub default_citizen: u32,
    /// Per-resource tradability (`Resource::luxury` or `Resource::strategic`,
    /// `civ3/game/biq/resource.cpp:80`). Non-tradable (bonus) resources are not
    /// touched by `trade_net::recompute_resources` and must survive round trip.
    pub tradable: Vec<bool>,
}

#[derive(Default)]
struct PartialBiq {
    buildings: Option<usize>,
    unit_types: Option<usize>,
    resources: Option<usize>,
    spaceship_parts: Option<usize>,
    default_citizen: Option<u32>,
    tradable: Option<Vec<bool>>,
}

/// Walks a BIQ stream structurally from its 4-byte `BIC `/`BICX`/`BICQ` magic
/// through every `<tag><count><len+payload>...` section (`civ3/game/biq/scenario_file.cpp:437-477`).
fn parse_biq_stream(biq: &[u8]) -> Option<PartialBiq> {
    if biq.len() < 4 || !matches!(&biq[..4], b"BIC " | b"BICX" | b"BICQ") {
        return None;
    }
    let mut out = PartialBiq::default();
    let mut pos = 4usize;
    let mut major: u32 = 12;
    while pos + 8 <= biq.len() {
        let tag: [u8; 4] = biq[pos..pos + 4].try_into().ok()?;
        pos += 4;
        if &tag == b"FLAV" {
            // FLAV has no per-record length prefix (`civ3/game/biq/flavor.cpp:338-361`):
            // u32 version, u32 count, then count * (u32 version + name[256] + u32 rel_count + 4*rel_count).
            if pos + 8 > biq.len() {
                return None;
            }
            let _ver = save::u32_at(biq, pos);
            let fcount = i32::from_le_bytes(biq[pos + 4..pos + 8].try_into().ok()?);
            pos += 8;
            if fcount < 0 {
                return None;
            }
            for _ in 0..fcount {
                if pos + 4 + 256 + 4 > biq.len() {
                    return None;
                }
                let rel_count = i32::from_le_bytes(biq[pos + 4 + 256..pos + 4 + 256 + 4].try_into().ok()?);
                if rel_count < 0 {
                    return None;
                }
                pos = pos.checked_add(4 + 256 + 4)?.checked_add(4 * (rel_count as usize))?;
                if pos > biq.len() {
                    return None;
                }
            }
            continue;
        }
        if &tag == b"CULT" && major < 4 {
            pos = pos.checked_add(8)?;
            if pos + 4 > biq.len() {
                return None;
            }
        }
        let count = i32::from_le_bytes(biq[pos..pos + 4].try_into().ok()?);
        pos += 4;
        if count < 0 {
            return None;
        }
        let count = count as usize;
        match &tag {
            b"BLDG" => out.buildings = Some(count),
            b"PRTO" => out.unit_types = Some(count),
            b"CTZN" => out.default_citizen = Some(0),
            b"GOOD" => {
                out.resources = Some(count);
                out.tradable = Some(Vec::with_capacity(count));
            }
            _ => {}
        }
        for i in 0..count {
            if pos + 4 > biq.len() {
                return None;
            }
            let len = i32::from_le_bytes(biq[pos..pos + 4].try_into().ok()?);
            pos += 4;
            if len < 0 {
                return None;
            }
            let len = len as usize;
            let end = pos.checked_add(len)?;
            if end > biq.len() {
                return None;
            }
            let payload = &biq[pos..end];
            if &tag == b"VER#" && i == 0 && payload.len() >= 12 {
                // VER# record: header_len(4) / unknown(4) / major(4) ... check major at +8
                major = save::u32_at(payload, 8);
            } else if &tag == b"RULE" && i == 0 && payload.len() >= 0x64 {
                // RULE payload: city_level_names (0x60) + spaceship_part_count (4),
                // clamped to 0..=100 (`civ3/game/biq/game_rules.cpp:311-319`).
                let raw = i32::from_le_bytes(payload[0x60..0x64].try_into().ok()?);
                out.spaceship_parts = Some(raw.clamp(0, 100) as usize);
            } else if &tag == b"CTZN" && payload.len() >= 4 && save::u32_at(payload, 0) != 0 {
                // scenario_file.cpp takes the last citizen kind with is_default set.
                out.default_citizen = Some(i as u32);
            } else if &tag == b"GOOD" && payload.len() >= 0x3c {
                // GOOD payload: name[24] (0x00) + civilopedia_entry[32] (0x18) + type (0x38).
                // Type 1 = luxury, 2 = strategic; 0 = bonus (not tradable).
                let kind = i32::from_le_bytes(payload[0x38..0x3c].try_into().ok()?);
                if let Some(v) = out.tradable.as_mut() {
                    v.push(kind == 1 || kind == 2);
                }
            }
            pos = end;
        }
    }
    Some(out)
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
    let parsed = parse_biq_stream(&biq).ok_or_else(|| format!("{}: malformed BIQ stream", path.display()))?;
    let resources = parsed.resources.ok_or_else(|| format!("{}: no GOOD", path.display()))?;
    let tradable = parsed.tradable.filter(|v| v.len() == resources).ok_or_else(|| format!("{}: truncated GOOD", path.display()))?;
    Ok(BiqCounts {
        buildings: parsed.buildings.ok_or_else(|| format!("{}: no BLDG", path.display()))?,
        unit_types: parsed.unit_types.ok_or_else(|| format!("{}: no PRTO", path.display()))?,
        resources,
        spaceship_parts: parsed.spaceship_parts.ok_or_else(|| format!("{}: no RULE", path.display()))?,
        default_citizen: parsed.default_citizen.ok_or_else(|| format!("{}: no CTZN", path.display()))?,
        tradable,
    })
}

fn counts_for_save(data: &[u8], recs: &[Record], defaults: &BiqCounts) -> BiqCounts {
    // The save's first DataIO record is `"BIC "` (`civ3/game/biq/saved_scenario.cpp:3-5`),
    // whose first 4 payload bytes hold `biq_size`, followed immediately by the BIQ stream.
    let parsed = recs
        .iter()
        .find(|r| r.tag == *b"BIC " && r.size >= 4)
        .and_then(|bic| {
            let biq_size = save::u32_at(data, bic.at + 8) as usize;
            let start = bic.at.checked_add(8)?.checked_add(bic.size)?;
            let end = start.checked_add(biq_size)?;
            (end <= data.len()).then(|| &data[start..end]).and_then(parse_biq_stream)
        });
    let Some(p) = parsed else {
        return defaults.clone();
    };
    let (resources, tradable) = match (p.resources, p.tradable) {
        (Some(n), Some(v)) if v.len() == n => (n, v),
        _ => (defaults.resources, defaults.tradable.clone()),
    };
    BiqCounts {
        buildings: p.buildings.unwrap_or(defaults.buildings),
        unit_types: p.unit_types.unwrap_or(defaults.unit_types),
        resources,
        spaceship_parts: p.spaceship_parts.unwrap_or(defaults.spaceship_parts),
        default_citizen: p.default_citizen.unwrap_or(defaults.default_citizen),
        tradable,
    }
}

/// Validates and walks an `RPLS` record starting at `at` (`civ3/game/replay.cpp:320-405`):
/// `"RPLS"` + `u32 turn_count`, followed by `turn_count` `RPLT` records (each `"RPLT"`
/// + `u32 size` + `size` bytes + `u32 entry_count` + `entry_count` `RPLE` records,
/// each `"RPLE"` + `u32 size` + `size` bytes + NUL-terminated text). Returns the byte
/// offset immediately after the last turn if the structure is completely valid.
fn walk_rpls(buf: &[u8], at: usize) -> Option<usize> {
    if at + 8 > buf.len() || &buf[at..at + 4] != b"RPLS" {
        return None;
    }
    let turns = save::u32_at(buf, at + 4) as usize;
    let mut cur = at + 8;
    for _ in 0..turns {
        if cur + 8 > buf.len() || &buf[cur..cur + 4] != b"RPLT" {
            return None;
        }
        let turn_size = save::u32_at(buf, cur + 4) as usize;
        cur = cur.checked_add(8)?.checked_add(turn_size)?;
        if cur + 4 > buf.len() {
            return None;
        }
        let entries = save::u32_at(buf, cur) as usize;
        cur += 4;
        for _ in 0..entries {
            if cur + 8 > buf.len() || &buf[cur..cur + 4] != b"RPLE" {
                return None;
            }
            let entry_size = save::u32_at(buf, cur + 4) as usize;
            cur = cur.checked_add(8)?.checked_add(entry_size)?;
            let nul = buf.get(cur..)?.iter().position(|&b| b == 0)?;
            cur = cur.checked_add(nul + 1)?;
        }
    }
    Some(cur)
}

/// Finds the unique structurally valid `RPLS` record in `buf`. Replay entry text
/// containing the literal bytes `"RPLS"` cannot pass `walk_rpls` + post-`RPLS`
/// boundary validation.
fn find_rpls_record(buf: &[u8]) -> Result<usize, String> {
    let mut matches = Vec::new();
    let mut pos = 0usize;
    while pos + 8 <= buf.len() {
        let Some(rel) = buf[pos..].windows(4).position(|w| w == b"RPLS") else {
            break;
        };
        let cand = pos + rel;
        if let Some(end) = walk_rpls(buf, cand) {
            // After RPLS (`save_body.cpp:367-388`) comes either the network queue
            // (`u32 count` followed by `NETQ` or `PEER` when count == 0), one of the
            // trailing building lists (`AIBS`/`VLOC`/`RADT`/`OUTP`/`IDLS`), or EOF.
            let tail_ok = end == buf.len()
                || (end + 8 <= buf.len() && &buf[end + 4..end + 8] == b"NETQ")
                || (end + 8 <= buf.len() && save::u32_at(buf, end) == 0 && &buf[end + 4..end + 8] == b"PEER")
                || (end + 4 <= buf.len() && matches!(&buf[end..end + 4], b"PEER" | b"AIBS" | b"VLOC" | b"RADT" | b"OUTP" | b"IDLS"));
            if tail_ok {
                matches.push(cand);
            }
        }
        pos = cand + 1;
    }
    match matches.as_slice() {
        [only] => Ok(*only),
        [] => Err("no structurally valid RPLS record found".into()),
        _ => Err(format!("ambiguous RPLS records at {matches:#x?}")),
    }
}

/// Strips the 17-byte empty turn-0 `RPLT` record that `replay::read` prepends on
/// load, verifying that `RPLS`'s turn count rose by exactly 1 and the prepended
/// bytes are exactly `EMPTY_RPLT`. Every remaining turn and entry is left intact.
fn strip_rpls_prepend(orig: &[u8], resaved: &mut Vec<u8>) -> Result<(), String> {
    let idx_a = find_rpls_record(orig).map_err(|e| format!("original save: {e}"))?;
    let idx_b = find_rpls_record(resaved).map_err(|e| format!("resaved file: {e}"))?;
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

/// Locates and clears ONLY the tradable-resource entries of `Player::unknown_1614`
/// (`0x60 * resources` bytes) and `Player::spare_resources` (`resources` bytes)
/// for active players (`1..32` in `Game::player_bits`) in each `LEAD` (`0x159c`)
/// record's post-block arrays (`civ3/game/player.cpp:286-360`, 0x00559040).
/// Non-tradable (bonus) resources and inactive players are skipped by
/// `trade_net::recompute_resources` (`civ3/game/trade_net.cpp:504-519`, 0x0057e450)
/// and therefore stay compared byte-for-byte.
///
/// Asserts that walking each `LEAD`'s post-block layout lands directly on its
/// `CULT` (`0x10`) sub-record so a layout shift fails loudly instead of masking
/// unrelated bytes.
fn clear_lead_resource_arrays(a: &mut [u8], b: &mut [u8], recs: &[Record], counts: &BiqCounts, player_bits: u32) -> Result<(), String> {
    const LEAD_SIZE: usize = 0x159c;
    const LANDMASS_COUNT_OFF: usize = 0x19c - 0x1c;
    const ARRAYS_ALLOCATED_OFF: usize = 0x11b4 - 0x1c;
    for r in recs {
        if r.tag != *b"LEAD" || r.size != LEAD_SIZE {
            continue;
        }
        let data = r.at + 8;
        let id_a = i32::from_le_bytes(a[data..data + 4].try_into().unwrap());
        let id_b = i32::from_le_bytes(b[data..data + 4].try_into().unwrap());
        let lm_a = i32::from_le_bytes(a[data + LANDMASS_COUNT_OFF..data + LANDMASS_COUNT_OFF + 4].try_into().unwrap());
        let lm_b = i32::from_le_bytes(b[data + LANDMASS_COUNT_OFF..data + LANDMASS_COUNT_OFF + 4].try_into().unwrap());
        let alloc_a = a[data + ARRAYS_ALLOCATED_OFF];
        let alloc_b = b[data + ARRAYS_ALLOCATED_OFF];
        if id_a != id_b || lm_a != lm_b || alloc_a != alloc_b || lm_a < 0 {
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
        let active_player = (1..32).contains(&id_a) && (player_bits & (1u32 << (id_a as u32))) != 0;
        if alloc_a != 0 && active_player && start_a == start_b && len_a == len_b {
            let spare_base = start_a + 0x60 * counts.resources;
            for (g, &is_tradable) in counts.tradable.iter().enumerate() {
                if !is_tradable {
                    continue;
                }
                for other in 1u32..32 {
                    if (player_bits & (1u32 << other)) == 0 {
                        continue;
                    }
                    let off = start_a + (g * 32 + other as usize) * 3;
                    a[off..off + 3].fill(0);
                    b[off..off + 3].fill(0);
                }
                a[spare_base + g] = 0;
                b[spare_base + g] = 0;
            }
        }
    }
    Ok(())
}

fn check_tile_unit_slots(a: &mut [u8], b: &mut [u8], recs: &mut Vec<Record>) -> Result<(), String> {
    // map_world_write (0x005d9410) writes the landmass count, WMAP fields (height at +4,
    // width at +0x18), and WCHR fields before the TILE records in map order.
    let Some(world) = recs.iter().find(|r| r.tag == *b"WRLD" && r.size == 0xa4) else {
        return Err("no WRLD(0xa4) map dimensions found".into());
    };
    let width = save::u32_at(a, world.at + 8 + 0x18);
    let height = save::u32_at(a, world.at + 8 + 4);
    let half_width = width / 2;
    let tile_count = half_width.checked_mul(height).filter(|n| (1..=0xffff).contains(n))
        .ok_or_else(|| format!("invalid WRLD map dimensions {width}x{height}"))?;
    let mut expected = vec![-1; tile_count as usize];
    for (slot, r) in recs.iter().filter(|r| r.tag == *b"UNIT" && r.size == 0x1d8).enumerate() {
        let x = save::u32_at(a, r.at + 8 + UNIT_X_OFFSET);
        let y = save::u32_at(a, r.at + 8 + UNIT_Y_OFFSET);
        let index = half_width.wrapping_mul(y).wrapping_add((x & 0xffff) / 2) & 0xffff;
        let head = expected.get_mut(index as usize)
            .ok_or_else(|| format!("UNIT slot {slot} has coordinates outside the map: {x}, {y}"))?;
        *head = slot as i32;
    }
    let mut at = world.at + 8 + world.size;
    let expect_record = |a: &[u8], b: &[u8], at: &mut usize, tag: &[u8; 4], size: usize| {
        let end = *at + 8 + size;
        let valid = |bytes: &[u8]| {
            end <= bytes.len() && &bytes[*at..*at + 4] == tag && save::u32_at(bytes, *at + 4) as usize == size
        };
        if !valid(a) || !valid(b) {
            return Err(format!("expected {}({size:#x}) at {at:#x}", String::from_utf8_lossy(tag)));
        }
        *at = end;
        Ok(())
    };
    expect_record(a, b, &mut at, b"WRLD", 0x34)?;
    let tile_start = at;
    // tile_write (0x005d9cf0) writes four fixed saved ranges per tile.
    const TILE_BLOCKS: [(usize, usize); 4] = [(0, 0x24), (0x2c, 0xc), (0x40, 4), (0x4c, 0x80)];
    const TILE_SIZE: usize = 0x4c + 8 + 0x80;
    for (index, head) in expected.into_iter().enumerate() {
        let off = at + 8 + TILE_UNIT_OFFSET;
        for (_, size) in TILE_BLOCKS {
            expect_record(a, b, &mut at, b"TILE", size)?;
        }
        let old = save::u32_at(a, off) as i32;
        let new = save::u32_at(b, off) as i32;
        if new != head || (old >= 0) != (head >= 0) || old < -1 {
            return Err(format!("TILE: tile {index} unit slot {old} became {new}, expected {head}"));
        }
        a[off..off + 4].fill(0);
        b[off..off + 4].fill(0);
    }
    // The generic savediff scanner can see a TILE header in a city name.
    // Only let the unset-byte masks use addresses inside the actual map.
    recs.retain(|r| r.tag != *b"TILE" || ((tile_start..at).contains(&r.at) &&
        TILE_BLOCKS.contains(&((r.at - tile_start) % TILE_SIZE, r.size))));
    Ok(())
}

fn clear_roundtrip_diffs(a: &mut [u8], b: &mut [u8], recs: &[Record], defaults: &BiqCounts) -> Result<(), String> {
    if a.len() > HEADER_GUID.1 {
        a[HEADER_GUID.0..=HEADER_GUID.1].fill(0);
        b[HEADER_GUID.0..=HEADER_GUID.1].fill(0);
    }
    let Some(game_rec) = recs.iter().find(|r| r.tag == *b"GAME" && r.size == 0x350) else {
        return Err("no GAME(0x350) record found".into());
    };
    let player_bits_a = save::u32_at(a, game_rec.at + 8 + GAME_PLAYER_BITS_OFFSET);
    let player_bits_b = save::u32_at(b, game_rec.at + 8 + GAME_PLAYER_BITS_OFFSET);
    let player_bits = if player_bits_a == player_bits_b { player_bits_a } else { 0 };
    let counts = counts_for_save(a, recs, defaults);

    let selected_b = recs.iter().filter(|r| {
        r.tag == *b"UNIT" && r.size == 0x1d8 && b[r.at + 8 + UNIT_SELECTED_OFFSET] == 1
    }).count();

    for r in recs {
        if let Some((_, _, ranges)) = ROUNDTRIP_RANGES.iter().find(|(t, s, _)| **t == r.tag && *s == r.size) {
            for (lo, hi) in *ranges {
                a[r.at + 8 + lo..=r.at + 8 + hi].fill(0);
                b[r.at + 8 + lo..=r.at + 8 + hi].fill(0);
            }
        }
        if r.tag == *b"GAME" && r.size == 0x350 {
            let nonce_off = r.at + 8 + GAME_NONCE_OFFSET;
            if save::u32_at(a, nonce_off) < GAME_NONCE_BOUND && save::u32_at(b, nonce_off) < GAME_NONCE_BOUND {
                a[nonce_off..nonce_off + 4].fill(0);
                b[nonce_off..nonce_off + 4].fill(0);
            }
            let flags_a = save::u32_at(a, r.at + 8 + GAME_FLAGS_OFFSET);
            let flags_b = save::u32_at(b, r.at + 8 + GAME_FLAGS_OFFSET);
            if flags_a == flags_b && (flags_a & KEEP_RANDOM_STATE) == 0 {
                let off = r.at + 8 + GAME_RANDOM_OFFSET;
                a[off..off + 4].fill(0);
                b[off..off + 4].fill(0);
            }
        } else if r.tag == *b"UNIT" && r.size == 0x1d8 {
            let off = r.at + 8 + UNIT_SELECTED_OFFSET;
            if a[off] <= 1 && b[off] <= 1 && selected_b <= 1 {
                a[off] = 0;
                b[off] = 0;
            }
        } else if r.tag == *b"CTZN" && r.size == 0x12c {
            let data = r.at + 8;
            let kind = data + CITIZEN_WORKER_TYPE_OFFSET;
            let mood = data + CITIZEN_MOOD_OFFSET;
            if a[data] == 0 && b[data] == 0 &&
                save::u32_at(a, kind) == counts.default_citizen &&
                save::u32_at(b, kind) == counts.default_citizen &&
                save::u32_at(b, mood) <= 2
            {
                a[mood..mood + 4].fill(0);
                b[mood..mood + 4].fill(0);
            }
        }
    }
    clear_lead_resource_arrays(a, b, recs, &counts, player_bits)
}

/// Compares an original saved game against its immediately resaved copy.
/// Returns `Ok(None)` when equal outside the documented round-trip exclusions
/// and unset heap bytes, or `Ok(Some(report))` describing what differs.
pub fn compare_bytes(mut orig: Vec<u8>, mut resaved: Vec<u8>, defaults: &BiqCounts, verbose: bool) -> Result<Option<String>, String> {
    strip_rpls_prepend(&orig, &mut resaved)?;
    if orig.len() != resaved.len() {
        return Ok(Some(format!(
            "the files differ in size after RPLS normalization: {} and {} bytes",
            orig.len(),
            resaved.len()
        )));
    }
    let mut recs = save::records(&orig, &resaved);
    if let Err(e) = check_tile_unit_slots(&mut orig, &mut resaved, &mut recs) {
        return Ok(Some(e));
    }
    save::clear_unset(&mut orig, &recs);
    save::clear_unset(&mut resaved, &recs);
    if let Err(e) = clear_roundtrip_diffs(&mut orig, &mut resaved, &recs, defaults) {
        return Ok(Some(e));
    }
    let report = save::format_diff(&orig, &resaved, &recs, verbose);
    if report.is_empty() { Ok(None) } else { Ok(Some(report)) }
}

pub fn compare(orig_path: &Path, resaved_path: &Path, defaults: &BiqCounts, verbose: bool) -> Result<Option<String>, String> {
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
        match compare(&orig, &resaved, &defaults, verbose) {
            Ok(None) => {}
            Ok(Some(diff)) => {
                eprintln!("FAIL {stem}: saved data differs\n{diff}");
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

    fn defaults() -> BiqCounts {
        BiqCounts {
            buildings: 2,
            unit_types: 2,
            resources: 2,
            spaceship_parts: 1,
            default_citizen: 0,
            // resource 0 = tradable (luxury/strategic), resource 1 = non-tradable (bonus)
            tradable: vec![true, false],
        }
    }

    fn find_bytes(haystack: &[u8], needle: &[u8]) -> Option<usize> {
        haystack.windows(needle.len()).position(|w| w == needle)
    }

    fn push_rec(buf: &mut Vec<u8>, tag: &[u8; 4], data: &[u8]) {
        buf.extend_from_slice(tag);
        buf.extend_from_slice(&(data.len() as u32).to_le_bytes());
        buf.extend_from_slice(data);
    }

    /// Minimal synthetic save with header, GAME(0x350), TILE(0x24), two UNIT(0x1d8),
    /// LEAD(0x159c)+arrays+CULT(0x10), and RPLS (including an RPLE whose text contains "RPLS").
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
        // Players 1 and 2 are active.
        game[GAME_PLAYER_BITS_OFFSET..GAME_PLAYER_BITS_OFFSET + 4].copy_from_slice(&0b110u32.to_le_bytes());
        push_rec(&mut s, b"GAME", &game);

        let mut world = [0; 0xa4];
        world[4] = 1; // height, little-endian
        world[0x18] = 2; // width, little-endian
        push_rec(&mut s, b"WRLD", &world);
        push_rec(&mut s, b"WRLD", &[0; 0x34]);
        let mut tile = vec![0u8; 0x24];
        tile[TILE_UNIT_OFFSET..TILE_UNIT_OFFSET + 4].copy_from_slice(&5i32.to_le_bytes());
        push_rec(&mut s, b"TILE", &tile);
        push_rec(&mut s, b"TILE", &[0; 0xc]);
        push_rec(&mut s, b"TILE", &[0; 4]);
        push_rec(&mut s, b"TILE", &[0; 0x80]);

        let mut unit0 = vec![0u8; 0x1d8];
        unit0[UNIT_SELECTED_OFFSET] = 0;
        push_rec(&mut s, b"UNIT", &unit0);
        let mut unit1 = vec![0u8; 0x1d8];
        unit1[UNIT_SELECTED_OFFSET] = 0;
        push_rec(&mut s, b"UNIT", &unit1);
        // A valid city name can contain bytes that look like a TILE header.
        let mut city = [0; 0x88];
        city[..5].copy_from_slice(b"TILE$");
        push_rec(&mut s, b"CITY", &city);

        let mut lead = vec![0u8; 0x159c];
        lead[0..4].copy_from_slice(&1i32.to_le_bytes()); // Player::id = 1 (active)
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

        // RPLS with 1 turn containing an RPLE whose text literally mentions "RPLS"
        s.extend_from_slice(b"RPLS");
        s.extend_from_slice(&1u32.to_le_bytes());
        s.extend_from_slice(b"RPLT");
        s.extend_from_slice(&5u32.to_le_bytes());
        s.extend_from_slice(&[1, 0, 0, 0, 1]);
        s.extend_from_slice(&1u32.to_le_bytes()); // 1 RPLE entry
        s.extend_from_slice(b"RPLE");
        s.extend_from_slice(&10u32.to_le_bytes());
        s.extend_from_slice(&[0u8; 10]);
        s.extend_from_slice(b"City RPLS founded!\0");
        s
    }

    fn prepend_rplt(orig: &[u8]) -> Vec<u8> {
        let mut out = orig.to_vec();
        let idx = find_rpls_record(&out).unwrap();
        let cnt = save::u32_at(&out, idx + 4);
        out[idx + 4..idx + 8].copy_from_slice(&(cnt + 1).to_le_bytes());
        out.splice(idx + 8..idx + 8, EMPTY_RPLT);
        out
    }

    #[test]
    fn accepts_expected_roundtrip_changes_and_rejects_state_corruption() {
        let defs = defaults();
        let orig = synthetic_save(false);
        let mut resaved = prepend_rplt(&orig);
        // Allowed changes: GUID, save_nonce (< 1024), random (since !keep_random), play_time,
        // compacted TILE::unit (slot 1 on the stack of two units), at most one UNIT::selected toggle,
        // and tradable resource (good 0) for active player (other = 1).
        resaved[0x0e] ^= 0xff;
        let game = find_bytes(&resaved, b"GAME").unwrap() + 8;
        resaved[game..game + 4].copy_from_slice(&512u32.to_le_bytes());
        resaved[game + GAME_RANDOM_OFFSET] ^= 0xaa;
        resaved[game + 0x254] ^= 0x77;
        let tile = find_bytes(&resaved, b"TILE").unwrap() + 8;
        resaved[tile + TILE_UNIT_OFFSET..tile + TILE_UNIT_OFFSET + 4].copy_from_slice(&1i32.to_le_bytes());
        let unit0 = find_bytes(&resaved, b"UNIT").unwrap() + 8;
        let unit1 = unit0 + 0x1d8 + 8;
        resaved[unit0 + UNIT_SELECTED_OFFSET] = 1;
        let lead = find_bytes(&resaved, b"LEAD").unwrap() + 8;
        let res_at = lead + 0x159c + 32 * 4 + 36;
        // Good 0 (tradable), other player 1 (active): offset (0 * 32 + 1) * 3 = 3, plus spare[0]
        resaved[res_at + 3] ^= 1;
        resaved[res_at + 0x60 * 2] ^= 1;
        assert_eq!(compare_bytes(orig.clone(), resaved.clone(), &defs, false).unwrap(), None);

        // Corrupting a NON-TRADABLE resource (good 1) spare_resources must fail!
        let mut bad_bonus = resaved.clone();
        bad_bonus[res_at + 0x60 * 2 + 1] ^= 1;
        let diff = compare_bytes(orig.clone(), bad_bonus, &defs, false).unwrap().expect("must fail");
        assert!(diff.contains("outside the records found: 1 bytes"), "{diff}");

        // Out-of-range save_nonce (>= 1024) must fail!
        let mut bad_nonce = resaved.clone();
        bad_nonce[game..game + 4].copy_from_slice(&0xffff_ffffu32.to_le_bytes());
        let diff = compare_bytes(orig.clone(), bad_nonce, &defs, false).unwrap().expect("must fail");
        assert!(diff.contains("GAME:"), "{diff}");

        // A valid slot holding the wrong unit (the first of the two) must fail.
        let mut bad_slot = resaved.clone();
        bad_slot[tile + TILE_UNIT_OFFSET..tile + TILE_UNIT_OFFSET + 4].copy_from_slice(&0i32.to_le_bytes());
        let diff = compare_bytes(orig.clone(), bad_slot, &defs, false).unwrap().expect("must fail");
        assert!(diff.contains("TILE:"), "{diff}");

        // Selecting BOTH units simultaneously must fail!
        let mut bad_sel = resaved.clone();
        bad_sel[unit1 + UNIT_SELECTED_OFFSET] = 1;
        let diff = compare_bytes(orig.clone(), bad_sel, &defs, false).unwrap().expect("must fail");
        assert!(diff.contains("UNIT:"), "{diff}");

        // Corrupting an unexcluded GAME field (e.g. unit_count at +0x18) must fail.
        let mut bad = resaved.clone();
        bad[game + 0x18] ^= 1;
        let diff = compare_bytes(orig.clone(), bad, &defs, false).unwrap().expect("must fail");
        assert!(diff.contains("GAME:"), "{diff}");

        // Changing TILE::unit from occupied (5) to empty (-1) must fail.
        let mut bad_tile = resaved.clone();
        bad_tile[tile + TILE_UNIT_OFFSET..tile + TILE_UNIT_OFFSET + 4].copy_from_slice(&(-1i32).to_le_bytes());
        let diff = compare_bytes(orig.clone(), bad_tile, &defs, false).unwrap().expect("must fail");
        assert!(diff.contains("TILE:"), "{diff}");

        // Corrupting LEAD building_counts (just before resource arrays) must fail.
        let mut bad_lead = resaved;
        bad_lead[res_at - 1] ^= 1;
        let diff = compare_bytes(orig, bad_lead, &defs, false).unwrap().expect("must fail");
        assert!(diff.contains("outside the records found: 1 bytes"), "{diff}");
    }

    #[test]
    fn enforces_random_seed_when_keep_random_state_is_set() {
        let defs = defaults();
        let orig = synthetic_save(true);
        let mut resaved = prepend_rplt(&orig);
        let tile = find_bytes(&resaved, b"TILE").unwrap() + 8 + TILE_UNIT_OFFSET;
        resaved[tile..tile + 4].copy_from_slice(&1i32.to_le_bytes());
        let game = find_bytes(&resaved, b"GAME").unwrap() + 8;
        resaved[game + GAME_RANDOM_OFFSET] ^= 1;
        let diff = compare_bytes(orig, resaved, &defs, false).unwrap().expect("must fail");
        assert!(diff.contains("GAME:") && diff.contains("0x40"), "{diff}");
    }
}
