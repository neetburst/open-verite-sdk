/* SPDX-License-Identifier: MIT */
#include <errno.h>
#include <process.h>
#include <stdlib.h>
#include <string.h>

/* The CRT spawn functions join argv to build a Win32 command line. Quote
 * each argument for the command-line parser in the child process. */
static char *
quote_argument(const char *argument)
{
    char *result = malloc(2 * strlen(argument) + 3);
    char *output = result;

    if (!result)
        return NULL;
    *output++ = '"';
    for (;;) {
        size_t backslashes = 0;
        while (*argument == '\\') {
            ++argument;
            ++backslashes;
        }
        if (*argument == '"' || !*argument)
            backslashes = 2 * backslashes + (*argument == '"');
        memset(output, '\\', backslashes);
        output += backslashes;
        if (!*argument)
            break;
        *output++ = *argument++;
    }
    *output++ = '"';
    *output = '\0';
    return result;
}

static int
spawn_quoted(int mode, const char *program, char **argv, int search_path)
{
    size_t count = 0, index = 0;
    const char **quoted;
    int child = -1;

    while (argv[count])
        ++count;
    quoted = calloc(count + 1, sizeof(*quoted));
    if (!quoted)
        return -1;

    while (index < count) {
        quoted[index] = quote_argument(argv[index]);
        if (!quoted[index])
            break;
        ++index;
    }
    if (index == count)
        child = search_path ? _spawnvp(mode, program, quoted)
                            : _spawnv(mode, program, quoted);

    {
        int saved_errno = errno;
        while (index)
            free((void *) quoted[--index]);
        free(quoted);
        errno = saved_errno;
    }
    return child;
}

int
verite_spawnv(int mode, const char *program, char **argv)
{
    return spawn_quoted(mode, program, argv, 0);
}

int
verite_spawnvp(int mode, const char *program, char **argv)
{
    return spawn_quoted(mode, program, argv, 1);
}

int
verite_wait(int *status, int child, int action)
{
    int result = _cwait(status, child, action);
    if (result != -1) {
        /* GCC 2.x expects the process exit code in the Unix wait status. */
        *status = (*status & 255) << 8;
    }
    return result;
}
