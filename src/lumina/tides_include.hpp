// TEST selects stmlib's portable code: no ARM-only asm and no ".ramtext" section.
#pragma once
#ifndef TEST
#define TEST
#endif
#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#include <algorithm>
#include <cmath>
// Silence warnings from the vendored headers only; their files stay unmodified.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "tides2/poly_slope_generator.h"
#pragma GCC diagnostic pop
