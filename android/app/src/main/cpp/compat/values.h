/* Sustituto de <values.h> (el motor de 1999 lo incluye; no todas las libc lo traen). */
#ifndef COMPAT_VALUES_H
#define COMPAT_VALUES_H
#include <limits.h>
#ifndef MAXINT
#define MAXINT   INT_MAX
#endif
#ifndef MININT
#define MININT   INT_MIN
#endif
#ifndef MAXSHORT
#define MAXSHORT SHRT_MAX
#endif
#ifndef MINSHORT
#define MINSHORT SHRT_MIN
#endif
#ifndef MAXLONG
#define MAXLONG  0x7fffffff
#endif
#ifndef MINLONG
#define MINLONG  (-0x7fffffff - 1)
#endif
#ifndef BITSPERBYTE
#define BITSPERBYTE 8
#endif
#endif
