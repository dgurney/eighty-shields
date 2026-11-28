// The CHECK macro shared by the platform tests: reports a failed condition and
// keeps going, so one run shows every failure.
#pragma once

#include <cstdio>

inline int g_fail = 0;
#define CHECK(cond)                                              \
	do {                                                         \
		if (!(cond)) {                                           \
			++g_fail;                                            \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		}                                                        \
	} while (0)
