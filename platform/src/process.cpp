// KERNEL32: process, environment, modules, errors and diagnostics.

#include "platform/lifetime.h"
#include "platform/clock.h"
#include "platform/host/guest.h"
#include "platform/objects.h"
#include "platform/vfs.h"
#include "platform/module.h"
#include "platform/process.h"
#include "platform/host/rounds.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <map>
#include <mutex>
#include <random>
#include <vector>

namespace platform::host {
using namespace platform::sync;

namespace {
Paths g_paths;
uint32_t g_cmdline = 0;

const char* const kSystemDlls[] = {"kernel32.dll", "user32.dll", "gdi32.dll", "advapi32.dll", "winmm.dll",
                                    "ole32.dll", "comdlg32.dll", "wsock32.dll", "ws2_32.dll",
                                    "opengl32.dll", "ntdll.dll", "msvcrt.dll", "binkw32.dll",
                                    "ifc23.dll", "version.dll", "imm32.dll"};

std::string lower(std::string s) {
	for (auto& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	return s;
}

std::string base_name(std::string_view p) {
	std::string s(p);
	if (auto k = s.find_last_of("\\/"); k != std::string::npos) s = s.substr(k + 1);
	if (s.find('.') == std::string::npos) s += ".dll";
	return lower(s);
}

std::map<std::string, std::vector<std::pair<std::string, rc::HostFn>>>& host_dlls() {
	static std::map<std::string, std::vector<std::pair<std::string, rc::HostFn>>> m;
	return m;
}

rc::LoadedModule* system_module(const std::string& name) {
	if (auto* m = rc::find_loaded_module(name)) return m;
	if (auto it = host_dlls().find(name); it != host_dlls().end()) {
		auto* m = rc::add_host_module(name, {});
		for (auto& [ename, fn] : it->second) m->exports.emplace_back(ename, rc::make_thunk(fn, ename.c_str()));
		return m;
	}
	for (const char* s : kSystemDlls) {
		if (name == s) {
			auto* m = rc::add_host_module(name, {});
			m->api_backed = true;
			return m;
		}
	}
	return nullptr;
}

std::string module_guest_path(rc::LoadedModule* m) {
	if (m->desc) return platform::vfs::to_guest(m->path);
	return "C:\\Windows\\System32\\" + m->name;
}

} // namespace

void register_host_dll(const char* name, std::initializer_list<std::pair<const char*, rc::HostFn>> exports) {
	auto& v = host_dlls()[lower(name)];
	for (auto& [n, fn] : exports) v.emplace_back(n, fn);
}

uint32_t make_vtable(std::initializer_list<rc::HostFn> slots, const char* name) {
	const uint32_t vt = galloc(4 * static_cast<uint32_t>(slots.size()));
	uint32_t i = 0;
	for (rc::HostFn fn : slots) {
		const std::string n = std::string(name) + "[" + std::to_string(i) + "]";
		wr32(vt + 4 * i++, fn ? rc::make_thunk(fn, n.c_str()) : 0);
	}
	return vt;
}

const Paths& paths() { return g_paths; }
void set_paths(Paths p) { g_paths = std::move(p); }
uint64_t ticks_ms() { return platform::clock::now_us() / 1000; }

uint32_t copy_out(uint32_t buf, uint32_t size, std::string_view s) {
	if (!buf || !size) return 0;
	const uint32_t n = std::min<uint32_t>(static_cast<uint32_t>(s.size()), size - 1);
	std::memcpy(gw(buf, n), s.data(), n);
	wr8(buf + n, 0);
	return n;
}

void set_last_error(uint32_t err) {
	if (auto* t = rc::current_thread()) wr32(t->teb + 0x34, err);
}
uint32_t last_error() {
	auto* t = rc::current_thread();
	return t ? rd32(t->teb + 0x34) : 0;
}

uint32_t gstrdup(std::string_view s) {
	const uint32_t a = galloc(static_cast<uint32_t>(s.size()) + 1, false);
	rc::write_cstr(a, s);
	return a;
}

// ------------------------------------------------- command line, environment

static uint32_t command_line() {
	if (!g_cmdline) g_cmdline = gstrdup("\"" + std::string(platform::vfs::kInstallRoot) + "\\Conquests\\Civ3Conquests.exe\"");
	return g_cmdline;
}

// The game's VC6 runtime asks for __MSVCRT_HEAP_SELECT; the
// environment above has nothing else either.

// ---------------------------------------------------------------- errors

static void debug_output(uint32_t text) {
	std::string s = cstr(text);
	while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
	if (!s.empty()) RC_INFO("OutputDebugStringA: %s", s.c_str());
}

// PF_FLOATING_POINT_PRECISION_ERRATA (the Pentium FDIV bug) and friends: no.

// ------------------------------------------------------------- modules

uint32_t load_library(const std::string& requested) {
	const std::string n = base_name(requested);
	if (auto* m = rc::find_loaded_module(n)) return m->base;
	if (const rc::ModuleDesc* d = rc::find_registered_module(n)) {
		auto host = platform::vfs::to_host(platform::vfs::absolute(requested.find_first_of("\\/") == std::string::npos
		                                           ? std::string(platform::vfs::kInstallRoot) + "\\Conquests\\" + d->name
		                                           : requested));
		std::error_code ec;
		if (!host || !std::filesystem::exists(*host, ec)) host = platform::vfs::to_host(std::string(platform::vfs::kInstallRoot) + "\\Conquests\\" + d->name);
		rc::LoadedModule* m = rc::map_module(d, *host);
		m->initialised = true;
		RC_INFO("running DllMain of %s", d->name);
		platform::host::rounds::guest_ran();
		rc::guest_call(d->entry, {m->base, 1, 0});
		return m->base;
	}
	if (auto* m = system_module(n)) return m->base;
	RC_INFO("LoadLibrary(%s): not available", requested.c_str());
	set_last_error(ERROR_MOD_NOT_FOUND);
	return 0;
}

uint32_t module_symbol(uint32_t handle, uint32_t name_ptr) {
	auto* m = handle == 0x400000 ? nullptr : rc::module_by_base(handle);
	if (!m) {
		set_last_error(ERROR_INVALID_HANDLE);
		return 0;
	}
	const std::string name = name_ptr < 0x10000 ? "#" + std::to_string(name_ptr) : cstr(name_ptr);
	if (uint32_t a = rc::module_export(m, name)) return a;
	if (m->api_backed) {
		if (rc::HostFn fn = rc::find_api(m->name, name)) return rc::make_thunk(fn, name.c_str());
	}
	RC_INFO("GetProcAddress(%s, %s): not found", m->name.c_str(), name.c_str());
	set_last_error(ERROR_PROC_NOT_FOUND);
	return 0;
}

uint32_t find_module(rc::Cpu& c, uint32_t value) {
	if (!value) return platform::module::game(c);
	const std::string n = base_name(cstr(value));
	if (n == "civ3conquests.exe") return 0x400000;
	if (auto* m = system_module(n)) return m->base;
	set_last_error(ERROR_MOD_NOT_FOUND);
	return 0;
}

uint32_t module_file(uint32_t h, uint32_t buf, uint32_t size) {
	std::string path = std::string(platform::vfs::kInstallRoot) + "\\Conquests\\Civ3Conquests.exe";
	if (h && h != 0x400000) {
		auto* m = rc::module_by_base(h);
		if (!m) {
			set_last_error(ERROR_MOD_NOT_FOUND);
			return 0;
		}
		path = module_guest_path(m);
	}
	return copy_out(buf, size, path);
}

} // namespace platform::host

namespace platform::process {

uint32_t command_line(rc::Cpu&) { return platform::host::command_line(); }
void debug_output(rc::Cpu&, uint32_t text) { platform::host::debug_output(text); }

uint32_t format_last_error(rc::Cpu&, uint32_t, uint32_t) {
	platform::host::set_last_error(platform::host::ERROR_CALL_NOT_IMPLEMENTED);
	return 0;
}

void make_guid(rc::Cpu& c, uint32_t destination) {
	static std::mt19937 rng{platform::clock::deterministic() ? 0x43495633u : std::random_device{}()};
	for (int i = 0; i < 4; ++i) rc::wr32(c.mem, destination + 4 * static_cast<uint32_t>(i), rng());
}

void uncaught_throw(rc::Cpu& c, uint32_t at, uint32_t object, uint32_t throw_info, std::string_view what) {
	// The ThrowInfo's catchable types (its 12), the first of them (their 4)
	// and its type descriptor (its 4), whose decorated name is at its 8.
	const uint32_t types = throw_info ? rc::rd32(c.mem, throw_info + 12) : 0;
	const uint32_t type = types && rc::rd32(c.mem, types) ? rc::rd32(c.mem, rc::rd32(c.mem, types + 4) + 4) : 0;
	const std::string what_text(what);
	if (!type) {
		RC_ERROR("C++ exception: object %08x, ThrowInfo %08x without types", object, throw_info);
	} else if (const std::string name = platform::host::cstr(type + 8); name == ".H") {
		RC_ERROR("C++ exception: int %s", what_text.c_str());
	} else {
		RC_ERROR("C++ exception: %s (\"%s\")", name.c_str(), what_text.c_str());
	}
	rc::trap(c, at, "uncaught C++ exception (guest exceptions are fatal)");
}

void runtime_error(rc::Cpu& c, uint32_t number, std::string_view message) {
	const std::string text(message);
	RC_ERROR("C runtime error %u: %s", number, text.c_str());
	platform::lifetime::terminate(c, 255);
	std::abort();
}

} // namespace platform::process

namespace platform::module {

Handle game(rc::Cpu&) { return 0x400000; }

Handle open(rc::Cpu&, uint32_t name) { return platform::host::load_library(platform::host::cstr(name)); }

void close(rc::Cpu&, Handle) {
	// Static destructors still use jgl after the game releases it.
}

uint32_t symbol(rc::Cpu&, Handle handle, uint32_t name) { return platform::host::module_symbol(handle, name); }
uint32_t ordinal(rc::Cpu&, Handle handle, uint16_t number) {
	return platform::host::module_symbol(handle, number);
}

uint32_t file_name(rc::Cpu&, Handle handle, uint32_t buffer, uint32_t size) {
	return platform::host::module_file(handle, buffer, size);
}

} // namespace platform::module
