// Small system DLLs: ADVAPI32 (registry), OLE32, SHELL32, COMDLG32, the Steam
// API, Immersion force feedback (IFC23), WSOCK32, and leftover KERNEL32 bits.
//
// None of these matter for single-player play; they answer the way a machine
// without the corresponding feature would.

#include "hle/clock.h"
#include "hle/hle.h"
#include "platform/vfs.h"

#include <algorithm>
#include <cctype>
#include <random>
#include <string>
#include <string_view>

namespace hle {

// ------------------------------------------------------------- ADVAPI32
// The registry as GOG's installer leaves it. GOG's exe (the 2006 build) reads
// the folders of Civilization III and Play the World from it (Install_Path),
// where Steam's has "..\" and "..\Civ3PTW" built in. Both read Min_Install
// (for CD-based installs), which nothing sets: movies and music then load
// from the install directory.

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

// GOG's GameSpy code keeps a generated key under HKEY_CURRENT_USER. Without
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
	static std::mt19937 rng{clock::deterministic() ? 0x43495633u : std::random_device{}()};
	for (int i = 0; i < 4; ++i) wr32(A(0) + 4 * static_cast<uint32_t>(i), rng());
	return 0;
}

// --------------------------------------------------------------- SHELL32
// Used only to relaunch through Civ3Restarter.exe for Steam lobby invites.

HLE_API("shell32", ShellExecuteA, 6) {
	RC_INFO("ShellExecuteA(%s %s) ignored", A(2) ? cstr(A(2)).c_str() : "", A(3) ? cstr(A(3)).c_str() : "");
	return 2; // SE_ERR_FNF
}

// GOG's exe imports it, and nothing in its code calls it.
HLE_API("kernel32", WinExec, 2) {
	RC_INFO("WinExec(%s) ignored", cstr(A(0)).c_str());
	return 2; // ERROR_FILE_NOT_FOUND
}

// -------------------------------------------------------------- COMDLG32
// Only with WindowsFileBox=1; behave as if the user cancelled.

HLE_API("comdlg32", GetOpenFileNameA, 1) { return 0; }
HLE_API("comdlg32", GetSaveFileNameA, 1) { return 0; }

// ------------------------------------------------------------- steam_api
// Steam is there but offline: SteamAPI_Init succeeds and the user is not
// logged on. The game then runs like GOG's, which has no Steam code: no
// "Steam must be running" message at start-up, and multiplayer without Steam
// lobbies (docs/re/exe-os.md 8.1). Only ISteamUser exists, for BLoggedOn;
// its other methods are reached only when logged on. Every other interface
// is NULL, which the multiplayer code checks for.

namespace {
template <int Index> void steam_user_unreached(rc::Cpu& c) {
	rc::trap(c, rd32(c.esp), ("ISteamUser method " + std::to_string(Index) + " called while offline").c_str());
}
uint32_t steam_user_logged_on(rc::Cpu&) { return 0; }

uint32_t steam_user() {
	static const uint32_t obj = [] {
		const uint32_t o = galloc(4);
		// GetHSteamUser, BLoggedOn, GetSteamID, ... DecompressVoice (11) is the
		// last one the game uses.
		wr32(o, make_vtable({steam_user_unreached<0>, thiscall<steam_user_logged_on, 0>, steam_user_unreached<2>,
		                     steam_user_unreached<3>, steam_user_unreached<4>, steam_user_unreached<5>,
		                     steam_user_unreached<6>, steam_user_unreached<7>, steam_user_unreached<8>,
		                     steam_user_unreached<9>, steam_user_unreached<10>, steam_user_unreached<11>},
		                    "ISteamUser"));
		return o;
	}();
	return obj;
}
} // namespace

HLE_CDECL("steam_api", SteamAPI_RestartAppIfNecessary) { return 0; }
HLE_CDECL("steam_api", SteamAPI_Init) { return 1; }
HLE_CDECL("steam_api", SteamAPI_Shutdown) { return 0; }
HLE_CDECL("steam_api", SteamAPI_RunCallbacks) { return 0; }
HLE_CDECL("steam_api", SteamAPI_RegisterCallback) { return 0; }
HLE_CDECL("steam_api", SteamAPI_UnregisterCallback) { return 0; }
HLE_CDECL("steam_api", SteamAPI_RegisterCallResult) { return 0; }
HLE_CDECL("steam_api", SteamAPI_UnregisterCallResult) { return 0; }
HLE_CDECL("steam_api", SteamUser) { return steam_user(); }
HLE_CDECL("steam_api", SteamFriends) { return 0; }
HLE_CDECL("steam_api", SteamMatchmaking) { return 0; }
HLE_CDECL("steam_api", SteamNetworking) { return 0; }
HLE_CDECL("steam_api", SteamController) { return 0; }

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
HLE_CDECL_AS("ifc23", "?CreateDevice@CImmDevice@@SAPAV1@PAUHINSTANCE__@@PAUHWND__@@@Z", ImmCreateDevice) { return 0; }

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
