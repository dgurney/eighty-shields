// Mapping between the guest's Windows paths and host paths.
//
// The Civ3 install is presented to the guest as C:\Civ3 (short on purpose:
// the game keeps paths in small fixed buffers). The rest of the host's files
// are where Wine has them, below Z:\ for the host's root, or on Windows at
// their own paths; the game reaches them only through the file dialogs. The overlay applies only to the install. Host lookups are
// case-insensitive, like Windows. Guest paths are in code page 1252 and host paths in UTF-8; the conversion happens here.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace platform::vfs {

namespace fs = std::filesystem;

inline constexpr std::string_view kInstallRoot = "C:\\Civ3";
// The game's folder, the process's current directory, which the game relies
// on. Only the file browser changes it, while it is open
// (civ3/ui/file_browser.cpp).
inline constexpr std::string_view kGameFolder = "C:\\Civ3\\Conquests";

void init(const fs::path& install_root, std::string_view guest_cwd);

// Normalises a guest path to an absolute "X:\a\b" form (no "." or "..").
std::string absolute(std::string_view guest);

// Host path to read a guest path from. Existing components are matched
// without regard to case; components that don't exist are kept as written.
// Empty for a path that names no host file (a drive other than C: and Z:,
// or C: outside the install, but on Windows).
std::optional<fs::path> to_host(std::string_view guest);

// Host path in the base installation, independent of the overlay.
std::optional<fs::path> to_install(std::string_view guest);

// Host path to write a guest path to. Normally the same as to_host; with an
// overlay, writes go to the overlay (copy-on-write when `preserve` is set, so
// opening an existing file for update keeps its data). Call written() once
// the file or directory has actually been created there.
std::optional<fs::path> to_host_write(std::string_view guest, bool preserve);
void written(std::string_view guest);

// Deletes a file (with an overlay, hides it from the install's view). False if
// there is no such file or the path is a directory.
bool remove(std::string_view guest);

// Directory contents (install and overlay merged).
struct Entry {
	std::string name; // as the guest sees it
	fs::path path;
};
std::vector<Entry> list(std::string_view guest_dir);

// Redirects all writes below the install into `dir`, an existing absolute
// directory (used for tests so the install is never modified and every run
// starts from the same files).
void set_overlay(const fs::path& dir);
bool overlay_active();
fs::path overlay_dir();
// With an overlay, leaves what the install holds in a folder out of the
// guest's view, as if the overlay had deleted it: its files and its folders,
// and all below them. The folder itself stays, and what the game writes in it
// goes to the overlay as ever. The golden master hides the install's Saves, so
// that the Save dialog lists only what a session made (tests).
void hide(std::string_view guest_dir);

// Guest path for a host path. Characters that code page 1252 lacks become
// '?'.
std::string to_guest(const fs::path& host);
// The same, but none for a path the guest cannot name as it is: with a
// character that code page 1252 lacks, or of MAX_PATH (260) bytes or more
// with its NUL, which the ANSI file dialogs refuse.
std::optional<std::string> guest_path(const fs::path& host);

std::string cwd();
bool set_cwd(std::string_view guest);

// Forget cached directory listings below `host_dir` (after creating,
// renaming or deleting entries).
void invalidate(const fs::path& host_dir);

// Makes a private snapshot's copy of the overlay current, dropping cached listings.
void move_overlay(const fs::path& dir);

bool wildcard_match(std::string_view pattern, std::string_view name); // case-insensitive

#ifdef CIV3_SHADOW
// The shadow check's (civ3/state/shadow.cpp). `hook` runs before each change
// of the files the guest sees: a file or directory made, opened for writing,
// written, cut, removed or renamed (to_host_write, remove and the platform's
// writes); `outside` for a path outside the install, where the overlay has no
// part.
void set_change_hook(void (*hook)(bool outside));
void changing(bool outside);
// The install's files that the overlay hides, by their lower-cased paths.
std::vector<std::string> whiteouts();
#endif

} // namespace platform::vfs
