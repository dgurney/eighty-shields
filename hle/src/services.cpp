// Small system DLLs: ADVAPI32 (registry), OLE32, COMDLG32, Immersion force
// feedback (IFC23), WSOCK32, and leftover KERNEL32 bits.
//
// None of these matter for single-player play; they answer the way a machine
// without the corresponding feature would.

#include "platform/process.h"
#include "platform/clock.h"
#include "hle/hle.h"
#include "platform/dialog.h"
#include "platform/vfs.h"
#include "platform/feedback.h"

#include <algorithm>
#include <cctype>
#include <random>
#include <string>
#include <string_view>

namespace hle {

// ------------------------------------------------------------- ADVAPI32
// The registry as GOG's installer leaves it. The exe (the 2006 build) reads
// the folders of Civilization III and Play the World from it (Install_Path),
// and Min_Install (for CD-based installs), which nothing sets: movies and
// music then load from the install directory.

namespace {
constexpr uint32_t HKEY_LOCAL_MACHINE = 0x80000002;
constexpr uint32_t REG_SZ = 1;

struct RegKey {
	uint32_t handle;
	const char* path; // under HKEY_LOCAL_MACHINE
	std::string install_path;
};
const RegKey g_reg_keys[] = {
	{0x00C1A301, "SOFTWARE\\Infogrames Interactive\\Civilization III", std::string(platform::vfs::kInstallRoot)},
	{0x00C1A302, "SOFTWARE\\Infogrames\\Civ3PTW", std::string(platform::vfs::kInstallRoot) + "\\civ3PTW"},
};

bool iequal(std::string_view a, std::string_view b) {
	return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
		       return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
	       });
}
} // namespace

HLE_API("advapi32", RegOpenKeyExA, 5) {
	const std::string path = A(1) ? cstr(A(1)) : "";
	RC_DEBUG("RegOpenKeyExA(%08x, %s)", A(0), path.c_str());
	for (const RegKey& k : g_reg_keys) {
		if (A(0) == HKEY_LOCAL_MACHINE && iequal(path, k.path)) {
			wr32(A(4), k.handle);
			return ERROR_SUCCESS;
		}
	}
	wrnz32(A(4), 0);
	return ERROR_FILE_NOT_FOUND;
}

HLE_API("advapi32", RegQueryValueExA, 6) {
	const uint32_t type = A(3), data = A(4), size = A(5);
	for (const RegKey& k : g_reg_keys) {
		if (A(0) != k.handle || !A(1) || !iequal(cstr(A(1)), "Install_Path")) continue;
		const uint32_t n = static_cast<uint32_t>(k.install_path.size()) + 1;
		wrnz32(type, REG_SZ);
		const uint32_t room = size ? rd32(size) : 0;
		if (size) wr32(size, n);
		if (!data) return ERROR_SUCCESS;
		if (room < n) return ERROR_MORE_DATA;
		rc::write_cstr(data, k.install_path);
		return ERROR_SUCCESS;
	}
	return ERROR_FILE_NOT_FOUND;
}

HLE_API("advapi32", RegCloseKey, 1) { return ERROR_SUCCESS; }

// The GameSpy code keeps a generated key under HKEY_CURRENT_USER. Without
// GameSpy there is nothing to keep it for, so it is never stored.
HLE_API("advapi32", RegCreateKeyExA, 9) {
	RC_DEBUG("RegCreateKeyExA(%08x, %s) refused", A(0), A(1) ? cstr(A(1)).c_str() : "");
	wrnz32(A(7), 0);
	return ERROR_ACCESS_DENIED;
}
HLE_API("advapi32", RegSetValueExA, 6) { return ERROR_INVALID_HANDLE; }

// ----------------------------------------------------------------- OLE32
// Only multiplayer (DirectPlay 8, XAudio2 voice) creates COM objects.

HLE_API("ole32", CoCreateInstance, 5) {
	wrnz32(A(4), 0);
	return 0x80040154; // REGDB_E_CLASSNOTREG
}

HLE_API("ole32", CoCreateGuid, 1) {
	platform::process::make_guid(c, A(0));
	return 0;
}

// The exe imports it, and nothing in its code calls it.
HLE_API("kernel32", WinExec, 2) {
	RC_INFO("WinExec(%s) ignored", cstr(A(0)).c_str());
	return 2; // ERROR_FILE_NOT_FOUND
}

// -------------------------------------------------------------- COMDLG32
namespace {
uint32_t choose_file(rc::Cpu& c, uint32_t ofn, platform::dialog::Kind kind) {
	// OPENFILENAMEA's guest pointers and byte capacities.
	const uint32_t file = rd32(ofn + 28), title = rd32(ofn + 36);
	const auto field = [&](uint32_t offset) {
		const uint32_t p = rd32(ofn + offset);
		return p ? cstr(p) : std::string{};
	};
	platform::dialog::Request request{kind, {}, field(28), field(44), field(60)};
	for (uint32_t at = rd32(ofn + 12); at && rd8(at);) {
		auto description = cstr(at);
		at += static_cast<uint32_t>(description.size() + 1);
		auto patterns = cstr(at);
		at += static_cast<uint32_t>(patterns.size() + 1);
		request.filters.push_back({std::move(description), std::move(patterns)});
	}
	const auto path = platform::dialog::choose(c, request);
	if (!path || path->size() >= rd32(ofn + 32)) return 0;
	const size_t name = path->find_last_of('\\') + 1;
	const size_t dot = path->find_last_of('.');
	rc::write_cstr(file, *path);
	const uint32_t capacity = rd32(ofn + 40);
	if (title && capacity) rc::write_cstr(title, path->substr(name, capacity - 1));
	wr16(ofn + 56, static_cast<uint16_t>(name));
	wr16(ofn + 58, dot != std::string::npos && dot >= name ? static_cast<uint16_t>(dot + 1) : 0);
	return 1;
}
} // namespace

HLE_API("comdlg32", GetOpenFileNameA, 1) { return choose_file(c, A(0), platform::dialog::Kind::open); }
HLE_API("comdlg32", GetSaveFileNameA, 1) { return choose_file(c, A(0), platform::dialog::Kind::save); }

// ----------------------------------------------------------------- IFC23
// Immersion TouchSense mice. CreateDevice returning NULL disables it.

namespace {
// __thiscall with n stack arguments: the callee pops them.
template <int N> void thiscall_ret0(rc::Cpu& c) {
	c.eax = 0;
	c.esp += 4 + 4 * N;
}
void imm_project_ctor(rc::Cpu& c) {
	c.eax = c.ecx;
	c.esp += 4;
}
const ApiRegistrar reg_imm[] = {
	{"ifc23", "??0CImmProject@@QAE@XZ", imm_project_ctor},
	{"ifc23", "??1CImmProject@@QAE@XZ", thiscall_ret0<0>},
	{"ifc23", "?CreateEffect@CImmProject@@QAEPAVCImmCompoundEffect@@PBDPAVCImmDevice@@K@Z", thiscall_ret0<3>},
	{"ifc23", "?OpenFile@CImmProject@@QAEHPBDPAVCImmDevice@@@Z", thiscall_ret0<2>},
	{"ifc23", "?Start@CImmProject@@QAEHPBDKKPAVCImmDevice@@@Z", thiscall_ret0<4>},
	{"ifc23", "?Stop@CImmProject@@QAEHPBD@Z", thiscall_ret0<1>},
};
} // namespace

// static CImmDevice* __cdecl CImmDevice::CreateDevice(HINSTANCE, HWND)
HLE_CDECL_AS("ifc23", "?CreateDevice@CImmDevice@@SAPAV1@PAUHINSTANCE__@@PAUHWND__@@@Z", ImmCreateDevice) {
	return platform::feedback::create_device(c, A(0), A(1));
}

// --------------------------------------------------------------- WSOCK32
// Internet/LAN game hosting (GameSpy). Networking is reported as down.

namespace {
uint32_t g_wsa_error = 0;
constexpr uint32_t WSAENETDOWN = 10050;
} // namespace

HLE_API("wsock32", WSAStartup, 2) {
	const uint32_t p = A(1);
	if (p) {
		std::memset(gw(p, 400), 0, 400);
		wr16(p, 0x0101);
		wr16(p + 2, 0x0202);
		rc::write_cstr(p + 4, "Civ3 Remaster sockets (disabled)");
	}
	return 0;
}
HLE_API("wsock32", WSACleanup, 0) { return 0; }
HLE_API("wsock32", WSAGetLastError, 0) { return g_wsa_error; }
HLE_API("wsock32", socket, 3) {
	g_wsa_error = WSAENETDOWN;
	return 0xFFFFFFFF;
}
HLE_API("wsock32", closesocket, 1) { return 0; }
HLE_API("wsock32", bind, 3) { g_wsa_error = WSAENETDOWN; return 0xFFFFFFFF; }
HLE_API("wsock32", getsockname, 3) { g_wsa_error = WSAENETDOWN; return 0xFFFFFFFF; }
HLE_API("wsock32", send, 4) { g_wsa_error = WSAENETDOWN; return 0xFFFFFFFF; }
HLE_API("wsock32", sendto, 6) { g_wsa_error = WSAENETDOWN; return 0xFFFFFFFF; }
HLE_API("wsock32", recv, 4) { g_wsa_error = WSAENETDOWN; return 0xFFFFFFFF; }
HLE_API("wsock32", recvfrom, 6) { g_wsa_error = WSAENETDOWN; return 0xFFFFFFFF; }
HLE_API("wsock32", select, 5) { g_wsa_error = WSAENETDOWN; return 0xFFFFFFFF; }
HLE_API("wsock32", connect, 3) { g_wsa_error = WSAENETDOWN; return 0xFFFFFFFF; }
HLE_API("wsock32", ioctlsocket, 3) { g_wsa_error = WSAENETDOWN; return 0xFFFFFFFF; }
HLE_API("wsock32", setsockopt, 5) { g_wsa_error = WSAENETDOWN; return 0xFFFFFFFF; }
HLE_API("wsock32", shutdown, 2) { return 0; }
HLE_API("wsock32", gethostbyname, 1) { g_wsa_error = 11001; return 0; } // WSAHOST_NOT_FOUND
HLE_API("wsock32", __WSAFDIsSet, 2) { return 0; }
HLE_API("wsock32", htons, 1) { return __builtin_bswap16(static_cast<uint16_t>(A(0))); }
HLE_API("wsock32", ntohs, 1) { return __builtin_bswap16(static_cast<uint16_t>(A(0))); }
HLE_API("wsock32", htonl, 1) { return __builtin_bswap32(A(0)); }
HLE_API("wsock32", inet_addr, 1) {
	unsigned a, b, cc, d;
	if (std::sscanf(cstr(A(0)).c_str(), "%u.%u.%u.%u", &a, &b, &cc, &d) != 4) return 0xFFFFFFFF;
	return a | (b << 8) | (cc << 16) | (d << 24);
}
HLE_API("wsock32", inet_ntoa, 1) {
	static uint32_t buf = 0;
	if (!buf) buf = galloc(16);
	const uint32_t v = A(0);
	char s[16];
	std::snprintf(s, sizeof s, "%u.%u.%u.%u", v & 255, (v >> 8) & 255, (v >> 16) & 255, v >> 24);
	rc::write_cstr(buf, s);
	return buf;
}

// -------------------------------------------------------------- KERNEL32

HLE_API("kernel32", FormatMessageA, 7) {
	set_last_error(ERROR_CALL_NOT_IMPLEMENTED);
	return 0;
}

HLE_API("kernel32", DebugBreak, 0) {
	RC_WARN("guest DebugBreak() from %08x ignored", rd32(c.esp));
	return 0;
}

} // namespace hle

namespace platform::feedback {

// The platform exposes no IFC force-feedback device, as a system without
// an Immersion driver does. Both entry points share this capability query.
uint32_t create_device(rc::Cpu&, uint32_t, uint32_t) { return 0; }

} // namespace platform::feedback

namespace platform::process {
void make_guid(rc::Cpu& c, uint32_t destination) {
	static std::mt19937 rng{platform::clock::deterministic() ? 0x43495633u : std::random_device{}()};
	for (int i = 0; i < 4; ++i) rc::wr32(c.mem, destination + 4 * static_cast<uint32_t>(i), rng());
}
}
