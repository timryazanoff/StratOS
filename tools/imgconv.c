/* imgconv.c - raw IMG to fixed VHD / monolithic-flat VMDK converter
 * build: gcc -O2 -Wall -o imgconv tools/imgconv.c
 * usage: ./imgconv input.img output.vhd
 *        ./imgconv input.img output.vmdk
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

static uint64_t file_size(FILE *f)
{
    long cur = ftell(f);
    uint64_t sz;
    fseek(f, 0, SEEK_END);
    sz = (uint64_t)ftell(f);
    fseek(f, cur, SEEK_SET);
    return sz;
}

static void put_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFF);
}

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)((v >> 16) & 0xFF);
    p[2] = (uint8_t)((v >> 8) & 0xFF);
    p[3] = (uint8_t)(v & 0xFF);
}

static void put_be64(uint8_t *p, uint64_t v)
{
    put_be32(p, (uint32_t)(v >> 32));
    put_be32(p + 4, (uint32_t)(v & 0xFFFFFFFFu));
}

/* CHS geometry approximation per the VHD specification */
/* CHS geometry approximation per the VHD specification */
static void geom_chs(uint64_t total_sectors, uint16_t *cyl,
                     uint8_t *heads, uint8_t *spt)
{
    unsigned h;
    if (total_sectors > 65535ULL * 16 * 255) {
        total_sectors = 65535ULL * 16 * 255;
    }
    if (total_sectors >= 65535ULL * 16 * 63) {
        *spt = 255;
        *heads = 16;
        /* CEILING DIVISION: Prevents VirtualBox truncation rejection */
        *cyl = (uint16_t)((total_sectors + (255 * 16) - 1) / (255 * 16));
    } else {
        *spt = 17;
        *cyl = (uint16_t)(total_sectors / (17 * 4));
        if (*cyl == 0) *cyl = 1;
        for (h = 4; h <= 16; h++) {
            if ((uint64_t)*cyl * 17 * h >= total_sectors) {
                break;
            }
        }
        *heads = (uint8_t)(h > 16 ? 16 : h);
        
        /* Safety ceiling division if the loop didn't perfectly envelop it */
        if ((uint64_t)*cyl * 17 * *heads < total_sectors) {
            *cyl = (uint16_t)((total_sectors + (17 * *heads) - 1) / (17 * *heads));
        }
    }
    
    if (*cyl > 65535) *cyl = 65535;
}

/* ---------- Fixed VHD: raw data + 512-byte conectix footer ---------- */
static int write_vhd(FILE *in, const char *out, uint64_t size)
{
    uint8_t foot[512];
    uint8_t buf[65536];
    uint32_t sum = 0;
    uint64_t ts;
    uint16_t cyl;
    uint8_t heads, spt;
    size_t n;
    unsigned i;
    FILE *f = fopen(out, "wb");

    if (!f) {
        return 1;
    }

    while ((n = fread(buf, 1, sizeof buf, in)) > 0) {
        fwrite(buf, 1, n, f);
    }

    memset(foot, 0, sizeof foot);
    memcpy(foot, "conectix", 8);                 /* cookie */
    put_be32(foot + 8, 0x00000002);              /* features: reserved */
    put_be32(foot + 12, 0x00010000);             /* format version 1.0 */
    put_be64(foot + 16, 0xFFFFFFFFFFFFFFFFULL);  /* fixed: no data offset */
    ts = (uint64_t)(time(NULL) - 946684800);     /* secs since 2000-01-01 */
    put_be32(foot + 24, (uint32_t)ts);
    memcpy(foot + 28, "imgc", 4);                /* creator application */
    put_be32(foot + 32, 0x00010000);             /* creator version */
    memcpy(foot + 36, "Linu", 4);                /* creator host OS */
    put_be64(foot + 40, size);                   /* original size */
    put_be64(foot + 48, size);                   /* current size */
    geom_chs(size / 512, &cyl, &heads, &spt);
    put_be16(foot + 56, cyl);
    foot[58] = heads;
    foot[59] = spt;
    put_be32(foot + 60, 2);                      /* disk type: fixed */
    put_be32(foot + 64, 0);                      /* checksum placeholder */
    for (i = 0; i < 16; i++) {                   /* unique id */
        foot[68 + i] = (uint8_t)(rand() >> 8);
    }
    foot[84] = 0;                                /* saved state: none */

    for (i = 0; i < 512; i++) {
        sum = (sum + foot[i]) & 0xFFFFFFFFu;
    }
    put_be32(foot + 64, (uint32_t)(~sum));       /* one's complement */

    fwrite(foot, 1, 512, f);
    fclose(f);
    return 0;
}

/* ---------- Monolithic-flat VMDK: descriptor + raw extent ---------- */
static int write_vmdk(FILE *in, const char *out, uint64_t size)
{
    char base[512];
    char flat[520];
    uint8_t buf[65536];
    uint64_t sectors = size / 512;
    uint16_t cyl;
    uint8_t heads, spt;
    unsigned cid;
    size_t n;
    size_t blen;
    FILE *f, *fd;

    snprintf(base, sizeof base, "%s", out);
    blen = strlen(base);
    if (blen > 5 && strcmp(base + blen - 5, ".vmdk") == 0) {
        base[blen - 5] = 0;
    }
    snprintf(flat, sizeof flat, "%s-flat.vmdk", base);

    f = fopen(flat, "wb");
    if (!f) {
        return 1;
    }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) {
        fwrite(buf, 1, n, f);
    }
    fclose(f);

    geom_chs(sectors, &cyl, &heads, &spt);
    cid = (unsigned)(rand() & 0x7FFFFFFF);

    fd = fopen(out, "w");
    if (!fd) {
        return 1;
    }
    fprintf(fd,
        "# Disk DescriptorFile\n"
        "version=1\n"
        "CID=%08x\n"
        "parentCID=ffffffff\n"
        "createType=\"monolithicFlat\"\n"
        "\n"
        "# Extent description\n"
        "RW %llu FLAT \"%s-flat.vmdk\" 0\n"
        "\n"
        "# The Disk Data Base\n"
        "#DDB\n"
        "ddb.virtualHWVersion = \"4\"\n"
        "ddb.adapterType = \"ide\"\n"
        "ddb.geometry.cylinders = \"%u\"\n"
        "ddb.geometry.heads = \"%u\"\n"
        "ddb.geometry.sectors = \"%u\"\n",
        cid,
        (unsigned long long)sectors,
        base,
        (unsigned)cyl, (unsigned)heads, (unsigned)spt);
    fclose(fd);
    return 0;
}

int main(int argc, char **argv)
{
    const char *out;
    uint64_t size;
    size_t olen;
    FILE *in;

    if (argc != 3) {
        fprintf(stderr, "usage: %s input.img output.vhd|output.vmdk\n",
                argv[0]);
        return 1;
    }

    srand((unsigned)time(NULL));

    in = fopen(argv[1], "rb");
    if (!in) {
        perror("open input");
        return 1;
    }
    size = file_size(in);
    if (size % 512) {
        fprintf(stderr, "warning: size not a multiple of 512\n");
    }

    out = argv[2];
    olen = strlen(out);

    if (olen > 4 && strcmp(out + olen - 4, ".vhd") == 0) {
        if (write_vhd(in, out, size)) {
            fprintf(stderr, "write failed\n");
            return 1;
        }
        printf("wrote %s (fixed VHD, %llu bytes)\n", out,
               (unsigned long long)size);
    } else if (olen > 5 && strcmp(out + olen - 5, ".vmdk") == 0) {
        if (write_vmdk(in, out, size)) {
            fprintf(stderr, "write failed\n");
            return 1;
        }
        printf("wrote %s and its flat extent\n", out);
    } else {
        fprintf(stderr, "output must end in .vhd or .vmdk\n");
        return 1;
    }

    fclose(in);
    return 0;
}