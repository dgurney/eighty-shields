// The AVI player list is never populated (docs/re/engine-legacy.md).
#include "civ3/override.h"

CIV3_CDECL(engine_poll_movies) {
	(void)c;
	return 0;
}
