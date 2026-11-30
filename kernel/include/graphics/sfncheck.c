#define SSFN_IMPLEMENTATION
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ssfn.h"

int main(int argc, char **argv) {
    FILE *f; long n; unsigned char *buf; ssfn_t ctx; int r;
    if (argc < 2) { printf("usage: sfncheck FILE\n"); return 1; }
    f = fopen(argv[1], "rb"); if (!f) { printf("OPEN FAIL\n"); return 1; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = malloc(n); if (fread(buf, 1, n, f) != (size_t)n) { printf("READ FAIL\n"); return 1; }
    fclose(f);
    memset(&ctx, 0, sizeof(ctx));
    r = ssfn_load(&ctx, buf);
    printf("ssfn_load(%ld bytes) = %d  %s\n", n, r, r == 0 ? "OK - FONT IS GOOD" : ssfn_error(r));
    return 0;
}