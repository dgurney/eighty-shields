// binkw32: RAD's Bink player, the 16 functions the exe imports, rebuilt on
// FFmpeg and SDL audio (hle/bink.h).
//
// The exe plays its movies through one player object: BinkOpen,
// BinkBufferOpen on its window, BinkBufferSetOffset,
// then loop { while (BinkWait) pump input; BinkDoFrame; BinkCopyToBuffer;
// BinkGetRects; BinkBufferBlit; BinkNextFrame } until the last frame, or
// until a key or click clears its "playing" flag; then BinkClose and
// BinkBufferClose. It reads a few public fields of the BINK and BINKBUFFER
// structs, so both are guest allocations laid out like the Bink 1.x SDK's
// bink.h (offsets checked against the exe and the original binkw32.dll), and
// the player state lives on the host, found by the struct's guest address.
//
// The BinkBuffer is a 32-bit pixel buffer (BINKSURFACE32: B,G,R,0) in guest
// memory. Blitting it draws straight into the virtual display's screen buffer
// at the window position given by BinkBufferSetOffset, bypassing jgl like the
// real BinkBuffer, which drew onto the window with DirectDraw or a DIB.
//
// The exe calls BinkSetSoundSystem only when sound.dll has a DirectSound
// object, and the replacement sound.dll has none, so the real Bink would use
// its own DirectSound output. Here the sound always goes to SDL.
//
// Debugging aids:
//   CIV3R_BINK_REPLACE=<file>      open this file (host or guest path) instead
//                                  of whatever movie the game asks for
//   CIV3R_BINK_AUDIO_DUMP=<x.wav>  write the movie's audio as it is queued

#include "hle/bink.h"
#include "platform/movie.h"
#include "platform/clock.h"
#include "hle/config.h"
#include "hle/display.h"
#include "hle/hle.h"
#include "hle/user.h"
#include "platform/vfs.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <thread>
#include <unordered_map>

namespace hle {

namespace {

// BINK (bink.h). Everything after Paused is the real DLL's private state.
constexpr uint32_t kBinkSize = 0x400;
constexpr uint32_t BINK_Width = 0x00, BINK_Height = 0x04, BINK_Frames = 0x08, BINK_FrameNum = 0x0c,
                   BINK_LastFrameNum = 0x10, BINK_FrameRate = 0x14, BINK_FrameRateDiv = 0x18,
                   BINK_ReadError = 0x1c, BINK_OpenFlags = 0x20, BINK_Size = 0x28,
                   BINK_FrameRects = 0x34, // 8 x {Left, Top, Width, Height}
                   BINK_NumRects = 0xb4, BINK_NumTracks = 0xf0, BINK_Paused = 0xfc;

// BINKBUFFER (bink.h). The exe reads Height, SurfaceType, Buffer and BufferPitch.
constexpr uint32_t kBufferSize = 0x100;
constexpr uint32_t BB_Width = 0x00, BB_Height = 0x04, BB_WindowWidth = 0x08, BB_WindowHeight = 0x0c,
                   BB_SurfaceType = 0x10, BB_Buffer = 0x14, BB_BufferPitch = 0x18, BB_destx = 0x50,
                   BB_desty = 0x54, BB_wndx = 0x58, BB_wndy = 0x5c, BB_wnd = 0x60;

// BinkOpen flags we cannot honour: the "name" is a file handle or a memory block.
constexpr uint32_t BINKFILEHANDLE = 0x00800000, BINKFROMMEMORY = 0x04000000;
// The surface type BinkBufferOpen picks: B,G,R,0 bytes.
constexpr uint32_t BINKSURFACE32 = 3;

struct Player {
	std::unique_ptr<bink::Movie> movie;
	uint32_t index = 0; // frames advanced since the start; paces BinkWait (FrameNum may wrap)
};
std::unordered_map<uint32_t, Player> g_players; // by BINK address

struct BinkBuffer {
	uint32_t hwnd = 0;
	uint32_t pixels = 0, pitch = 0;
	int32_t x = 0, y = 0; // screen position (BinkBufferSetOffset)
};
std::unordered_map<uint32_t, BinkBuffer> g_buffers; // by BINKBUFFER address

// All calls come from the game's main thread, which runs the player loop.
// Handles only come from BinkOpen/BinkBufferOpen; any other is an HLE bug.
Player& player(rc::Cpu& c, uint32_t bink) {
	auto it = g_players.find(bink);
	if (it == g_players.end()) rc::trap(c, rd32(c.esp), "binkw32: unknown HBINK");
	return it->second;
}
BinkBuffer& buffer(rc::Cpu& c, uint32_t bb) {
	auto it = g_buffers.find(bb);
	if (it == g_buffers.end()) rc::trap(c, rd32(c.esp), "binkw32: unknown HBINKBUFFER");
	return it->second;
}

std::string lower(std::string s) {
	for (auto& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	return s;
}

// The file to play for a name the game passed, honouring CIV3R_BINK_REPLACE.
std::optional<std::filesystem::path> movie_path(const std::string& guest) {
	if (const char* r = std::getenv("CIV3R_BINK_REPLACE"); r && *r) {
		RC_INFO("bink: CIV3R_BINK_REPLACE: playing %s instead of %s", r, guest.c_str());
		if (r[0] == '/') return std::filesystem::path(r);
		return platform::vfs::to_host(r);
	}
	return platform::vfs::to_host(guest);
}

// Copies the buffer's rects (from BinkGetRects, so within the buffer) to the
// screen, clipped to it.
void blit(const BinkBuffer& bb, uint32_t rects, uint32_t count) {
	const auto mode = display::current_mode();
	const int32_t ox = bb.x, oy = bb.y;
	uint32_t* screen = display::screen();
	const uint32_t spitch = display::screen_pitch();
	for (uint32_t i = 0; i < count; ++i) {
		const uint32_t r = rects + 16 * i;
		int32_t l = static_cast<int32_t>(rd32(r)), t = static_cast<int32_t>(rd32(r + 4));
		int32_t rr = l + static_cast<int32_t>(rd32(r + 8)), b = t + static_cast<int32_t>(rd32(r + 12));
		l = std::max(l, -ox);
		t = std::max(t, -oy);
		rr = std::min(rr, static_cast<int32_t>(mode.width) - ox);
		b = std::min(b, static_cast<int32_t>(mode.height) - oy);
		if (l >= rr || t >= b) continue;
		for (int32_t y = t; y < b; ++y)
			std::memcpy(screen + static_cast<size_t>(y + oy) * spitch + (l + ox),
			            gm() + bb.pixels + static_cast<size_t>(y) * bb.pitch + static_cast<size_t>(l) * 4,
			            static_cast<size_t>(rr - l) * 4);
		display::damage(l + ox, t + oy, rr - l, b - t);
	}
	display::present();
}

} // namespace

// ----------------------------------------------------------------- movies

// HBINK BinkOpen(const char* name, U32 flags)
HLE_API_AS("binkw32", "_BinkOpen@8", BinkOpen, 2) {
	return platform::movie::open(c, A(0), A(1));
}

// void BinkClose(HBINK)
HLE_API_AS("binkw32", "_BinkClose@4", BinkClose, 1) {
	return platform::movie::close(c, A(0));
}

// S32 BinkDoFrame(HBINK): decompresses frame FrameNum. 0 = not skipped.
HLE_API_AS("binkw32", "_BinkDoFrame@4", BinkDoFrame, 1) {
	return platform::movie::decode(c, A(0));
}

// void BinkNextFrame(HBINK): advances FrameNum, looping after the last frame.
HLE_API_AS("binkw32", "_BinkNextFrame@4", BinkNextFrame, 1) {
	return platform::movie::next(c, A(0));
}

// S32 BinkWait(HBINK): non-zero while it is too early to show frame FrameNum.
// The exe calls it in a loop that pumps input; a short sleep keeps that loop
// from spinning a core without delaying the frame.
HLE_API_AS("binkw32", "_BinkWait@4", BinkWait, 1) {
	return platform::movie::wait(c, A(0));
}

// S32 BinkCopyToBuffer(HBINK, void* dest, S32 destpitch, U32 destheight,
//                      U32 destx, U32 desty, U32 flags). The exe passes the
// BinkBuffer's own SurfaceType as flags, so the format is BINKSURFACE32.
HLE_API_AS("binkw32", "_BinkCopyToBuffer@28", BinkCopyToBuffer, 7) {
	return platform::movie::copy(c, A(0), A(1), A(2), A(3), A(4), A(5), A(6));
}

// S32 BinkGetRects(HBINK, U32 flags): the parts of the frame that changed,
// in FrameRects. Always the whole frame.
HLE_API_AS("binkw32", "_BinkGetRects@8", BinkGetRects, 2) {
	return platform::movie::rectangles(c, A(0), A(1));
}

// void BinkSetIOSize(U32): FFmpeg does its own buffering.
HLE_API_AS("binkw32", "_BinkSetIOSize@4", BinkSetIOSize, 1) {
	return platform::movie::io_size(c, A(0));
}

// Imported but never called: the replacement sound.dll has no DirectSound object.
HLE_API_AS("binkw32", "_BinkSetSoundSystem@8", BinkSetSoundSystem, 2) {
	return platform::movie::sound_system(c, A(0), A(1));
}
// Imported only for its address, which the exe would pass to BinkSetSoundSystem.
HLE_API_AS("binkw32", "_BinkOpenDirectSound@4", BinkOpenDirectSound, 1) {
	return platform::movie::direct_sound(c, A(0));
}

// ---------------------------------------------------------------- buffers

// HBINKBUFFER BinkBufferOpen(HWND, U32 width, U32 height, U32 flags)
HLE_API_AS("binkw32", "_BinkBufferOpen@16", BinkBufferOpen, 4) {
	return platform::movie::buffer_open(c, A(0), A(1), A(2), A(3));
}

// void BinkBufferClose(HBINKBUFFER)
HLE_API_AS("binkw32", "_BinkBufferClose@4", BinkBufferClose, 1) {
	return platform::movie::buffer_close(c, A(0));
}

// S32 BinkBufferLock(HBINKBUFFER): Buffer is always valid.
HLE_API_AS("binkw32", "_BinkBufferLock@4", BinkBufferLock, 1) {
	return platform::movie::buffer_lock(c, A(0));
}
HLE_API_AS("binkw32", "_BinkBufferUnlock@4", BinkBufferUnlock, 1) {
	return platform::movie::buffer_unlock(c, A(0));
}

// void BinkBufferBlit(HBINKBUFFER, BINKRECT* rects, U32 count)
HLE_API_AS("binkw32", "_BinkBufferBlit@12", BinkBufferBlit, 3) {
	return platform::movie::buffer_blit(c, A(0), A(1), A(2));
}

// S32 BinkBufferSetOffset(HBINKBUFFER, S32 destx, S32 desty): where in the
// window's client area the movie appears.
HLE_API_AS("binkw32", "_BinkBufferSetOffset@12", BinkBufferSetOffset, 3) {
	return platform::movie::buffer_offset(c, A(0), A(1), A(2));
}

} // namespace hle

namespace platform::movie {
using namespace hle;

uint32_t open([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t path, [[maybe_unused]] uint32_t open_flags) {
	const uint32_t flags = open_flags;
	if (flags & (BINKFILEHANDLE | BINKFROMMEMORY))
		rc::trap(c, rd32(c.esp), "BinkOpen: file handles and memory movies are not supported");
	const std::string guest = cstr(path);
	if (config().skip_intro && lower(guest).ends_with("civcomplete.bik")) {
		RC_INFO("BinkOpen(%s): skipped ([Debug] SkipIntro)", guest.c_str());
		return 0;
	}
	if (platform::clock::deterministic()) {
		// Movie pacing follows the audio device, which no virtual clock controls.
		RC_INFO("BinkOpen(%s): skipped in deterministic mode", guest.c_str());
		return 0;
	}
	const auto host = movie_path(guest);
	std::string error = "bad path";
	auto movie = host ? bink::Movie::open(*host, &error) : nullptr;
	if (!movie) {
		// The game skips a movie it cannot open.
		RC_WARN("BinkOpen(%s): %s", guest.c_str(), error.c_str());
		return 0;
	}
	const uint32_t b = galloc(kBinkSize);
	wr32(b + BINK_Width, movie->width());
	wr32(b + BINK_Height, movie->height());
	wr32(b + BINK_Frames, movie->frames());
	wr32(b + BINK_FrameNum, 1);
	wr32(b + BINK_LastFrameNum, 0);
	wr32(b + BINK_FrameRate, movie->fps_num());
	wr32(b + BINK_FrameRateDiv, movie->fps_den());
	wr32(b + BINK_ReadError, 0);
	wr32(b + BINK_OpenFlags, flags);
	wr32(b + BINK_Size, static_cast<uint32_t>(std::min<uint64_t>(movie->file_size(), UINT32_MAX)));
	wr32(b + BINK_NumRects, 0xFFFFFFFF); // no BinkGetRects yet
	wr32(b + BINK_NumTracks, movie->audio_tracks());
	wr32(b + BINK_Paused, 0);
	RC_INFO("BinkOpen(%s): %ux%u, %u frames at %.3f fps, %u audio track(s) -> %08x", guest.c_str(), movie->width(),
	        movie->height(), movie->frames(), static_cast<double>(movie->fps_num()) / movie->fps_den(),
	        movie->audio_tracks(), b);
	g_players[b].movie = std::move(movie);
	return b;
}

uint32_t close([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t handle) {
	const uint32_t b = handle;
	if (!g_players.erase(b)) rc::trap(c, rd32(c.esp), "binkw32: unknown HBINK"); // erasing stops the sound
	RC_INFO("BinkClose(%08x) at frame %u of %u", b, rd32(b + BINK_FrameNum), rd32(b + BINK_Frames));
	gfree(b);
	return 0;
}

uint32_t decode([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t handle) {
	const uint32_t b = handle;
	Player& p = player(c, b);
	const uint32_t n = rd32(b + BINK_FrameNum);
	if (!p.movie->decode_to(n)) wr32(b + BINK_ReadError, 1);
	wr32(b + BINK_LastFrameNum, n);
	// The clock (and the sound) starts with the first picture.
	p.movie->start();
	if (rc::log_enabled(rc::LogLevel::trace))
		RC_TRACE("bink: frame %u due %.3f s, clock %.3f s", n,
		         static_cast<double>(p.index) * p.movie->fps_den() / p.movie->fps_num(), p.movie->clock());
	return 0;
}

uint32_t next([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t handle) {
	const uint32_t b = handle;
	Player& p = player(c, b);
	const uint32_t n = rd32(b + BINK_FrameNum);
	wr32(b + BINK_FrameNum, n >= p.movie->frames() ? 1 : n + 1);
	++p.index;
	return 0;
}

uint32_t wait([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t handle) {
	Player& p = player(c, handle);
	if (!p.movie->started()) return 0; // before the first BinkDoFrame
	const double due = static_cast<double>(p.index) * p.movie->fps_den() / p.movie->fps_num();
	const double ahead = due - p.movie->clock();
	if (ahead <= 0) return 0;
	std::this_thread::sleep_for(std::chrono::duration<double>(std::min(ahead, 0.002)));
	return 1;
}

uint32_t copy([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t handle, [[maybe_unused]] uint32_t destination, [[maybe_unused]] uint32_t dest_pitch, [[maybe_unused]] uint32_t height, [[maybe_unused]] uint32_t x, [[maybe_unused]] uint32_t y, [[maybe_unused]] uint32_t format) {
	const uint32_t dest = destination, pitch = dest_pitch, rows = height, dx = x, dy = y;
	player(c, handle).movie->copy_to(gm() + dest + static_cast<size_t>(dy) * pitch + static_cast<size_t>(dx) * 4, pitch,
	                               rows - dy);
	return 0;
}

uint32_t rectangles([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t handle, [[maybe_unused]] uint32_t format) {
	const uint32_t b = handle;
	wr32(b + BINK_FrameRects, 0);
	wr32(b + BINK_FrameRects + 4, 0);
	wr32(b + BINK_FrameRects + 8, rd32(b + BINK_Width));
	wr32(b + BINK_FrameRects + 12, rd32(b + BINK_Height));
	wr32(b + BINK_NumRects, 1);
	return 1;
}

uint32_t io_size([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t size) { return 0; }

uint32_t sound_system([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t factory, [[maybe_unused]] uint32_t device) { return 1; }

uint32_t use_direct_sound(rc::Cpu& c, uint32_t device) { return sound_system(c, 0, device); }

uint32_t direct_sound([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t device) { return 0; }

uint32_t buffer_open([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t window, [[maybe_unused]] uint32_t width, [[maybe_unused]] uint32_t height, [[maybe_unused]] uint32_t open_flags) {
	const uint32_t hwnd = window, w = width, h = height;
	const uint32_t bb = galloc(kBufferSize);
	const uint32_t pixels = galloc(w * h * 4);
	wr32(bb + BB_Width, w);
	wr32(bb + BB_Height, h);
	wr32(bb + BB_WindowWidth, w);
	wr32(bb + BB_WindowHeight, h);
	wr32(bb + BB_SurfaceType, BINKSURFACE32);
	wr32(bb + BB_Buffer, pixels);
	wr32(bb + BB_BufferPitch, w * 4);
	wr32(bb + BB_wnd, hwnd);
	g_buffers[bb] = BinkBuffer{hwnd, pixels, w * 4, 0, 0};
	RC_DEBUG("BinkBufferOpen(%08x, %ux%u, %08x) -> %08x", hwnd, w, h, open_flags, bb);
	return bb;
}

uint32_t buffer_close([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t handle) {
	const uint32_t p = handle;
	gfree(buffer(c, p).pixels);
	g_buffers.erase(p);
	gfree(p);
	return 0;
}

uint32_t buffer_lock([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t handle) { return 1; }

uint32_t buffer_unlock([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t handle) { return 1; }

uint32_t buffer_blit([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t handle, [[maybe_unused]] uint32_t rects, [[maybe_unused]] uint32_t count) {
	blit(buffer(c, handle), rects, count);
	return 0;
}

uint32_t buffer_offset([[maybe_unused]] rc::Cpu& c, [[maybe_unused]] uint32_t handle, [[maybe_unused]] uint32_t x, [[maybe_unused]] uint32_t y) {
	const uint32_t p = handle;
	BinkBuffer& bb = buffer(c, p);
	// The offset plus the window origin, from ClientToScreen in the real DLL ((0, 0) if that fails).
	user::WindowInfo wi;
	user::window_info(bb.hwnd, &wi);
	bb.x = static_cast<int32_t>(x) + wi.x;
	bb.y = static_cast<int32_t>(y) + wi.y;
	wr32(p + BB_destx, static_cast<uint32_t>(bb.x));
	wr32(p + BB_desty, static_cast<uint32_t>(bb.y));
	wr32(p + BB_wndx, x);
	wr32(p + BB_wndy, y);
	return 1;
}

} // namespace platform::movie
