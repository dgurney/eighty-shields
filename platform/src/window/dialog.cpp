#include "platform/dialog.h"
#include "platform/host/rounds.h"

#include "platform/cp1252.h"
#include "platform/host/display.h"
#include "platform/vfs.h"
#include "platform/log.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string_view>
#include <vector>

namespace platform::dialog {

namespace fs = std::filesystem;

namespace {

std::mutex g_lock;
std::deque<std::optional<std::string>> g_answers;

// What SDL's callback hands back, from whichever thread it calls it on.
struct Pending {
	std::atomic<bool> done{false};
	std::optional<std::string> path;
};

void SDLCALL chosen(void* data, const char* const* files, int) {
	auto* p = static_cast<Pending*>(data);
	if (!files) PLATFORM_WARN("file dialog: %s", SDL_GetError());
	else if (files[0]) p->path = files[0];
	p->done = true;
}

// Windows' patterns as SDL's: the extensions without their "*.", ';'
// between them, "*" for "*.*".
std::string sdl_pattern(std::string_view patterns) {
	std::string out;
	size_t i = 0;
	while (i <= patterns.size()) {
		size_t j = patterns.find(';', i);
		if (j == std::string_view::npos) j = patterns.size();
		std::string_view p = patterns.substr(i, j - i);
		i = j + 1;
		if (p.starts_with("*.")) p.remove_prefix(2);
		if (p.empty()) continue;
		if (!out.empty()) out += ';';
		out += p == "*" ? std::string("*") : cp1252::to_utf8(p);
	}
	return out.empty() ? "*" : out;
}

// Where the dialog starts: the file where it has a folder of its own, else
// the file in the folder, else the folder; where that is not there, the
// nearest folder above it that is.
std::string start(const Request& r) {
	const bool has_folder = r.file.find('\\') != std::string::npos || r.file.find(':') != std::string::npos;
	std::string guest = vfs::absolute(has_folder ? r.file : r.folder.empty() ? vfs::cwd() : r.folder);
	if (!has_folder && !r.file.empty()) guest += "\\" + r.file;
	for (;;) {
		const auto host = vfs::to_host(guest);
		std::error_code ec;
		if (host && fs::exists(*host, ec)) return host->string();
		const size_t cut = guest.find_last_of('\\');
		if (cut == std::string::npos || cut < 3) return host ? host->string() : std::string();
		guest.resize(cut);
	}
}

// SDL's dialog, the main thread's events pumped (and left queued for the
// game) until it answers.
std::optional<std::string> show(const Request& r) {
	const char* driver = SDL_GetCurrentVideoDriver();
	if (!driver || std::string_view(driver) == "offscreen" || std::string_view(driver) == "dummy") {
		PLATFORM_INFO("file dialog: no display to show it on, cancelled");
		return std::nullopt;
	}
	std::vector<std::string> names, patterns;
	for (const Filter& f : r.filters) {
		names.push_back(cp1252::to_utf8(f.description));
		patterns.push_back(sdl_pattern(f.patterns));
	}
	std::vector<SDL_DialogFileFilter> filters;
	for (size_t i = 0; i < names.size(); ++i) filters.push_back({names[i].c_str(), patterns[i].c_str()});
	int count = 0;
	SDL_Window** windows = SDL_GetWindows(&count);
	SDL_Window* window = windows && count > 0 ? windows[0] : nullptr;
	SDL_free(windows);
	const std::string location = start(r);
	Pending p;
	const SDL_DialogFileFilter* f = filters.empty() ? nullptr : filters.data();
	const int n = static_cast<int>(filters.size());
	if (r.kind == Kind::save) SDL_ShowSaveFileDialog(chosen, &p, window, f, n, location.empty() ? nullptr : location.c_str());
	else SDL_ShowOpenFileDialog(chosen, &p, window, f, n, location.empty() ? nullptr : location.c_str(), false);
	while (!p.done) {
		SDL_PumpEvents();
		SDL_Delay(10);
	}
	return p.path;
}

} // namespace

void answer(std::optional<std::string> host_path) {
	std::lock_guard lk(g_lock);
	g_answers.push_back(std::move(host_path));
}

std::optional<std::string> choose(const Request& r) {
	platform::host::rounds::effect("dialog::choose");
	PLATFORM_INFO("file dialog: %s, starting at %s", r.kind == Kind::save ? "save" : "open", start(r).c_str());
	for (;;) {
		std::optional<std::string> host;
		bool scripted = false;
		{
			std::lock_guard lk(g_lock);
			if (!g_answers.empty()) {
				host = std::move(g_answers.front());
				g_answers.pop_front();
				scripted = true;
			}
		}
		if (!scripted) host = show(r);
		if (!host) return std::nullopt;
		fs::path path = fs::path(*host);
		// Windows' dialogs give a name without an extension the default one.
		if (r.kind == Kind::save && !r.extension.empty() && !path.has_extension())
			path += "." + cp1252::to_utf8(r.extension);
		std::error_code ec;
		const bool there = fs::is_regular_file(path, ec);
		std::optional<std::string> guest = vfs::guest_path(path);
		const char* refused = !guest ? "This file's name or folder cannot be used: the game takes names of the "
		                               "Western European (Windows-1252) characters only, of up to 259 bytes."
		                      : r.kind == Kind::open && !there ? "The file is not there."
		                                                       : nullptr;
		if (!refused) {
			PLATFORM_INFO("file dialog: %s", guest->c_str());
			return guest;
		}
		PLATFORM_WARN("file dialog: %s refused: %s", path.string().c_str(), refused);
		if (!scripted) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Civilization III", refused, nullptr);
	}
}

Response message(const char* text, const char* caption, Buttons buttons, Icon icon) {
	platform::host::rounds::effect("dialog::message");
	PLATFORM_WARN("MessageBox \"%s\": %s", caption, text);
	std::vector<SDL_MessageBoxButtonData> choices;
	switch (buttons) {
	case Buttons::ok: choices = {{0, static_cast<int>(Response::ok), "OK"}}; break;
	case Buttons::abort_retry_ignore:
		choices = {{0, static_cast<int>(Response::abort), "Abort"},
		           {0, static_cast<int>(Response::retry), "Retry"},
		           {0, static_cast<int>(Response::ignore), "Ignore"}};
		break;
	}
	choices.front().flags |= SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
	const Response fallback = static_cast<Response>(choices.front().buttonID);
	SDL_MessageBoxFlags flags = SDL_MESSAGEBOX_INFORMATION;
	if (icon == Icon::error) flags = SDL_MESSAGEBOX_ERROR;
	else if (icon == Icon::warning) flags = SDL_MESSAGEBOX_WARNING;
	const SDL_MessageBoxData box{flags, platform::host::display::window(), caption, text,
	                             static_cast<int>(choices.size()), choices.data(), nullptr};
	int id = -1;
	if (!SDL_ShowMessageBox(&box, &id)) {
		PLATFORM_WARN("cannot show the message box (%s); answering %d", SDL_GetError(), static_cast<int>(fallback));
		return fallback;
	}
	return id < 0 ? fallback : static_cast<Response>(id);
}

} // namespace platform::dialog
