// Remaster Settings popup (civ3/include/civ3/ui/remaster_settings.h). New code
// with no original address: lets the player adjust the remaster settings
// (Fullscreen, UI Scale, Skip Intro Movie) from a Civ3-styled popup and saves
// them to civ3remaster.ini, along with conquests.ini's WindowsFileBox, which
// the game reads but has no control for. A host that is only ever fullscreen,
// or has no file dialogs (iOS), leaves out the box it can't honour.

#include "civ3/ui/remaster_settings.h"

#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_state.h"
#include "civ3/game/audio.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/game/state.h"
#include "civ3/net/poll.h"
#include "civ3/source_literals.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/state.h"
#include "civ3/ui/ui_styles.h"
#include "platform/host/config.h"
#include "platform/dialog.h"
#include "platform/host/display.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace civ3::ui {

namespace {

using platform::host::Config;
using platform::host::RemasterSettings;

constexpr int32_t client_w = 420;
constexpr int32_t pad_x = 24;
constexpr int32_t pad_top = 16;
constexpr int32_t pad_bottom = 12;
constexpr int32_t row_gap = 12;
constexpr int32_t note_gap = 4;
constexpr int32_t buttons_gap = 20;
constexpr int32_t label_x = pad_x + 24;
constexpr int32_t picker_x = 196;
constexpr int32_t picker_w = 200;
constexpr int32_t ok_x = 350;
constexpr int32_t cancel_x = 380;

constexpr int32_t cmd_ok = 0;
constexpr int32_t cmd_cancel = -1;

constexpr uint32_t color_ink = 0x80000000u;
constexpr uint32_t color_muted = 0x8000294au;
constexpr uint32_t no_shadow = 0xffffffffu;

constexpr uint32_t key_return = 0x0d;
constexpr uint32_t key_escape = 0x1b;

constexpr uint32_t sound_accept = 0;
constexpr uint32_t sound_cancel = 1;
constexpr uint32_t sound_checkbox = 0x0d;
constexpr uint32_t sound_popup_open = 0x18;
constexpr uint32_t sound_pick = 0x1b;

struct ScaleOption {
	double value;
	std::string label;
};

struct RemasterSettingsDialog;

struct RemasterPicker final : Picker {
	RemasterSettingsDialog* owner = nullptr;
	int32_t* target = nullptr;

	uint32_t open_choices() override;
	void choice_changed() override;
};

struct RemasterSettingsDialog final : Form {
	RemasterPicker scale_picker;
	Button ok_button;
	Button cancel_button;

	enum Box : int32_t { fullscreen_box, skip_intro_box, file_dialog_box, box_count };

	// A row of the popup: its top and its height, which every item in it is
	// centred on.
	struct Row {
		int32_t y = 0;
		int32_t h = 0;
		int32_t centred(int32_t item_h) const { return y + (h - item_h) / 2; }
		// Where text goes to sit centred as Surface::draw_text_in_rect centres
		// it, which is how the picker's field places its choice, so a label
		// lines up with the text in the field beside it.
		int32_t text_y(const DrawingFont* f) const { return centred(f->baseline_height); }
	};

	std::vector<ScaleOption> scale_options;
	bool checked[box_count] = {};
	bool shown[box_count] = {};
	bool file_dialog_was = false;
	bool scale_fixed = false;
	bool game_display = false;
	int32_t scale_choice = 0;
	int32_t hovered_box = -1;
	bool accepted = false;

	Row box_rows[box_count];
	Row scale_row;
	int32_t scale_note_y = 0;
	int32_t button_y = 0;
	int32_t client_h = 0;

	static constexpr const char* box_labels[box_count] = {
	    "Fullscreen (Alt+Enter)",
	    "Skip Intro Movie",
	    "Native Load/Save Dialog",
	};

	// The rows top to bottom with the same gap between each, each as tall as
	// the box or field it shows (their labels' capitals are shorter), so the
	// gaps look even whatever their heights.
	void lay_out() {
		const int32_t box_h = check_box_sprites()[0].height;
		const int32_t picker_h = picker_field_height();
		int32_t y = pad_top;
		const auto next = [&](int32_t h) {
			const Row row{y, h};
			y += h + row_gap;
			return row;
		};
		if (shown[fullscreen_box]) box_rows[fullscreen_box] = next(box_h);
		scale_row = next(picker_h);
		if (scale_fixed) {
			scale_note_y = scale_row.y + scale_row.h + note_gap;
			y = scale_note_y + font_get(12, 0)->line_height + row_gap;
		}
		box_rows[skip_intro_box] = next(box_h);
		if (shown[file_dialog_box]) box_rows[file_dialog_box] = next(box_h);
		button_y = y - row_gap + buttons_gap;
		client_h = button_y + ok_button_sprites()[0].height + pad_bottom;
		// The scale's list drops inside the popup, which clips it: with few
		// rows (a host that hides some boxes) the popup grows to hold it, its
		// buttons kept at the bottom.
		const int32_t list_bottom = scale_row.centred(picker_h) + drop_height() + pad_bottom;
		if (client_h < list_bottom) {
			button_y += list_bottom - client_h;
			client_h = list_bottom;
		}
	}

	int32_t drop_height() const { return static_cast<int32_t>(26 + 19 * scale_options.size()); }

	int32_t box_at(int32_t x, int32_t y) const {
		if (x < pad_x - 2 || x > client_w - pad_x) return -1;
		for (int32_t i = 0; i < box_count; ++i) {
			if (!shown[i]) continue;
			const Row& r = box_rows[i];
			if (y >= r.y - row_gap / 2 && y < r.y + r.h + row_gap / 2) return i;
		}
		return -1;
	}

	bool picker_open() const { return (scale_picker.flags & Picker::open) != 0; }

	void close_picker() {
		if (picker_open()) scale_picker.close();
	}

	void init_options() {
		const Config& cfg = platform::host::config();
		shown[fullscreen_box] = !platform::host::display::fullscreen_only();
		shown[skip_intro_box] = true;
		shown[file_dialog_box] = platform::dialog::has_file_box();
		checked[fullscreen_box] = platform::host::display::fullscreen();
		checked[skip_intro_box] = cfg.skip_intro;
		file_dialog_was = prefs::peek_int(game_state, ::civ3::source_literals::str_windows_file_box.ptr(), 0) != 0;
		checked[file_dialog_box] = file_dialog_was;
		game_display = platform::host::game_chooses_display();
		scale_fixed = game_display || (cfg.game_width > 0 && cfg.game_height > 0);

		scale_options = {
		    {0.0, "Desktop (auto)"},
		    {1.0, "1x"},
		    {1.25, "1.25x"},
		    {1.5, "1.5x"},
		    {2.0, "2x"},
		};
		scale_choice = -1;
		for (size_t i = 0; i < scale_options.size(); ++i) {
			if (std::fabs(scale_options[i].value - cfg.scale) < 1e-4) {
				scale_choice = static_cast<int32_t>(i);
				break;
			}
		}
		if (scale_choice < 0) {
			char buf[32];
			std::snprintf(buf, sizeof buf, "%gx", cfg.scale);
			scale_choice = static_cast<int32_t>(scale_options.size());
			scale_options.push_back({cfg.scale, buf});
		}
	}

	void setup_scale_picker() {
		scale_picker.owner = this;
		scale_picker.target = &scale_choice;
		ListBox* drop = scale_picker.drop()->box();
		drop->base()->rows.clear_names();
		drop->base()->selected = 0;
		drop->top = 0;
		drop->lines = 0;
		for (int32_t i = 0; i < static_cast<int32_t>(scale_options.size()); ++i)
			scale_picker.add(scale_options[static_cast<size_t>(i)].label.c_str(), i);
		const uint32_t drop_h = static_cast<uint32_t>(drop_height());
		DrawingFont* font = font_get(14, 0);
		scale_picker.list_font = font;
		scale_picker.create(picker_x, scale_row.centred(picker_field_height()), picker_w, drop_h, this, 0);
		list_part_set_fonts(drop->base(), font, nullptr, nullptr);
		scale_picker.field.Surface::set_style0(scale_fixed ? color_muted : color_ink, no_shadow, 2, 2);
		scale_picker.field.Surface::set_font(font, nullptr, nullptr, nullptr);
		scale_picker.enable(scale_fixed ? 0u : 1u);
		scale_picker.reset();
	}

	void setup_icon_button(Button& b, Sprite (&sprites)[3], int32_t id, int32_t x, const char* tip) {
		Sprite* img = &sprites[0];
		b.create_button(nullptr, id, x, button_y, img->width, img->height, this, 0);
		for (uint32_t k = 0; k < 3; ++k) b.images[k] = &sprites[k];
		b.set_tooltip(tip);
		b.unknown_630 = 0;
		b.close();
	}

	void run_dialog() {
		init_options();
		lay_out();
		engine::window_frame_set_defaults(engine::window_frame_initial());
		uint32_t style = 1u /* framed */ | 0x800u /* popup */;
		if (engine::window_frame_defaults()[0]) style |= 0x10000000u;
		engine::WindowFrameMetrics metrics{};
		metrics.title_height = frame_width;
		metrics.border = frame_top;
		metrics.bottom_border = frame_bottom;
		if (!frame_top) style &= ~1u;
		if (Form::create(0, 0, client_w, client_h, "Remaster Settings", style, nullptr, nullptr, &metrics))
			return;
		Window::set_title("Remaster Settings");
		const int32_t fw = ui::form_width(this);
		const int32_t fh = ui::form_height(this);
		const int32_t sx = (the_scenario().screen_width - fw) / 2;
		const int32_t sy = (the_scenario().screen_height - fh) / 2;
		Window::move(static_cast<uint32_t>(sx), static_cast<uint32_t>(sy));

		setup_scale_picker();
		setup_icon_button(ok_button, ok_button_sprites(), cmd_ok, ok_x, "OK");
		setup_icon_button(cancel_button, close_button_sprites(), cmd_cancel, cancel_x, "Cancel");

		game::play_sound_effect(game_state, sound_popup_open);
		window_open(this, 0);
		scale_picker.select(scale_choice);
		ok_button.open(0);
		cancel_button.open(0);
		run(0, nullptr, nullptr);

		close_picker();
		scale_picker.close_field();
		ok_button.reset();
		cancel_button.reset();
		Form::reset_form();

		if (!accepted) return;

		RemasterSettings next{};
		// A hidden Fullscreen keeps what civ3remaster.ini has.
		next.fullscreen = shown[fullscreen_box] ? checked[fullscreen_box] : platform::host::config().fullscreen;
		next.scale = scale_options[static_cast<size_t>(scale_choice)].value;
		next.skip_intro = checked[skip_intro_box];
		platform::host::save_remaster_settings(next);
		if (shown[file_dialog_box] && checked[file_dialog_box] != file_dialog_was)
			prefs::put_int(game_state, ::civ3::source_literals::str_windows_file_box.ptr(), checked[file_dialog_box] ? 1 : 0);
		if (shown[fullscreen_box] && next.fullscreen != platform::host::display::fullscreen())
			platform::host::display::set_fullscreen(next.fullscreen);
		platform::host::display::apply_settings();
	}

	uint32_t is_running_modal() override {
		net::poll();
		return 1;
	}

	void paint() override {
		Surface* surface = this;
		JglSurface* drawing = drawing_surface(surface);
		const uint32_t w = drawing ? drawing->get_width() : static_cast<uint32_t>(client_w);
		const uint32_t h = drawing ? drawing->get_height() : static_cast<uint32_t>(client_h);
		surface->Surface::tile(&art_assets::popup_background_surface(), 0, 0, 0, 0, w, h);

		DrawingFont* body = font_get(14, 0);
		DrawingFont* note = font_get(12, 0);

		const auto draw_text = [&](DrawingFont* f, uint32_t col, const char* text, int32_t x, int32_t y) {
			surface->Surface::set_style0(col, no_shadow, 2, 2);
			surface->Surface::set_font(f, nullptr, nullptr, nullptr);
			surface->Surface::draw_text(text, static_cast<uint32_t>(x), static_cast<uint32_t>(y),
			                            static_cast<int32_t>(std::strlen(text)));
		};

		for (int32_t i = 0; i < box_count; ++i) {
			if (!shown[i]) continue;
			Sprite& box = check_box_sprites()[checked[i] ? 2 : hovered_box == i ? 1 : 0];
			const Row& row = box_rows[i];
			box.draw(surface, static_cast<uint32_t>(pad_x), static_cast<uint32_t>(row.centred(box.height)), nullptr);
			draw_text(body, color_ink, box_labels[i], label_x, row.text_y(body));
		}

		draw_text(body, scale_fixed ? color_muted : color_ink, "UI Scale", pad_x, scale_row.text_y(body));
		if (scale_fixed) {
			const char* reason = game_display ? "Fixed by conquests.ini display mode."
			                                  : "Fixed by GameWidth / GameHeight.";
			draw_text(note, color_muted, reason, pad_x, scale_note_y);
		}
	}

	void mouse_move(uint32_t x, uint32_t y) override {
		if (picker_open()) return;
		const int32_t box = box_at(static_cast<int32_t>(x), static_cast<int32_t>(y));
		if (box == hovered_box) return;
		hovered_box = box;
		if (box != -1 && engine::feedback_on())
			engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
		refresh();
	}

	void input_leave(int32_t, int32_t) override {
		if (hovered_box != -1) {
			hovered_box = -1;
			refresh();
		}
	}

	uint32_t left_button_down(int32_t x, int32_t y) override {
		if (picker_open()) {
			close_picker();
			refresh();
			return 0;
		}
		const int32_t box = box_at(x, y);
		if (box != -1) {
			checked[box] = !checked[box];
			game::play_sound_effect(game_state, sound_checkbox);
			refresh();
		}
		return 0;
	}

	uint32_t invoke_button(int32_t id) override {
		if (id != cmd_ok && id != cmd_cancel) return 0;
		accepted = (id == cmd_ok);
		game::play_sound_effect(game_state, accepted ? sound_accept : sound_cancel);
		close_picker();
		close();
		return 0;
	}

	uint32_t key_down(uint32_t, int32_t key) override {
		if (static_cast<uint32_t>(key) == key_escape) {
			if (picker_open()) {
				close_picker();
				refresh();
				return 1;
			}
			invoke_button(cmd_cancel);
			return 1;
		}
		if (static_cast<uint32_t>(key) == key_return) {
			invoke_button(cmd_ok);
			return 1;
		}
		return 1;
	}
};

uint32_t RemasterPicker::open_choices() {
	if (!enabled) return 0;
	return open_with_sound();
}

void RemasterPicker::choice_changed() {
	if (chosen >= 0 && target) *target = chosen;
	game::play_sound_effect(game_state, sound_pick);
	owner->refresh();
}

} // namespace

void remaster_settings_show() {
	auto dialog = make_owned_window<RemasterSettingsDialog>();
	dialog->run_dialog();
}

} // namespace civ3::ui
