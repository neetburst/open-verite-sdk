/* SPDX-License-Identifier: MIT */
#ifndef OPENVERITE_GCC_DRIVER_CONFIG_H
#define OPENVERITE_GCC_DRIVER_CONFIG_H

#include <io.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define HAVE_PUTENV 1
#define HAVE_STRERROR 1
#define HAVE_STDLIB_H 1
#define HAVE_UNISTD_H 1
#define SUCCESS_EXIT_CODE 0
#define FATAL_EXIT_CODE 1
#define CROSS_COMPILE 1
#define DEFAULT_TARGET_VERSION "2.7.2.1"
#define DEFAULT_TARGET_MACHINE "verite-local-elf"
#define PATH_SEPARATOR ';'
#define DIR_SEPARATOR '\\'
#define EXECUTABLE_SUFFIX ".exe"
#define CPP_PREDEFINES "-D__verite__"
#define LIB_SPEC ""
#define LIBGCC_SPEC ""
#define STARTFILE_SPEC ""
#define ENDFILE_SPEC ""
#define TRUE 1
#define FALSE 0

int verite_spawnv(int mode, const char *program, char **argv);
int verite_spawnvp(int mode, const char *program, char **argv);
int verite_wait(int *status, int child, int action);

#define __spawnv verite_spawnv
#define __spawnvp verite_spawnvp
#define cwait(status, child, action) verite_wait((status), (child), (action))
#define access(file, mode) _access((file), (mode) & ~1)
#define kill(pid, sig) raise(sig)
#define putenv _putenv
#define index strchr
#define rindex strrchr

#endif
