/* The build's two stamps, which change with almost every commit. Only this
 * library holds them, so that a commit which changes nothing else changes no
 * other input of the executable's link; the game takes them as it starts
 * (platform/main). */
#include "build_version.h"
#include "net_identity.h"

const char *civ3_build_commit(void);
const char *civ3_inputs_key(void);

const char *civ3_build_commit(void)
{
	return CIV3_BUILD_COMMIT;
}

const char *civ3_inputs_key(void)
{
	return CIV3_INPUTS_KEY;
}
