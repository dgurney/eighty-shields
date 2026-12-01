// Opening SDL's default playback device without waiting on it forever
// (playback_stream.h).

#include "audio/playback_stream.h"

#include "platform/log.h"

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace platform::host {

namespace {

// SDL's PipeWire backend waits without limit for a new stream to start, and a
// sink whose card another program holds exclusively (a bit-perfect or DSD
// player, say) never starts until that program lets go. A healthy device opens
// in milliseconds.
constexpr auto kOpenWait = std::chrono::seconds(2);

struct Attempt {
	std::mutex mx;
	std::condition_variable cv;
	bool done = false;
	bool abandoned = false;
	SDL_AudioStream* stream = nullptr;
	std::string error;
};

std::mutex g_mx;
// An open that timed out and is still waiting in SDL. Another open of the same
// device would only queue behind it on SDL's device lock.
std::shared_ptr<Attempt> g_stuck;

void finish(const std::shared_ptr<Attempt>& a, SDL_AudioStream* stream) {
	bool abandoned;
	{
		std::lock_guard lk(a->mx);
		a->done = true;
		a->stream = stream;
		if (!stream) a->error = SDL_GetError(); // SDL's error is per thread
		abandoned = a->abandoned;
	}
	a->cv.notify_all();
	if (!abandoned) return;
	// Nobody takes a late stream. It is still paused, so its callback has never
	// run and its userdata may already be gone.
	if (stream) SDL_DestroyAudioStream(stream);
	{
		std::lock_guard lk(g_mx);
		if (g_stuck == a) g_stuck.reset();
	}
	PLATFORM_INFO("audio: the playback device %s after all", stream ? "opened" : "failed to open");
}

} // namespace

SDL_AudioStream* open_playback_stream(const SDL_AudioSpec& spec, SDL_AudioStreamCallback callback, void* userdata,
                                      std::string* error) {
	{
		std::lock_guard lk(g_mx);
		if (g_stuck) {
			*error = "the device is still not ready";
			return nullptr;
		}
	}
	auto a = std::make_shared<Attempt>();
	std::thread([a, spec, callback, userdata] {
		finish(a, SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, callback, userdata));
	}).detach();

	std::unique_lock lk(a->mx);
	if (a->cv.wait_for(lk, kOpenWait, [&] { return a->done; })) {
		if (!a->stream) *error = a->error;
		return a->stream;
	}
	// Marked under the attempt's lock, so a finish() that follows sees both
	// marks and clears g_stuck.
	a->abandoned = true;
	{
		std::lock_guard g(g_mx);
		g_stuck = a;
	}
	// The waiting open holds SDL's device lock; quitting the audio subsystem
	// under it would wait on that lock too. This reference is never dropped.
	SDL_InitSubSystem(SDL_INIT_AUDIO);
	*error = "the device did not start within 2 s; another program may be using it exclusively";
	return nullptr;
}

} // namespace platform::host
