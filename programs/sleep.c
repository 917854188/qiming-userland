/* SPDX-License-Identifier: GPL-2.0-only */
/* sleep: pause for the given number of seconds. */
#include <qk.h>

int main(int argc, char **argv)
{
    long total_ms = 0;

    if (argc < 2) {
        qk_eputs("usage: sleep SECONDS...\n");
        return 1;
    }
    for (int i = 1; i < argc; i++) {
        long sec;

        if (argv[i][0] < '0' || argv[i][0] > '9') {
            qk_eputs("sleep: ");
            qk_eputs(argv[i]);
            qk_eputs(": invalid time interval\n");
            return 1;
        }
        sec = qk_atoi(argv[i]);
        total_ms += sec * 1000;
    }
    if (total_ms > 0)
        qk_nanosleep(total_ms);
    return 0;
}
