/* Build settings for the LAME MP3 encoder (libmp3lame only, no decoder, no frontend). */
#ifndef TS_LAME_CONFIG_H
#define TS_LAME_CONFIG_H

#define STDC_HEADERS 1
#define HAVE_ERRNO_H 1
#define HAVE_FCNTL_H 1
#define HAVE_LIMITS_H 1
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_MEMCPY 1
#define HAVE_STRCHR 1
#define PROTOTYPES 1
#define USE_FAST_LOG 1
#define PACKAGE "lame"
#define VERSION "3.100"

#include <stdint.h>
typedef float ieee754_float32_t;
typedef double ieee854_float80_t;

#endif
