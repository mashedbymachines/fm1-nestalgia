/* SPDX-License-Identifier: GPL-3.0-only */
/* The engine on this computer, for tests/check.py: 16-bit mono raw to stdout. Arguments, in order:
 *   set PARAM VAL | on CH KEY VEL | off CH KEY | r MS (render) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../nes/nes_engine.h"

int main(int argc, char **argv)
{
    static int32_t blk[2 * 256];
    int i = 1;
    while (i < argc) {
        const char *op = argv[i++];
        if (!strcmp(op, "set") && i + 1 < argc) { nes_set((uint32_t)atoi(argv[i]), atoi(argv[i + 1])); i += 2; }
        else if (!strcmp(op, "on") && i + 2 < argc) { nes_note((uint32_t)atoi(argv[i]), (uint32_t)atoi(argv[i + 1]), (uint32_t)atoi(argv[i + 2])); i += 3; }
        else if (!strcmp(op, "off") && i + 1 < argc) { nes_note((uint32_t)atoi(argv[i]), (uint32_t)atoi(argv[i + 1]), 0); i += 2; }
        else if (!strcmp(op, "r") && i < argc) {
            uint32_t frames = (uint32_t)atoi(argv[i++]) * NES_SR / 1000u;
            while (frames) {
                uint32_t n = frames > 256u ? 256u : frames, k;
                memset(blk, 0, sizeof blk);
                nes_render(blk, n);
                for (k = 0; k < n; k++) {
                    int16_t s;
                    if (blk[2 * k] > 32767 || blk[2 * k] < -32767) { fprintf(stderr, "over full scale\n"); return 1; }
                    s = (int16_t)blk[2 * k];
                    fwrite(&s, 2, 1, stdout);
                }
                frames -= n;
            }
        } else { fprintf(stderr, "bad argument %s\n", op); return 2; }
    }
    return 0;
}
