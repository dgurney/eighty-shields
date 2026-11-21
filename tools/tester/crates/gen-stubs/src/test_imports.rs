//! Imports stubbed otherwise for some overrides' tests, by the override's
//! name, as the stub or as a function of the places of the named globals (civ3_names.h) that
//! makes it: _lock's EnterCriticalSection, so that a copy of another function that takes it is
//! refused rather than stubbed unawares.

use crate::consts::*;
use crate::files_stubs;
use crate::guest::*;
use crate::helpers::*;
use crate::marks::text;
use crate::tables::{ImportStub, Tables};

fn text_stubs() -> Vec<(&'static str, ImportStub)> {
    text::import_stub_bodies(LAST_ERROR)
        .into_iter()
        .map(|(name, body, nargs)| (name, ImportStub::Fixed(g(nargs, body).unrecorded())))
        .collect()
}

/// PtInRect(rect, point by value) as Windows answers it: whether the point is in the rectangle,
/// its right and bottom edges out.
pub(crate) fn pt_in_rect() -> Guest {
    g(3, l(&[
        "mov eax, dword ptr [esp+4]", "mov ecx, dword ptr [esp+8]", "cmp ecx, dword ptr [eax]", "jl 1f",
        "cmp ecx, dword ptr [eax+8]", "jge 1f", "mov ecx, dword ptr [esp+12]", "cmp ecx, dword ptr [eax+4]", "jl 1f",
        "cmp ecx, dword ptr [eax+12]", "jge 1f", "mov eax, 1", "ret 12", "1:", "xor eax, eax", "ret 12",
    ]))
}

/// The campaigns' record's tests (hall_of_fame.rs) list a folder with FindFirstFileA's wildcards, as
/// the platform's directory search does, and find files along the search path, as the platform's
/// attributes tell the hand-written one, as the text test's stubs do: a pattern without a wildcard
/// takes the text test's stubs, whose FindClose of that search does nothing, and one with them
/// files_stubs.rs's.
pub fn find_either() -> Vec<(&'static str, ImportStub)> {
    let generic = files_stubs::stub_bodies(LAST_ERROR, &RESULT);
    let whole = text::import_stub_bodies(LAST_ERROR);
    let first = cat(&[
        &l(&[
            "push eax", "mov eax, dword ptr [esp+8]", "91:", "mov dl, byte ptr [eax]", "test dl, dl", "jz 92f",
            "inc eax", "cmp dl, 0x2a", "je 93f", "cmp dl, 0x3f", "je 93f", "jmp 91b", "92:", "pop eax",
        ]),
        &whole[0].1,
        &l(&["93:", "pop eax"]),
        &generic.get(&"FindFirstFileA").unwrap().0,
    ]);
    let close = cat(&[
        &l(&["cmp dword ptr [esp+4], 0x5a5a", "jne 93f", "mov eax, 1", "ret 4", "93:"]),
        &generic.get(&"FindClose").unwrap().0,
    ]);
    vec![
        ("FindFirstFileA", ImportStub::Fixed(g(2, first).unrecorded())),
        ("FindClose", ImportStub::Fixed(g(1, close).unrecorded())),
    ]
}

pub(crate) fn test_imports(t: &mut Tables) {
    // The FLC decoder's test (flc.rs), the text test (text.rs) and the pcx test (pcx.rs) find their
    // files by their whole paths, along the search path, which the platform's attributes tell the
    // hand-written one. And a load, which maps its file along the search path. And the city screen's
    // art, which resolves its pictures and labels along it. The heap's test (heap.rs) has a process
    // heap and address space of its own, which heap's contribution brings.
    for test in ["flc", "text", "pcx", "load_game", "city_form_load_art"] {
        t.test_import(test, text_stubs());
    }
    t.test_import("_lock", vec![("EnterCriticalSection", ImportStub::Made(lock_race))]);
    // The animator's wait reads the performance counter until its time is past (animator_wait, 0x004f0010): the
    // counter of its world's block (marks::animator::COUNTER), which each read gives and then moves on by the block's
    // step, as a machine's counter moves on between two reads.
    let counter = crate::marks::animator::COUNTER;
    t.test_import("animator_wait", vec![("QueryPerformanceCounter", ImportStub::Fixed(g(1, l(&[
        "push ecx", "push edx", &format!("mov ecx, dword ptr [{counter:#x}]"), "mov edx, dword ptr [esp+12]",
        "mov eax, dword ptr [ecx]", "mov dword ptr [edx], eax", "mov eax, dword ptr [ecx+4]", "mov dword ptr [edx+4], eax",
        "mov eax, dword ptr [ecx+8]", "add dword ptr [ecx], eax", "adc dword ptr [ecx+4], 0", "mov eax, 1", "pop edx",
        "pop ecx", "ret 4",
    ]))))]);
    t.test_import("city_form_mouse_move", vec![("PtInRect", ImportStub::Fixed(pt_in_rect()))]);
    // The advisors' screens read their labels along the search path too, the AI's words on the diplomacy
    // screen their script, and a popup's script the picture of its #sprite word (pcx_image_size's mapped
    // file).
    for test in [
        "tech_tree_read_labels", "tech_tree_show", "trade_advisor_show", "science_advisor_show", "culture_advisor_show", "domestic_advisor_show",
        "military_advisor_show", "foreign_advisor_show", "advisor_advice", "advisor_quip", "foreign_advisor_word", "advisor_say",
        "advisor_say_key", "foreign_advice_text", "demographics_show", "wonders_screen_set_up", "wonders_screen_show",
        "diplomacy_form_print_ai_message", "game_start", "civilopedia_read", "civilopedia_show",
        "world_setup_load_art", "player_setup_load_art", "title_load_art", "popup_read_script",
        "improvement_art_load", "main_gui_load_art",
        // The Civilopedia's pages read their entry's text from the texts' file.
        "civilopedia_good_page", "civilopedia_government_page", "civilopedia_building_page",
        "civilopedia_unit_page",
        "civilopedia_entry_read_text", "civilopedia_concept_page", "civilopedia_invalid_page",
    ] {
        t.test_import(test, text_stubs());
    }
    // The pages of the Civilopedia's entries read their texts along it as well.
    for test in ["civilopedia_tech_page", "civilopedia_terrain_page", "civilopedia_worker_job_page"] {
        t.test_import(test, text_stubs());
    }
    for test in [
        "campaign_record_construct", "campaign_record_create", "campaign_record_reload", "campaign_record_add",
        "campaign_screen_init",
    ] {
        t.test_import(test, find_either());
    }
    // The tests whose copies read the game's folders from the registry (registry()).
    for test in [
        "civ3_folder", "ptw_folder", "scenario_civ3_folder", "scenario_ptw_folder", "scenario_find_folder",
        "scenario_resolve", "scenario_lists_fill", "scenario_screen_list", "scenario_screen_choose",
    ] {
        t.test_import(test, vec![
            ("RegOpenKeyExA", ImportStub::Made(registry_open)),
            ("RegQueryValueExA", ImportStub::Made(registry_query_value)),
            ("RegCloseKey", ImportStub::Made(registry_close)),
        ]);
    }
    // min_install's copy reads Min_Install, which the HLE's registry has no value of (hle/src/services.cpp):
    // the key opens, the value is not found.
    t.test_import("min_install", vec![
        ("RegOpenKeyExA", ImportStub::Fixed(g(5, l(&[
            "mov eax, dword ptr [esp+8]", "mov ecx, dword ptr [esp+20]", "mov dword ptr [ecx], eax", "xor eax, eax",
            "ret 20",
        ])).unrecorded())),
        ("RegQueryValueExA", ImportStub::Fixed(g(6, l(&["mov eax, 2", "ret 24"])).unrecorded())),
        ("RegCloseKey", ImportStub::Fixed(g(1, l(&["xor eax, eax", "ret 4"])).unrecorded())),
    ]);
    // The terrain's fixes' clock (map_terrain.rs): a year of today's, 2003 on, as every game's is, so that its
    // Extras chore runs. SYSTEMTIME is fully written by Windows. In particular, the advisors read its hour to
    // choose their sleeping quip.
    t.test_import("map_fix_terrain", vec![("GetLocalTime", ImportStub::Fixed(g(1, l(&[
        "mov eax, dword ptr [esp+4]", "push edx",
        &format!("mov edx, dword ptr [{THREAD_ID:#x}]"), "and edx, 31", "cmp edx, 24", "jb 3f",
        "sub edx, 24", "3:", "mov dword ptr [eax], 0x000b07ea",
        "mov dword ptr [eax+4], 0x00030002", "mov dword ptr [eax+8], edx",
        "mov dword ptr [eax+12], 0", "pop edx", "ret 4",
    ]))))]);
}
