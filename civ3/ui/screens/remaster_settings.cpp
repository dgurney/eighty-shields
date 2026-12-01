// Remaster Settings popup (civ3/include/civ3/ui/remaster_settings.h). New code
// with no original address: lets the player adjust the four remaster settings
// (Fullscreen, UI Scale, Scaling Filter, Skip Intro Movie) from a Civ3-styled
// popup and saves them to civ3remaster.ini.

#include "civ3/ui/remaster_settings.h"

#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_state.h"
#include "civ3/game/audio.h"
#include "civ3/game/scenario.h"
#include "civ3/game/state.h"
#include "civ3/net/multiplayer.h"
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
#include "platform/host/display.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace civ3::ui {

namespace {

using platform::host::Config;
using platform::host::RemasterSettings;
using platform::host::ScaleFilter;

constexpr int32_t client_w = 420;
constexpr int32_t client_h = 232;
constexpr int32_t pad_x = 24;
constexpr int32_t picker_x = 196;
constexpr int32_t picker_w = 200;

constexpr int32_t fullscreen_y = 20;
constexpr int32_t scale_y = 56;
constexpr int32_t scale_note_y = 84;
constexpr int32_t filter_y = 108;
constexpr int32_t skip_intro_y = 152;
constexpr int32_t button_y = 198;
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

struct FilterOption {
	ScaleFilter value;
	const char* label;
};

constexpr FilterOption kFilterOptions[] = {
    {ScaleFilter::pixelart, "Pixel Art"},
    {ScaleFilter::nearest, "Nearest"},
    {ScaleFilter::linear, "Linear"},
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
	RemasterPicker filter_picker;
	Button ok_button;
	Button cancel_button;

	std::vector<ScaleOption> scale_options;
	bool fullscreen_checked = false;
	bool skip_intro_checked = false;
	bool scale_fixed = false;
	bool game_display = false;
	int32_t scale_choice = 0;
	int32_t filter_choice = 0;
	int32_t hovered_box = -1; // 0 = fullscreen, 1 = skip_intro
	bool accepted = false;

	UiRect checkbox_rect(int32_t index) const {
		const int32_t y = index == 0 ? fullscreen_y : skip_intro_y;
		return {pad_x - 2, y - 2, client_w - pad_x, y + 18};
	}

	int32_t box_at(int32_t x, int32_t y) const {
		for (int32_t i = 0; i < 2; ++i) {
			const UiRect r = checkbox_rect(i);
			if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) return i;
		}
		return -1;
	}

	bool any_picker_open() const {
		return ((scale_picker.flags | filter_picker.flags) & Picker::open) != 0;
	}

	void close_open_pickers(Picker* except = nullptr) {
		if (except != &scale_picker && (scale_picker.flags & Picker::open)) scale_picker.close();
		if (except != &filter_picker && (filter_picker.flags & Picker::open)) filter_picker.close();
	}

	void init_options() {
		const Config& cfg = platform::host::config();
		fullscreen_checked = platform::host::display::fullscreen();
		skip_intro_checked = cfg.skip_intro;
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

		filter_choice = 0;
		for (int32_t i = 0; i < static_cast<int32_t>(std::size(kFilterOptions)); ++i) {
			if (kFilterOptions[i].value == cfg.filter) {
				filter_choice = i;
				break;
			}
		}
	}

	void setup_picker(RemasterPicker& picker, int32_t y, uint32_t drop_h, int32_t* target_ptr,
	                  const auto& labels, bool enabled) {
		picker.owner = this;
		picker.target = target_ptr;
		ListBox* drop = picker.drop()->box();
		drop->base()->rows.clear_names();
		drop->base()->selected = 0;
		drop->top = 0;
		drop->lines = 0;
		for (int32_t i = 0; i < static_cast<int32_t>(labels.size()); ++i)
			picker.add(labels[static_cast<size_t>(i)], i);
		DrawingFont* font = font_get(14, 0);
		picker.list_font = font;
		picker.create(picker_x, y, picker_w, drop_h, this, 0);
		list_part_set_fonts(drop->base(), font, nullptr, nullptr);
		picker.field.Surface::set_style0(enabled ? color_ink : color_muted, no_shadow, 2, 2);
		picker.field.Surface::set_font(font, nullptr, nullptr, nullptr);
		picker.enable(enabled ? 1u : 0u);
		picker.reset();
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

		std::vector<const char*> scale_labels;
		scale_labels.reserve(scale_options.size());
		for (const auto& opt : scale_options) scale_labels.push_back(opt.label.c_str());
		const uint32_t scale_drop_h = static_cast<uint32_t>(26 + 19 * scale_labels.size());
		setup_picker(scale_picker, scale_y, scale_drop_h, &scale_choice, scale_labels, !scale_fixed);

		std::vector<const char*> filter_labels;
		for (const auto& opt : kFilterOptions) filter_labels.push_back(opt.label);
		const uint32_t filter_drop_h = static_cast<uint32_t>(26 + 19 * filter_labels.size());
		setup_picker(filter_picker, filter_y, filter_drop_h, &filter_choice, filter_labels, true);

		setup_icon_button(ok_button, ok_button_sprites(), cmd_ok, ok_x, "OK");
		setup_icon_button(cancel_button, close_button_sprites(), cmd_cancel, cancel_x, "Cancel");

		game::play_sound_effect(game_state, sound_popup_open);
		window_open(this, 0);
		scale_picker.select(scale_choice);
		filter_picker.select(filter_choice);
		ok_button.open(0);
		cancel_button.open(0);
		run(0, nullptr, nullptr);

		close_open_pickers();
		scale_picker.close_field();
		filter_picker.close_field();
		ok_button.reset();
		cancel_button.reset();
		Form::reset_form();

		if (!accepted) return;

		RemasterSettings next{};
		next.fullscreen = fullscreen_checked;
		next.scale = scale_options[static_cast<size_t>(scale_choice)].value;
		next.filter = kFilterOptions[filter_choice].value;
		next.skip_intro = skip_intro_checked;
		platform::host::save_remaster_settings(next);
		if (next.fullscreen != platform::host::display::fullscreen())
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

		const auto draw_checkbox = [&](int32_t index, bool checked, const char* label, int32_t y) {
			const int32_t sprite_idx = checked ? 2 : hovered_box == index ? 1 : 0;
			check_box_sprites()[sprite_idx].draw(surface, static_cast<uint32_t>(pad_x), static_cast<uint32_t>(y), nullptr);
			draw_text(body, color_ink, label, pad_x + 24, y);
		};

		draw_checkbox(0, fullscreen_checked, "Fullscreen (Alt+Enter)", fullscreen_y);

		draw_text(body, scale_fixed ? color_muted : color_ink, "UI Scale", pad_x, scale_y + 4);
		if (scale_fixed) {
			const char* reason = game_display ? "Fixed by conquests.ini display mode."
			                                  : "Fixed by GameWidth / GameHeight.";
			draw_text(note, color_muted, reason, pad_x, scale_note_y);
		}

		draw_text(body, color_ink, "Scaling Filter", pad_x, filter_y + 4);

		draw_checkbox(1, skip_intro_checked, "Skip Intro Movie", skip_intro_y);
	}

	void mouse_move(uint32_t x, uint32_t y) override {
		if (any_picker_open()) return;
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
		if (any_picker_open()) {
			close_open_pickers();
			refresh();
			return 0;
		}
		const int32_t box = box_at(x, y);
		if (box == 0) {
			fullscreen_checked = !fullscreen_checked;
			game::play_sound_effect(game_state, sound_checkbox);
			refresh();
		} else if (box == 1) {
			skip_intro_checked = !skip_intro_checked;
			game::play_sound_effect(game_state, sound_checkbox);
			refresh();
		}
		return 0;
	}

	uint32_t invoke_button(int32_t id) override {
		if (id != cmd_ok && id != cmd_cancel) return 0;
		accepted = (id == cmd_ok);
		game::play_sound_effect(game_state, accepted ? sound_accept : sound_cancel);
		close_open_pickers();
		close();
		return 0;
	}

	uint32_t key_down(uint32_t, int32_t key) override {
		if (static_cast<uint32_t>(key) == key_escape) {
			if (any_picker_open()) {
				close_open_pickers();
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
	owner->close_open_pickers(this);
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
