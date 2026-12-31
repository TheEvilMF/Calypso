// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* For the SPU programs on a player's PC (tools/player/setup_player.py): the few names of C they use. Our own text; Windows' SDK is neither needed nor shipped. */
#pragma once
double sqrt(double); float sqrtf(float); double fabs(double); float fabsf(float); double floor(double); float floorf(float); double ceil(double); float ceilf(float); double fma(double, double, double); float fmaf(float, float, float); double ldexp(double, int); float ldexpf(float, int); double frexp(double, int*); float frexpf(float, int*); double pow(double, double); float powf(float, float); double log2(double); float log2f(float); double exp2(double); float exp2f(float); double trunc(double); float truncf(float); double rint(double); float rintf(float); double nearbyint(double); double copysign(double, double); float copysignf(float, float);
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define signbit(x) __builtin_signbit(x)
#define INFINITY __builtin_inff()
#define NAN __builtin_nanf("")
