#include "civ3_slot.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/sysctl.h>
#endif

struct civ3_slots {
	size_t count;
	size_t lto_jobs;
	int fds[];
};

static uint64_t total_mib(void)
{
#ifdef __APPLE__
	uint64_t bytes;
	size_t size = sizeof bytes;
	return sysctlbyname("hw.memsize", &bytes, &size, NULL, 0) == 0 ? bytes >> 20 : 0;
#else
	long pages = sysconf(_SC_PHYS_PAGES), bytes = sysconf(_SC_PAGESIZE);
	return pages > 0 && bytes > 0 ? ((uint64_t)pages * bytes) >> 20 : 0;
#endif
}

static int number(const char *text, uint64_t max, uint64_t *out)
{
	if (!*text || strspn(text, "0123456789") != strlen(text))
		return -1;
	errno = 0;
	unsigned long long value = strtoull(text, NULL, 10);
	if (errno || value > max)
		return -1;
	*out = value;
	return 0;
}

static size_t capacity(uint64_t total)
{
	const char *value = getenv("CIV3R_SLOTS");
	if (!value || !*value)
		value = getenv("CIV3R_JOBS");
	if (value && *value) {
		uint64_t count;
		if (number(value, INT_MAX, &count) == 0)
			return count;
		return SIZE_MAX;
	}
	long cpus = sysconf(_SC_NPROCESSORS_ONLN);
	uint64_t memory_slots = total >= 2048 + 1536 ? (total - 2048) / 1536 : 1;
	return cpus <= 0 ? 1 : memory_slots < (uint64_t)cpus ? memory_slots : (size_t)cpus;
}

static int memory_available(uint64_t floor)
{
#ifdef __linux__
	if (floor) {
		FILE *file = fopen("/proc/meminfo", "r");
		if (file) {
			char line[128];
			unsigned long long kib;
			while (fgets(line, sizeof line, file)) {
				if (sscanf(line, "MemAvailable: %llu", &kib) == 1) {
					fclose(file);
					return kib / 1024 >= floor;
				}
			}
			fclose(file);
		}
	}
#else
	(void)floor;
#endif
	return 1;
}

static int open_pool(void)
{
	char path[64];
	snprintf(path, sizeof path, "/tmp/civ3r-slots-%lu", (unsigned long)getuid());
	const char *dir = getenv("CIV3R_SLOT_DIR");
	if (!dir || !*dir)
		dir = path;
	if (mkdir(dir, 0700) < 0 && errno != EEXIST)
		return -1;
	int fd = open(dir, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0)
		return -1;
	struct stat st;
	if (fstat(fd, &st) == 0 && st.st_uid == getuid() && !(st.st_mode & 0077))
		return fd;
	close(fd);
	errno = EACCES;
	return -1;
}

static int open_lock(int dir, const char *name)
{
	int fd = openat(dir, name, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (fd >= 0 && fd < 3) {
		int moved = fcntl(fd, F_DUPFD_CLOEXEC, 3);
		close(fd);
		return moved;
	}
	return fd;
}

/* 1 takes the lock, 0 means busy, -1 reports an error. */
static int try_lock(int fd, int mode)
{
	int result;
	do {
		result = flock(fd, mode | LOCK_NB);
	} while (result < 0 && errno == EINTR);
	return result == 0 ? 1 : errno == EWOULDBLOCK ? 0 : -1;
}

static void backoff(void)
{
	struct timespec now = {0};
	clock_gettime(CLOCK_MONOTONIC, &now);
	struct timespec delay = {0, 10000000 + (now.tv_nsec % 20000000)};
	nanosleep(&delay, NULL);
}

const int *civ3_slots_fds(const struct civ3_slots *slots, size_t *count)
{
	*count = slots->count;
	return slots->fds;
}

static void close_slots(struct civ3_slots *slots)
{
	for (size_t i = 0; i < slots->count; ++i) {
		if (slots->fds[i] >= 0)
			close(slots->fds[i]);
		slots->fds[i] = -1;
	}
}

void civ3_slots_release(struct civ3_slots *slots)
{
	close_slots(slots);
	free(slots);
}

static int take_slots(int dir, struct civ3_slots *slots, size_t n, size_t start,
                      size_t candidates, size_t wanted, size_t *held)
{
	for (size_t offset = 0; offset < candidates; ++offset) {
		size_t i = (start + offset) % n;
		if (slots->fds[i] >= 0)
			continue;
		char name[32];
		snprintf(name, sizeof name, "slot-%zu", i);
		int fd = open_lock(dir, name);
		if (fd < 0)
			return -1;
		int locked = try_lock(fd, LOCK_EX);
		if (locked <= 0)
			close(fd);
		if (locked < 0)
			return -1;
		if (locked) {
			slots->fds[i] = fd;
			if (++*held == wanted)
				return 1;
		}
	}
	return 0;
}

static struct civ3_slots *acquire(size_t count, int (*cancelled)(void), int first)
{
	uint64_t total = total_mib();
	size_t n = capacity(total);
	uint64_t floor = total / 10 > 2048 ? total / 10 : 2048;
	const char *override = getenv("CIV3R_SLOT_MEM_FLOOR_MB");
	if (n >= (SIZE_MAX - sizeof(struct civ3_slots)) / sizeof(int)
	    || (n && override && *override && number(override, UINT64_MAX, &floor) < 0)) {
		errno = EINVAL;
		return NULL;
	}
	size_t descriptors = n ? n + 1 : 0;
	struct civ3_slots *slots = malloc(sizeof *slots + descriptors * sizeof(int));
	if (!slots)
		return NULL;
	slots->count = descriptors;
	slots->lto_jobs = n;
	if (!n)
		return slots;
	for (size_t i = 0; i < descriptors; ++i)
		slots->fds[i] = -1;
	int whole_pool = count == 0;
	if (count > n)
		count = n;
	int single = count == 1;
	size_t start = single ? (size_t)getpid() % n : 0;

	int dir = open_pool();
	int gate = dir < 0 ? -1 : open_lock(dir, "gate.lock");
	int active = gate < 0 ? -1 : open_lock(dir, "active.lock");
	/* First requests hold this shared while they wait; other single ones
	 * wait while they can't take it alone. */
	int ahead = active < 0 ? -1 : open_lock(dir, "first.lock");
	if (ahead < 0)
		goto fail;
	if (first) {
		int result;
		do {
			result = flock(ahead, LOCK_SH);
		} while (result < 0 && errno == EINTR);
		if (result < 0)
			goto fail;
	}
	size_t held = 0;
	int in_gate = 0;
	for (;;) {
		if (cancelled && cancelled()) {
			errno = ECANCELED;
			goto fail;
		}
		if (single && !first && !in_gate) {
			int alone = try_lock(ahead, LOCK_EX);
			if (alone < 0)
				goto fail;
			if (!alone) {
				backoff();
				continue;
			}
			flock(ahead, LOCK_UN);
		}
		if (!in_gate) {
			in_gate = try_lock(gate, single ? LOCK_SH : LOCK_EX);
			if (in_gate < 0)
				goto fail;
		}
		if (in_gate) {
			int memory = n == 1 || memory_available(floor);
			/* Below the floor a group can still run, once the pool is idle. */
			int alone = whole_pool || (!single && !memory);
			if (alone && held) {
				close_slots(slots);
				held = 0;
			}
			/* This lock lasts for the job, including when another caller uses a
			 * different slot count. The gate only serializes admission. */
			int locked = try_lock(active, alone ? LOCK_EX : LOCK_SH);
			if (locked < 0)
				goto fail;
			if (locked) {
				int taken = alone ? 1 : take_slots(dir, slots, n, memory ? start : 0,
				                                  memory ? n : 1, count, &held);
				if (taken < 0)
					goto fail;
				if (taken) {
					if (!memory)
						slots->lto_jobs = 1;
					slots->fds[n] = active;
					close(ahead);
					close(gate);
					close(dir);
					return slots;
				}
			}
			/* A group fills its reservation before admitting any new single job. */
			if (single) {
				if (locked)
					flock(active, LOCK_UN);
				flock(gate, LOCK_UN);
				in_gate = 0;
			}
		}
		backoff();
	}

fail:
	{
		int error = errno;
		if (ahead >= 0)
			close(ahead);
		if (active >= 0)
			close(active);
		if (gate >= 0)
			close(gate);
		if (dir >= 0)
			close(dir);
		civ3_slots_release(slots);
		errno = error;
		return NULL;
	}
}

struct civ3_slots *civ3_slots_acquire(size_t count, int (*cancelled)(void))
{
	return acquire(count, cancelled, 0);
}

struct civ3_slots *civ3_slots_acquire_first(int (*cancelled)(void))
{
	return acquire(1, cancelled, 1);
}

#ifndef CIV3_SLOT_LIBRARY
static char **lto_command(char **command, size_t argc, size_t jobs, char *flag, size_t flag_size)
{
	/* CMake supplies GCC's automatic worker count or Clang's ThinLTO flag. */
	for (size_t i = 1; i < argc; ++i) {
		if (strcmp(command[i], "-flto=auto") == 0) {
			snprintf(flag, flag_size, "-flto=%zu", jobs);
			command[i] = flag;
			return command;
		}
		if (strcmp(command[i], "-flto=thin") == 0) {
			char **extended = calloc(argc + 2, sizeof(char *));
			if (!extended)
				return NULL;
			memcpy(extended, command, argc * sizeof(char *));
			snprintf(flag, flag_size, "-flto-jobs=%zu", jobs);
			extended[argc] = flag;
			return extended;
		}
	}
	return command;
}

int main(int argc, char **argv)
{
	uint64_t count = 1;
	int arg = 1;
	if (arg < argc && strncmp(argv[arg], "--slots=", 8) == 0) {
		const char *value = argv[arg++] + 8;
		if (strcmp(value, "all") == 0)
			count = 0;
		else if (number(value, INT_MAX, &count) < 0 || !count)
			arg = argc;
	}
	int first = count == 1 && arg < argc && strcmp(argv[arg], "--first") == 0;
	if (first)
		++arg;
	int test = arg < argc && strcmp(argv[arg], "--test") == 0;
	if (test)
		++arg;
	int lto = arg < argc && strcmp(argv[arg], "--lto") == 0;
	if (lto)
		++arg;
	if (arg < argc && strcmp(argv[arg], "--") == 0)
		++arg;
	if (arg == argc) {
		fprintf(stderr, "usage: civ3-slot [--slots=<n|all> | --first] [--test] [--lto] [--] command [args ...]\n");
		return 2;
	}
	struct civ3_slots *slots = first ? civ3_slots_acquire_first(NULL) : civ3_slots_acquire(count, NULL);
	if (!slots) {
		perror("civ3-slot: acquire slots");
		return 1;
	}
	for (size_t i = 0; i < slots->count; ++i) {
		if (slots->fds[i] >= 0 && fcntl(slots->fds[i], F_SETFD, 0) < 0) {
			perror("civ3-slot: inherit slot");
			return 1;
		}
	}
	if (slots->count)
		setpriority(PRIO_PROCESS, 0, 19);
	if (test)
		fputs("civ3-slot: test started\n", stderr);
	char flag[32];
	char **command = &argv[arg];
	if (lto && slots->lto_jobs) {
		command = lto_command(command, argc - arg, slots->lto_jobs, flag, sizeof flag);
		if (!command) {
			perror("civ3-slot: prepare LTO command");
			return 1;
		}
	}
	execvp(command[0], command);
	int error = errno;
	fprintf(stderr, "civ3-slot: %s: %s\n", argv[arg], strerror(error));
	return error == ENOENT ? 127 : 126;
}
#endif
