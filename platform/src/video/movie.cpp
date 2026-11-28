#include "platform/log.h"
#include "platform/host/bink.h"
#include "platform/movie.h"
#include "platform/host/rounds.h"
#include "platform/clock.h"
#include "platform/host/config.h"
#include "platform/host/display.h"
#include "platform/window.h"
#include "platform/vfs.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <thread>
#include <limits>
#include <vector>

namespace platform::movie {

using namespace platform::host;
namespace display = platform::host::display;

struct Playback {
	std::unique_ptr<bink::Movie> movie;
	std::vector<uint32_t> pixels;
	int32_t x, y;
	uint32_t frame_number = 1;
};

namespace {
std::string lower(std::string s) {
	for (auto& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	return s;
}

// The file to play for a name the game passed, honouring CIV3R_BINK_REPLACE.
std::optional<std::filesystem::path> movie_path(const std::string& guest) {
	if (const char* r = std::getenv("CIV3R_BINK_REPLACE"); r && *r) {
		PLATFORM_INFO("bink: CIV3R_BINK_REPLACE: playing %s instead of %s", r, guest.c_str());
		if (r[0] == '/') return std::filesystem::path(r);
		return platform::vfs::to_host(r);
	}
	return platform::vfs::to_host(guest);
}

// BinkGetRects supplies the full decoded frame. Clip that rectangle to
// the screen before presenting it, including when its origin is negative.
void present(const Playback& p) {
	const auto mode = display::current_mode();
	const int64_t x = p.x, y = p.y;
	const int64_t left = std::max<int64_t>(0, -x), top = std::max<int64_t>(0, -y);
	const int64_t right = std::min<int64_t>(p.movie->width(), mode.width - x);
	const int64_t bottom = std::min<int64_t>(p.movie->height(), mode.height - y);
	if (left < right && top < bottom) {
		for (int64_t row = top; row < bottom; ++row) {
			uint32_t* dst = display::screen() + (row + y) * display::screen_pitch() + left + x;
			const uint32_t* src = p.pixels.data() + row * p.movie->width() + left;
			std::copy_n(src, right - left, dst);
		}
		display::damage(left + x, top + y, right - left, bottom - top);
	}
	display::present();
}
} // namespace

Playback* open(const char* path, int32_t x, int32_t y) {
	host::rounds::effect("movie::open");
	const std::string name(path);
	if (config().skip_intro && lower(name).ends_with("civcomplete.bik")) return nullptr;
	// Movie pacing follows the audio device, which no virtual clock controls.
	if (platform::clock::deterministic()) return nullptr;
	const auto host = movie_path(name);
	std::string error = "bad path";
	auto movie = host ? bink::Movie::open(*host, &error) : nullptr;
	if (!movie) {
		PLATFORM_WARN("BinkOpen(%s): %s", path, error.c_str());
		return nullptr;
	}
	const uint64_t pixels = uint64_t{movie->width()} * movie->height();
	if (pixels > std::vector<uint32_t>().max_size()) return nullptr;
	const platform::Rect frame = platform::window::bounds().value_or(platform::Rect{});
	PLATFORM_INFO("BinkOpen(%s): %ux%u, %u frames", path, movie->width(), movie->height(), movie->frames());
	return new Playback{std::move(movie), std::vector<uint32_t>(static_cast<size_t>(pixels)), x + frame.left, y + frame.top};
}

void close(Playback* p) {
	if (p) host::rounds::effect("movie::close");
	delete p;
}

bool waiting(const Playback& p) {
	if (!p.movie->started()) return false;
	const double due = static_cast<double>(p.frame_number - 1) * p.movie->fps_den() / p.movie->fps_num();
	const double ahead = due - p.movie->clock();
	if (ahead <= 0) return false;
	std::this_thread::sleep_for(std::chrono::duration<double>(std::min(ahead, 0.002)));
	return true;
}

bool frame(Playback& p) {
	host::rounds::effect("movie::decode");
	p.movie->decode_to(p.frame_number);
	p.movie->start();
	p.movie->copy_to(reinterpret_cast<uint8_t*>(p.pixels.data()), ptrdiff_t{4} * p.movie->width(), p.movie->height());
	present(p);
	if (p.frame_number == p.movie->frames()) return false;
	++p.frame_number;
	return true;
}
} // namespace platform::movie
