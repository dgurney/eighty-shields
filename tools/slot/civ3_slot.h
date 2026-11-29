#ifndef CIV3_SLOT_H
#define CIV3_SLOT_H

#include <stddef.h>

struct civ3_slots;

/* count == 0 requests the whole pool. A cancelled wait sets errno to ECANCELED. */
struct civ3_slots *civ3_slots_acquire(size_t count, int (*cancelled)(void));
/* One slot, which single-slot requests that are not first wait behind: for the
 * games that a started run already depends on. */
struct civ3_slots *civ3_slots_acquire_first(int (*cancelled)(void));
const int *civ3_slots_fds(const struct civ3_slots *slots, size_t *count);
void civ3_slots_release(struct civ3_slots *slots);

#endif
