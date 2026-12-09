/*
 * PC port shim for <math.h>.
 *
 * C TUs use the N64 include/math.h; C++ TUs (fast3d) route to the host
 * <math.h> (or libc++'s c++/v1/math.h wrapper) so <cmath> works cleanly.
 *
 * Inert in the N64 build (port/shim is not on its include path).
 */
#if defined(__cplusplus)
#include "hostmath.h"
#else
#include "include/math.h"
#endif
