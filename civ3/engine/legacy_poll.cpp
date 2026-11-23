// The AVI player list is never populated.
#include "civ3/guest/override.h"

CIV3_CDECL(engine_poll_movies) {
	(void)c;
	return 0;
}
