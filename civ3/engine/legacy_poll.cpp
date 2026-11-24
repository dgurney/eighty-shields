// The AVI player list is never populated.
#include "civ3/engine/native/message_pump.h"

namespace civ3::engine {

uint32_t engine_poll_movies(rc::Cpu&) {
	return 0;
}

} // namespace civ3::engine

CIV3_ADAPTER(engine_poll_movies, civ3::engine::engine_poll_movies);
