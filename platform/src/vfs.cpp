#include "platform/log.h"
#include "platform/vfs.h"

#include "platform/cp1252.h"
#include "platform/path.h"

#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>
#include <vector>

namespace platform::vfs {

namespace {

std::mutex g_lock;
fs::path g_install;
std::string g_cwd(kGameFolder);
// Guest names are code page 1252, host names UTF-8.
using platform::cp1252::to_lower;
std::string guest_name(const fs::path& host) { return platform::cp1252::from_utf8(host.filename().string()); }

// Lower-cased guest name -> actual host name, per host directory (keyed by
// its generic form, whose separators are '/' on Windows too).
std::unordered_map<std::string, std::unordered_map<std::string, std::string>> g_dir_cache;

const std::unordered_map<std::string, std::string>& listing(const fs::path& dir) {
	const std::string key = dir.generic_string();
	auto it = g_dir_cache.find(key);
	if (it != g_dir_cache.end()) return it->second;
	auto& m = g_dir_cache[key];
	std::error_code ec;
	for (auto& e : fs::directory_iterator(dir, ec)) m.emplace(to_lower(guest_name(e.path())), e.path().filename().string());
	return m;
}

} // namespace

void init(const fs::path& install_root, std::string_view guest_cwd) {
	std::lock_guard lk(g_lock);
	g_install = install_root;
	g_cwd = std::string(guest_cwd);
	g_dir_cache.clear();
}

std::string absolute(std::string_view in) {
	std::string cwd;
	{
		std::lock_guard lk(g_lock);
		cwd = g_cwd;
	}
	return path::absolute(in, cwd);
}

namespace {

fs::path g_overlay;               // empty: writes go to the install
std::set<std::string> g_whiteout; // overlay keys deleted from the install's view
std::set<std::string> g_hidden;   // keys of the install's folders whose contents the overlay hides

// Components of an absolute guest path below the install root (C:\Civ3), or
// nullopt for paths outside it, which the game never uses.
// `a` must already be absolute (see absolute(), which takes the lock).
std::optional<std::vector<std::string>> components(const std::string& a) {
	const std::string la = to_lower(a);
	const std::string root = to_lower(kInstallRoot);
	if (la != root && !la.starts_with(root + "\\")) return std::nullopt;
	std::vector<std::string> out;
	size_t i = kInstallRoot.size();
	while (i < a.size()) {
		size_t j = a.find('\\', i);
		if (j == std::string::npos) j = a.size();
		if (j > i) out.push_back(a.substr(i, j - i));
		i = j + 1;
	}
	return out;
}

// The host path of an absolute guest path outside the install: on Windows
// the path itself, and elsewhere, as Wine has it, below the host's root,
// which is the guest's Z:\. A component without an exact match on the host
// takes the name of an entry that matches it without regard to case, as
// Windows' names do; one that matches none is kept as written.
std::optional<fs::path> outside(const std::string& a) {
#ifdef _WIN32
	return fs::path(platform::cp1252::to_utf8(a));
#else
	if (a.size() < 3 || to_lower(a.substr(0, 3)) != "z:\\") return std::nullopt;
	fs::path p = "/";
	size_t i = 3;
	while (i < a.size()) {
		size_t j = a.find('\\', i);
		if (j == std::string::npos) j = a.size();
		const std::string comp = a.substr(i, j - i);
		i = j + 1;
		if (comp.empty()) continue;
		std::error_code ec;
		std::string name = platform::cp1252::to_utf8(comp);
		if (!fs::exists(p / name, ec))
			for (auto& e : fs::directory_iterator(p, ec))
				if (to_lower(guest_name(e.path())) == to_lower(comp)) {
					name = e.path().filename().string();
					break;
				}
		p /= name;
	}
	return p;
#endif
}

struct Resolved {
	fs::path install, overlay; // overlay is empty without an overlay
	std::string key;           // lower-cased relative path, the whiteout key
	bool deleted = false;      // the install's entry for this path is whited out
	// How many components of the path lie below a folder whose install contents
	// are hidden: from one on, the install's side of the path isn't in view.
	size_t hidden = 0;
};

// Matches each component without regard to case against the install and the
// overlay, taking each side's name as it exists on disk. A component missing
// from one side takes the other side's spelling (so the overlay mirrors the
// install), or the guest's if it exists nowhere. A deleted install entry counts
// as missing, so recreating it takes the new name's case, as on Windows.
Resolved resolve(const std::vector<std::string>& comps) {
	Resolved r{g_install, g_overlay, {}};
	bool in_install = true, in_overlay = !g_overlay.empty();
	for (const std::string& comp : comps) {
		const std::string lc = to_lower(comp);
		if (r.hidden || g_hidden.contains(r.key)) {
			++r.hidden;
			in_install = false;
		}
		r.key += "/" + lc;
		std::optional<std::string> inst, over;
		if (in_install) {
			const auto& l = listing(r.install);
			if (auto it = l.find(lc); it != l.end()) inst = it->second;
		}
		r.deleted = inst && g_whiteout.contains(r.key);
		if (r.deleted) inst.reset();
		if (in_overlay) {
			const auto& l = listing(r.overlay);
			if (auto it = l.find(lc); it != l.end()) over = it->second;
		}
		in_install = inst.has_value();
		in_overlay = over.has_value();
		const std::string fallback = inst ? *inst : over ? *over : platform::cp1252::to_utf8(comp);
		r.install /= inst.value_or(fallback);
		if (!g_overlay.empty()) r.overlay /= over.value_or(fallback);
	}
	return r;
}

bool path_exists(const fs::path& p) {
	std::error_code ec;
	return fs::exists(p, ec);
}

// Where the guest's view of `r` lives on the host.
fs::path visible(const Resolved& r) {
	if (g_overlay.empty()) return r.install;
	return path_exists(r.overlay) || r.deleted || r.hidden ? r.overlay : r.install;
}

void invalidate_locked(const fs::path& host_dir) {
	const std::string key = host_dir.generic_string();
	for (auto it = g_dir_cache.begin(); it != g_dir_cache.end();) {
		if (it->first == key || it->first.starts_with(key + "/")) it = g_dir_cache.erase(it);
		else ++it;
	}
}

} // namespace

void set_overlay(const fs::path& dir) {
	std::lock_guard lk(g_lock);
	g_overlay = dir;
	PLATFORM_INFO("file writes go to the overlay %s", dir.string().c_str());
}

bool overlay_active() {
	std::lock_guard lk(g_lock);
	return !g_overlay.empty();
}

fs::path overlay_dir() {
	std::lock_guard lk(g_lock);
	return g_overlay;
}

void hide(std::string_view guest_dir) {
	const std::string a = absolute(guest_dir);
	const auto comps = components(a);
	if (!comps) platform::fatal("overlay: %s is not in the install, so it cannot be hidden", a.c_str());
	std::lock_guard lk(g_lock);
	if (g_overlay.empty()) platform::fatal("overlay: hiding %s needs an overlay", a.c_str());
	std::string key;
	for (const std::string& comp : *comps) key += "/" + to_lower(comp);
	g_hidden.insert(key);
	PLATFORM_INFO("the overlay hides what the install holds in %s", a.c_str());
}

std::optional<fs::path> to_host(std::string_view guest) {
	const std::string a = absolute(guest);
	const auto comps = components(a);
	if (!comps) return outside(a);
	std::lock_guard lk(g_lock);
	return visible(resolve(*comps));
}

std::optional<fs::path> to_install(std::string_view guest) {
	const auto comps = components(absolute(guest));
	if (!comps) return std::nullopt;
	std::lock_guard lk(g_lock);
	fs::path path = g_install;
	for (const auto& comp : *comps) {
		const auto& names = listing(path);
		const auto it = names.find(to_lower(comp));
		path /= it == names.end() ? platform::cp1252::to_utf8(comp) : it->second;
	}
	return path;
}

std::optional<fs::path> to_host_write(std::string_view guest, bool preserve) {
	const std::string a = absolute(guest);
	const auto comps = components(a);
#ifdef CIV3_SHADOW
	changing(!comps);
#endif
	// Outside the install the overlay has no part: a write goes to the host's
	// file itself.
	if (!comps) return outside(a);
	std::lock_guard lk(g_lock);
	const Resolved r = resolve(*comps);
	if (g_overlay.empty()) return r.install;
	if (!path_exists(r.overlay)) {
		// Only directories that exist in the install's view get mirrored, so
		// writes into missing directories fail as they would on Windows.
		// A failure here would make the game see an empty or missing file it
		// knows exists, so it is fatal.
		std::error_code ec;
		const fs::path parent = r.overlay.parent_path();
		if (!fs::is_directory(parent) && r.hidden < 2 && fs::is_directory(r.install.parent_path())) {
			if (fs::create_directories(parent, ec); ec)
				platform::fatal("overlay: cannot create %s: %s", parent.string().c_str(), ec.message().c_str());
			invalidate_locked(g_overlay);
		}
		if (preserve && !r.deleted && !r.hidden && fs::is_regular_file(r.install))
			if (fs::copy_file(r.install, r.overlay, ec); ec)
				platform::fatal("overlay: cannot copy %s: %s", r.install.string().c_str(), ec.message().c_str());
	}
	return r.overlay;
}

void written(std::string_view guest) {
	const auto comps = components(absolute(guest));
	// Outside the install nothing is cached.
	if (!comps) return;
	std::lock_guard lk(g_lock);
	const Resolved r = resolve(*comps);
	g_whiteout.erase(r.key);
	invalidate_locked((g_overlay.empty() ? r.install : r.overlay).parent_path());
}

bool remove(std::string_view guest) {
	const std::string a = absolute(guest);
	const auto comps = components(a);
#ifdef CIV3_SHADOW
	changing(!comps);
#endif
	if (!comps) {
		const auto h = outside(a);
		std::error_code ec;
		return h && !fs::is_directory(*h, ec) && fs::remove(*h, ec);
	}
	std::lock_guard lk(g_lock);
	const Resolved r = resolve(*comps);
	std::error_code ec;
	// Only files are whited out, so resolve() never hides a directory.
	if (fs::is_directory(visible(r), ec)) return false;
	if (g_overlay.empty()) {
		if (!fs::remove(r.install, ec)) return false;
		invalidate_locked(r.install.parent_path());
		return true;
	}
	const bool in_overlay = fs::remove(r.overlay, ec);
	const bool visible_install = !r.deleted && !r.hidden && fs::exists(r.install, ec);
	if (visible_install) g_whiteout.insert(r.key);
	invalidate_locked(r.overlay.parent_path());
	return in_overlay || visible_install;
}

std::vector<Entry> list(std::string_view guest_dir) {
	const std::string a = absolute(guest_dir);
	const auto comps = components(a);
	std::map<std::string, Entry> merged;
	std::error_code ec;
	if (!comps) {
		if (const auto h = outside(a))
			for (auto& e : fs::directory_iterator(*h, ec)) merged[to_lower(guest_name(e.path()))] = {guest_name(e.path()), e.path()};
	} else {
		std::lock_guard lk(g_lock);
		const Resolved r = resolve(*comps);
		if (!r.hidden && !g_hidden.contains(r.key))
			for (auto& e : fs::directory_iterator(r.install, ec)) {
				const std::string n = guest_name(e.path());
				if (!g_whiteout.contains(r.key + "/" + to_lower(n))) merged[to_lower(n)] = {n, e.path()};
			}
		if (!g_overlay.empty())
			for (auto& e : fs::directory_iterator(r.overlay, ec)) {
				const std::string n = guest_name(e.path());
				merged[to_lower(n)] = {n, e.path()};
			}
	}
	std::vector<Entry> out;
	for (auto& [k, e] : merged) out.push_back(e);
	return out;
}

std::string to_guest(const fs::path& host) {
	std::error_code ec;
	fs::path h = fs::weakly_canonical(host, ec);
	if (ec) h = host;
	fs::path inst;
	{
		std::lock_guard lk(g_lock);
		inst = fs::weakly_canonical(g_install, ec);
	}
	const std::string hs = h.generic_string(), is = inst.generic_string();
	std::string out;
	if (hs == is || hs.starts_with(is + "/")) {
		out = std::string(kInstallRoot) + platform::cp1252::from_utf8(hs.substr(is.size()));
	} else {
#ifdef _WIN32
		out = platform::cp1252::from_utf8(hs);
#else
		out = "Z:" + platform::cp1252::from_utf8(hs);
#endif
	}
	std::replace(out.begin(), out.end(), '/', '\\');
	return out;
}

std::optional<std::string> guest_path(const fs::path& host) {
	// Every character has a byte of code page 1252, and the path fits in
	// MAX_PATH with its NUL, as the ANSI file dialogs require.
	const std::string utf8 = host.generic_string();
	if (platform::cp1252::to_utf8(platform::cp1252::from_utf8(utf8)) != utf8) return std::nullopt;
	std::string g = to_guest(host);
	if (g.size() >= 260) return std::nullopt;
	return g;
}

std::string cwd() {
	std::lock_guard lk(g_lock);
	return g_cwd;
}

bool set_cwd(std::string_view guest) {
	const std::string a = absolute(guest);
	auto h = to_host(a);
	std::error_code ec;
	if (!h || !fs::is_directory(*h, ec)) return false;
	std::lock_guard lk(g_lock);
	g_cwd = a;
	return true;
}

void invalidate(const fs::path& host_dir) {
	std::lock_guard lk(g_lock);
	invalidate_locked(host_dir);
}

#ifdef CIV3_SHADOW
namespace {
void (*g_change_hook)(bool) = nullptr;
} // namespace

void set_change_hook(void (*hook)(bool outside)) { g_change_hook = hook; }

void changing(bool outside) {
	if (g_change_hook) g_change_hook(outside);
}

std::vector<std::string> whiteouts() {
	std::lock_guard lk(g_lock);
	return {g_whiteout.begin(), g_whiteout.end()};
}

#endif

void move_overlay(const fs::path& dir) {
	std::lock_guard lk(g_lock);
	g_overlay = dir;
	g_dir_cache.clear();
}

bool wildcard_match(std::string_view pat, std::string_view name) {
	// Classic glob with backtracking on the last '*'. "*.*" matches names
	// without a dot too, as on Windows.
	if (pat == "*.*" || pat == "*") return true;
	size_t p = 0, n = 0, star = std::string_view::npos, mark = 0;
	auto eq = [](char a, char b) { return platform::cp1252::to_lower(static_cast<uint8_t>(a)) == platform::cp1252::to_lower(static_cast<uint8_t>(b)); };
	while (n < name.size()) {
		if (p < pat.size() && (pat[p] == '?' || eq(pat[p], name[n]))) {
			++p;
			++n;
		} else if (p < pat.size() && pat[p] == '*') {
			star = p++;
			mark = n;
		} else if (star != std::string_view::npos) {
			p = star + 1;
			n = ++mark;
		} else {
			return false;
		}
	}
	while (p < pat.size() && (pat[p] == '*' || (pat[p] == '.' && p + 1 == pat.size()))) ++p;
	return p == pat.size();
}

} // namespace platform::vfs
