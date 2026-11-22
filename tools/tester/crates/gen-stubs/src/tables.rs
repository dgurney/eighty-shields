//! The tables of guest functions, built in one fixed order: `Tables::base()` is everything up
//! to the first contribution's join, `finish()` the rest, with each contribution in its
//! place. A key written twice keeps the later write, so the order decides who owns a key.

use civ3_gen::util::OrdMap;

use crate::answers;
use crate::guest::*;
use crate::helpers::*;
use crate::late::POLICY_UI_STUBS;
use crate::marks::*;
use crate::stub_entries;
use crate::test_imports;
use crate::why::Why::{self, *};

/// An import stub of a test: as it is, or made of the places of the named globals.
#[derive(Clone)]
pub enum ImportStub {
    Fixed(Guest),
    Made(fn(&Places) -> Guest),
}

impl ImportStub {
    pub fn guest(&self, places: &Places) -> Guest {
        match self {
            ImportStub::Fixed(g) => g.clone(),
            ImportStub::Made(f) => f(places),
        }
    }
}

/// What a module adds to the tables, under a label (`ui.engine_windows`): a key of the tables'
/// fixed order, not a path of anything. `finish` puts each list at its label's place, so a
/// module says nothing of the order.
#[derive(Default)]
pub struct Contribution {
    pub module: &'static str,
    /// Its `stubs()`.
    pub game_stubs: Vec<(String, Guest)>,
    /// Its `callbacks()`, then its `list_callbacks()`.
    pub callbacks: Vec<(String, Guest)>,
    /// Its `imports()` that go to `Tables::import_stubs`.
    pub import_stubs: Vec<(String, Guest)>,
    /// By test: `loader_imports()`, heap's `import_stubs()`, and engine_window_pointer's
    /// `imports()` as "window_cursor_update".
    pub test_import_stubs: Vec<(String, Vec<(String, ImportStub)>)>,
}

#[derive(Default)]
pub struct Tables {
    /// The game functions stubbed, by entry. Complete without any contribution, since
    /// whether a function is stubbed or copied decides every test's closure.
    pub stubs: OrdMap<i64, String>,
    /// Why each of them is stubbed, by entry (why.rs).
    pub reasons: OrdMap<i64, Why>,
    /// Where each of them is declared: the call of `stub` or `stubs_list`, or the loop
    /// over a table of them.
    pub declared: OrdMap<i64, &'static std::panic::Location<'static>>,
    pub game_stubs: OrdMap<String, Guest>,
    pub callbacks: OrdMap<String, Guest>,
    pub import_stubs: OrdMap<String, Guest>,
    pub test_import_stubs: OrdMap<String, OrdMap<String, ImportStub>>,
    /// The callbacks generic_check wraps, sorted.
    pub generic_callbacks: Vec<String>,
}

fn take<T>(c: &mut [Contribution], module: &str, field: fn(&mut Contribution) -> &mut Vec<T>) -> Option<Vec<T>> {
    c.iter_mut().find(|c| c.module == module).map(|c| std::mem::take(field(c)))
}

impl Tables {
    pub(crate) fn game(&mut self, name: &str, g: Guest) {
        self.game_stubs.insert(name.to_string(), g);
    }

    pub(crate) fn callback(&mut self, name: &str, g: Guest) {
        self.callbacks.insert(name.to_string(), g);
    }

    pub(crate) fn import(&mut self, name: &str, g: Guest) {
        self.import_stubs.insert(name.to_string(), g);
    }

    /// A stub takes its reason where it is declared; an entry declared again takes
    /// the later name and reason.
    #[track_caller]
    pub(crate) fn stub(&mut self, entry: i64, name: &str, why: Why) {
        self.stubs.insert(entry, name.to_string());
        self.reasons.insert(entry, why);
        self.declared.insert(entry, std::panic::Location::caller());
    }

    #[track_caller]
    pub(crate) fn stubs_list(&mut self, entries: &[(i64, &str, Why)]) {
        for (entry, name, why) in entries {
            self.stub(*entry, name, *why);
        }
    }

    pub(crate) fn game_mut(&mut self, name: &str) -> &mut Guest {
        self.game_stubs.get_mut(&name.to_string()).unwrap_or_else(|| panic!("no game stub {name}"))
    }

    /// A test's stubs replace what it had.
    pub(crate) fn test_import(&mut self, test: &str, stubs: Vec<(&str, ImportStub)>) {
        let mut own = OrdMap::default();
        for (name, stub) in stubs {
            own.insert(name.to_string(), stub);
        }
        self.test_import_stubs.insert(test.to_string(), own);
    }

    fn join_game_stubs(&mut self, c: &mut [Contribution], module: &str) {
        for (name, g) in take(c, module, |c| &mut c.game_stubs).unwrap_or_default() {
            self.game_stubs.insert(name, g);
        }
    }

    fn join_callbacks(&mut self, c: &mut [Contribution], module: &str) {
        for (name, g) in take(c, module, |c| &mut c.callbacks).unwrap_or_default() {
            self.callbacks.insert(name, g);
        }
    }

    fn join_imports(&mut self, c: &mut [Contribution], module: &str) {
        for (name, g) in take(c, module, |c| &mut c.import_stubs).unwrap_or_default() {
            self.import_stubs.insert(name, g);
        }
    }

    fn join_test_imports(&mut self, c: &mut [Contribution], module: &str) {
        for (test, stubs) in take(c, module, |c| &mut c.test_import_stubs).unwrap_or_default() {
            let mut own = OrdMap::default();
            for (name, stub) in stubs {
                own.insert(name, stub);
            }
            self.test_import_stubs.insert(test, own);
        }
    }

    /// Everything before the first contribution's join.
    pub fn base() -> Tables {
        let mut t = Tables::default();
        crate::import_stubs::import_stubs(&mut t);
        test_imports::test_imports(&mut t);
        crate::callbacks::callbacks(&mut t);
        crate::game_stubs_0::game_stubs_0(&mut t);
        crate::game_stubs_1::game_stubs_1(&mut t);
        crate::game_stubs_2::game_stubs_2(&mut t);
        crate::late::late(&mut t);
        crate::jgl_stubs::jgl_stubs(&mut t);
        t
    }

    /// The rest of the tables, with `contributions` joined each at its place.
    pub fn finish(mut self, contributions: Vec<Contribution>) -> Tables {
        let mut c = contributions;
        // heap's import_stubs() come before all of these.
        self.join_test_imports(&mut c, "heap");
        self.join_callbacks(&mut c, "ui.engine_windows");
        self.join_callbacks(&mut c, "ui.engine_window_parts");
        self.join_callbacks(&mut c, "ui.engine_window_drawing");
        self.join_callbacks(&mut c, "ui.engine_leftovers");
        self.join_callbacks(&mut c, "ui.engine_window_pointer");
        self.join_callbacks(&mut c, "ui.engine_window_create");
        self.join_test_imports(&mut c, "ui.engine_window_pointer");
        self.join_test_imports(&mut c, "ui.engine_windows");
        self.join_callbacks(&mut c, "ui.drawing");
        self.join_callbacks(&mut c, "ui.engine_audio");
        self.join_callbacks(&mut c, "ui.engine_audio_policy");
        self.join_callbacks(&mut c, "ui.engine_fonts");
        self.join_callbacks(&mut c, "ui.engine_surface_text");
        self.join_callbacks(&mut c, "ui.engine_lines");
        self.join_callbacks(&mut c, "ui.advisor_spaceship");
        self.join_callbacks(&mut c, "ui.palace_view");
        self.join_callbacks(&mut c, "ui.player_setup");
        self.join_callbacks(&mut c, "ui.object_ends");
        self.join_test_imports(&mut c, "ui.advisor_spaceship");
        self.join_callbacks(&mut c, "ui.end_screens");
        self.join_test_imports(&mut c, "ui.end_screens");
        self.join_callbacks(&mut c, "ui.credits_draw");
        self.join_test_imports(&mut c, "ui.credits_draw");
        self.join_callbacks(&mut c, "ui.diplomacy_draw");
        self.join_callbacks(&mut c, "ui.engine_control_parts");
        self.join_callbacks(&mut c, "ui.mp_setup");
        // jgl.dll's window, its procedure, pumps, display modes, Present and fonts
        // (crates/gen-jgl/src/win32.rs): the Win32 functions they call, and the
        // methods of the exe's objects they call through vtables.
        self.join_imports(&mut c, "jgl.win32");
        self.join_test_imports(&mut c, "jgl.win32");
        self.join_callbacks(&mut c, "jgl.win32");
        // The window's draw (0x00602b30), which the popup's picture draw calls
        // first; no other tested function calls it.
        self.stub(0x00602b30, "form_draw_frame_parts", Output);
        self.game("form_draw_frame_parts", g(1, rl(&["ret 4"])).this().game());
        // What only the popup's layout and draw of its text call (0x00612b90,
        // 0x00613bb0): its choices' layout (0 or 7 for no rows, their members'),
        // the text's measure, whose end gives the lines' height, its draw of the
        // lines, which gives the y below them, and a picker's choice.
        // The text parameters' fill of a line (a UI stub, which writes nothing),
        // which copies the line where the popup's script reader's states read it
        // (marks::ui::engine_control_parts::SCRIPT_LINE_MARK before the global reader's line),
        // so that its '#' words reach the reader.
        self.game("process_text_snippet", g(2, rl(&["push eax", "push esi", "push edi", "mov esi, dword ptr [esp+16]",
            "mov edi, dword ptr [esp+20]", "test esi, esi", "jz 8f", "test edi, edi", "jz 8f",
            &format!("cmp dword ptr [esi-4], {:#x}", ui::engine_control_parts::SCRIPT_LINE_MARK), "jne 8f", "7:",
            "mov al, byte ptr [esi]", "mov byte ptr [edi], al", "inc esi", "inc edi", "test al, al", "jnz 7b", "8:",
            "pop edi", "pop esi", "pop eax", "ret"])).game());
        self.stub(0x006199c0, "popup_choices_measure", Output);
        self.game("popup_choices_measure", g(0, rl(&["and eax, 7", "cmp eax, 7", "je 1f", "xor eax, eax", "1:",
            "ret"])).this().game().returns(answers::one_of(&[0, 7],
            "the choices' members' layouts return 0, or 7 without rows")));
        self.stub(0x005ffab0, "surface_begin_text_measure", Output);
        self.game("surface_begin_text_measure", g(2, rl(&["ret 8"])).this().game());
        self.stub(0x005ffae0, "surface_append_text_measure", Output);
        self.game("surface_append_text_measure", g(1, rl(&["ret 4"])).this().game());
        self.stub(0x005ffbb0, "surface_end_text_measure", Output);
        self.game("surface_end_text_measure", g(0, rl(&["and eax, 0x1ff",
            "ret"])).this().game().returns(answers::span(0, 0x1ff, "the measured lines' height in pixels")));
        self.stub(0x005fd420, "surface_draw_paragraphs", Output);
        self.game("surface_draw_paragraphs", g(5, rl(&["and eax, 0x3ff",
            "ret 20"])).this().game().returns(answers::span(0, 0x3ff, "the y below the lines drawn")));
        self.stub(0x00621b40, "picker_selected_text", Answer);
        self.game("picker_selected_text", g(0, l(&[&format!("mov eax, dword ptr [{:#x}]",
            ui::engine_text::PICKER_ANSWER),
            "ret"])).this().game().returns(answers::pointer("a picker's selected row's name, or null", true)));
        self.join_callbacks(&mut c, "ui.engine_menus");
        self.join_callbacks(&mut c, "ui.engine_choice_draw");
        self.join_callbacks(&mut c, "ui.engine_list_box_draw");
        // The list box's press asks of Ctrl and then Shift (civ3/ui/list_box_input.cpp):
        // their states from other bits of the queue's results, so that both are
        // pressed in some states.
        for name in ["list_box_mouse_down", "list_box_slot_78"] {
            self.test_import(name, vec![("GetAsyncKeyState", ImportStub::Fixed(g(1, rl(&[
                "cmp dword ptr [esp+4], 0x10", "jne 1f", "shl eax, 7", "1:", "and eax, 0x8001", "movsx eax, ax", "ret 4",
            ]))))]);
        }
        // The context menu's press and release ask PtInRect of their rectangle.
        let pt_in_rect = test_imports::pt_in_rect();
        for name in ["context_menu_mouse_down", "context_menu_mouse_up"] {
            self.test_import(name, vec![("PtInRect", ImportStub::Fixed(pt_in_rect.clone()))]);
        }
        // The picker's field's press asks it of its own area.
        self.test_import("picker_field_press", vec![("PtInRect", ImportStub::Fixed(pt_in_rect))]);
        self.join_callbacks(&mut c, "ui.engine_picker");
        self.join_callbacks(&mut c, "ui.engine_check_box_form");
        self.join_callbacks(&mut c, "ui.city_screen");
        self.join_imports(&mut c, "ui.engine_lines");
        self.join_imports(&mut c, "ui.engine_edit_field_input");
        self.join_imports(&mut c, "ui.engine_movies");
        self.join_game_stubs(&mut c, "ui.engine_movies");
        self.join_game_stubs(&mut c, "ui.engine_window_parts");
        self.stubs_list(stub_entries::ENGINE_WINDOW_PARTS);
        self.stubs_list(stub_entries::ADVISOR_TREE_TRADE);
        self.stubs_list(&[
            (0x00626980, "pump_keyboard", Host), (0x006269e0, "pump_mouse", Host),
        ]);
        self.import("?CreateDevice@CImmDevice@@SAPAV1@PAUHINSTANCE__@@PAUHWND__@@@Z", g(2, l(&["xor eax, eax",
            "ret"])).unrecorded());
        self.import("??0CImmProject@@QAE@XZ", g(0, l(&["mov eax, ecx", "ret"])).this().returns(answers::this("")));
        for (export, nargs) in [("??1CImmProject@@QAE@XZ", 0),
                                ("?CreateEffect@CImmProject@@QAEPAVCImmCompoundEffect@@PBDPAVCImmDevice@@K@Z", 3),
                                ("?OpenFile@CImmProject@@QAEHPBDPAVCImmDevice@@@Z", 2),
                                ("?Start@CImmProject@@QAEHPBDKKPAVCImmDevice@@@Z", 4),
                                ("?Stop@CImmProject@@QAEHPBD@Z", 1)] {
            self.import(export, g(nargs, l(&["xor eax, eax", &ret_n(nargs * 4)])).this()
                .returns(answers::one_of(&[0], "the platform has no IFC project capability")));
        }
        self.join_imports(&mut c, "ui.drawing");
        self.import("GetProcAddress", g(2, rl(&["ret 8"])));
        self.import("MapVirtualKeyA", g(2, rl(&["ret 8"])));
        self.import("GetSystemMetrics", g(1, rl(&["and eax, 1", "ret 4"])));
        self.import("GetForegroundWindow", g(0, rl(&["and eax, 1", "ret"])));
        self.import("ClipCursor", g(1, l(&["mov eax, 1", "ret 4"])));
        self.join_imports(&mut c, "ui.engine_windows");
        // FLC and PCX use the same helper contracts as generic engine roots. Their
        // drivers and generic callers share one native symbol, so no world can give
        // that symbol a different body.
        self.join_game_stubs(&mut c, "flc");
        self.join_game_stubs(&mut c, "pcx");
        self.stubs_list(&[
            (0x005fbfa0, "palette_construct", Model), (0x005fbfe0, "palette_destruct", Paired),
            (0x005f7b30, "flc_player_construct", Model), (0x005f7b60, "flc_player_attach", Output), (0x005f8af0, "sprite_copy", Output),
            (0x0060eff0, "table_construct", Model), (0x0060f070, "table_destruct", Paired),
            (0x005fff40, "surface_reset_links", Output), (0x005fff90, "surface_reset_dropdowns", Output),
        ]);
        self.join_game_stubs(&mut c, "ui.drawing");
        self.game("sprite_construct", drawing::sprite_construct());
        self.join_game_stubs(&mut c, "ui.engine_surface_text");
        self.join_game_stubs(&mut c, "ui.advisor_tree");
        self.join_game_stubs(&mut c, "ui.advisor_trade");
        self.stubs_list(stub_entries::ENGINE_SURFACE_TEXT);
        self.game("atexit", g(1, l(&["xor eax, eax", "ret"])).game().returns(answers::one_of(&[0],
            "the CRT records the destructor for process exit")));
        self.stub(0x0064a46e, "atexit", StartUp);
        self.game("surface_copy_at", g(3, cat(&[&LOADED_IMAGE_COPY,
            &l(&["ret 12"])])).this().game().returns(answers::one_of(&[0, 3, 0x10],
            "a loaded deferred image copies successfully, or rejects an absent destination/DC")));
        self.game("surface_copy_keyed", g(4, cat(&[&LOADED_IMAGE_COPY,
            &l(&["ret 16"])])).this().game().returns(answers::one_of(&[0, 3, 0x10],
            "a loaded deferred image copies successfully, or rejects an absent destination/DC")));
        self.stubs_list(&[
            (0x005fcb10, "surface_copy_at", Output), (0x005fcb50, "surface_copy_keyed", Output),
        ]);
        self.game("surface_set_clip", g(1, cat(&[&l(&["cmp dword ptr [ecx+4], 0", "je 82f"]),
            &ui::drawing::observe_rectangles(&[0]), &l(&["82:"]), &RESULT, &l(&["ret 4"])])).this().game());
        self.stubs_list(&[
            (0x005f7e50, "sprite_construct", Output), (0x005f7e80, "sprite_release", Paired),
        ]);
        self.stubs_list(&[
            (0x0062ee60, "sprite_capture8", Output), (0x0062e950, "sprite_capture_scaled8", Output),
            (0x005f7d90, "flc_player_release", Paired), (0x005f7dd0, "flc_player_decode", Output), (0x006015b0, "flc_decode_frame", Output),
            // The palette list's slot 4: the item's palette deleted and none,
            // which the stub writes; its one caller, the list's clear
            // (palette_list.cpp:42), deletes the item next.
            (0x005f8b70, "sprite_create8", Output), (0x0062f3e0, "palette_list_free_item", World),
        ]);
        self.callback("engine_pump", g(0, rl(&["and eax, 1",
            "ret"])).this().returns(answers::boolean("jgl's filtered event pumps return whether they dispatched a message")));
        // Pending additions after policy activation; apply before the callbacks' assembly.

        for (addr, name, why, n, this) in POLICY_UI_STUBS {
            self.stub(*addr, name, *why);
            let pops = if *this { 4 * n } else { 0 };
            self.game(name, g(*n, l(&["xor eax,eax", &ret_n(pops)])).this_if(*this).game()
                .returns(answers::one_of(&[0], "this control or multiplayer command is void to the preferences caller")));
        }
        self.stub(0x0054c8c0, "min_install", Host);
        self.game("min_install", g(0, l(&["xor eax,eax", "ret"])).game().returns(answers::one_of(&[0],
            "the GOG install and platform have no minimal-install capability")));
        // Its callers read none of the box (late.rs, UI_STUBS's controls).
        self.stub(0x0061de30, "check_box_construct", Model);
        self.game("check_box_construct", g(1, l(&["mov eax,ecx",
            "ret 4"])).this().game().returns(answers::pointer("the checkbox constructor returns its receiver",
            false)));
        self.stub(0x0052e3e0, "check_box_complete_destruct", Paired);
        self.game("check_box_complete_destruct", g(0, l(&["xor eax,eax",
            "ret"])).this().game().returns(answers::one_of(&[0],
            "the complete checkbox destructor is void to the array iterator")));
        // The platform exposes only its mapped C: drive; no emulated CD drive exists.
        self.import("GetDriveTypeA", g(1, l(&["mov eax,dword ptr [esp+4]", "test eax,eax", "jz 1f",
            "movzx eax,byte ptr [eax]", "or al,0x20", "cmp al,0x63", "je 1f", "mov eax,1", "ret 4", "1:", "mov eax,3",
            "ret 4"])).unrecorded());
        // A callback of the queue's results without a declared answer is checked (generic_check).
        let mut generic: Vec<String> = self.callbacks.iter()
            .filter(|(_, g)| uses_result(&g.body) && g.returns.is_none())
            .map(|(name, _)| name.clone())
            .collect();
        generic.sort();
        for name in &generic {
            let stub = self.callbacks.get_mut(name).unwrap();
            stub.body = generic_check(&stub.body, stub.this);
        }
        self.generic_callbacks = generic;
        // The stubs' draws (draws.rs), into their bodies as all of the above leave them.
        crate::draws::apply(&mut self);
        for c in &c {
            if !(c.game_stubs.is_empty() && c.callbacks.is_empty() && c.import_stubs.is_empty()
                && c.test_import_stubs.is_empty()) {
                panic!("{} contributes what the tables' order does not join", c.module);
            }
        }
        self
    }

    /// The stubbed entries that `hand_written` holds without a reason, as `<name>
    /// (0x<entry>)`: `stub` takes one, so only an entry written into `stubs` otherwise
    /// has none (#394).
    pub fn unexplained(&self, hand_written: &dyn Fn(i64) -> bool) -> Vec<String> {
        self.stubs
            .iter()
            .filter(|(entry, _)| hand_written(*entry) && !self.reasons.contains(entry))
            .map(|(entry, name)| format!("{name} ({entry:#010x})"))
            .collect()
    }

    /// `import_stubs(ov, places)`'s answer for one import: the test's own, else the common one.
    pub fn import_stub(&self, test: &str, name: &str, places: &Places) -> Option<Guest> {
        let own = self.test_import_stubs.get(&test.to_string()).and_then(|own| own.get(&name.to_string()));
        match own {
            Some(stub) => Some(stub.guest(places)),
            None => self.import_stubs.get(&name.to_string()).cloned(),
        }
    }
}

/// The stubs that read the file system, those of the file functions but GetFileType, which
/// _ioinit asks of the standard handles too, and SetStdHandle, sorted.
pub fn process_files() -> Vec<&'static str> {
    let mut names: Vec<&'static str> = crate::files_stubs::stub_bodies(0, &[]).items.iter().map(|(name, _)| *name)
        .filter(|name| *name != "SetStdHandle" && *name != "GetFileType")
        .collect();
    names.sort();
    names
}
