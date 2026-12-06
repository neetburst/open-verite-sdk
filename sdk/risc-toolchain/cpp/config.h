/* SPDX-License-Identifier: MIT */
#ifndef VERITE_CPP_CONFIG_H
#define VERITE_CPP_CONFIG_H

#include <limits.h>
#include <string.h>

#define HOST_BITS_PER_CHAR CHAR_BIT
#define HOST_BITS_PER_SHORT (__SIZEOF_SHORT__ * CHAR_BIT)
#define HOST_BITS_PER_INT (__SIZEOF_INT__ * CHAR_BIT)
#define HOST_BITS_PER_LONG (__SIZEOF_LONG__ * CHAR_BIT)
#define HOST_BITS_PER_LONGLONG (__SIZEOF_LONG_LONG__ * CHAR_BIT)
#define SUCCESS_EXIT_CODE 0
#define FATAL_EXIT_CODE 1

#define HAVE_FCNTL_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRERROR 1
#define HAVE_UNISTD_H 1
#define HAVE_VPRINTF 1
#define STDC_HEADERS 1
#define CROSS_COMPILE 1

#ifdef _WIN32
#define NO_SYS_SIGLIST 1
#define PATH_SEPARATOR ';'
#define DIR_SEPARATOR '\\'
#define index strchr
#define rindex strrchr
#define kill(pid, sig) raise(sig)
#endif

#define INCLUDE_DEFAULTS {{0, 0, 0}}
#define GCC_INCLUDE_DIR "include"
#define BITS_PER_UNIT 8
#define BITS_PER_WORD 32
#define TARGET_BELL 7
#define TARGET_BS 8
#define TARGET_TAB 9
#define TARGET_NEWLINE 10
#define TARGET_VT 11
#define TARGET_FF 12
#define TARGET_CR 13

#endif
