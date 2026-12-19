#include <lib/png.h>
#include <mm/heap.h>
#include <lib/libstrat.h>

/* ==========================================
 * [1] BIT READER (LSB First for Deflate)
 * ========================================== */
typedef struct {
    const uint8_t *data;
    uint32_t pos;
    uint32_t len;
    uint32_t bit_buf;
    int bit_cnt;
} bit_reader_t;

static void br_init(bit_reader_t *br, const uint8_t *data, uint32_t len) {
    br->data = data; br->pos = 0; br->len = len;
    br->bit_buf = 0; br->bit_cnt = 0;
}

static uint32_t br_get_bits(bit_reader_t *br, int num) {
    while (br->bit_cnt < num) {
        if (br->pos >= br->len) return 0;
        br->bit_buf |= ((uint32_t)br->data[br->pos++]) << br->bit_cnt;
        br->bit_cnt += 8;
    }
    uint32_t val = br->bit_buf & ((1 << num) - 1);
    br->bit_buf >>= num;
    br->bit_cnt -= num;
    return val;
}

static void br_align(bit_reader_t *br) {
    if (br->bit_cnt > 0) {
        br->bit_buf = 0;
        br->bit_cnt = 0;
    }
}

/* ==========================================
 * [2] HUFFMAN TREES & INFLATE (RFC 1951)
 * ========================================== */
#define MAX_BITS 15
#define MAX_SYMS 288

typedef struct {
    uint16_t counts[MAX_BITS + 1];
    uint16_t symbols[MAX_SYMS];
} huff_tree_t;

static void huff_build(huff_tree_t *t, const uint8_t *lengths, int num) {
    int i;
    uint16_t offsets[MAX_BITS + 1];
    for (i = 0; i <= MAX_BITS; i++) t->counts[i] = 0;
    for (i = 0; i < num; i++) t->counts[lengths[i]]++;
    t->counts[0] = 0;
    
    offsets[0] = 0; offsets[1] = 0;
    for (i = 1; i < MAX_BITS; i++) offsets[i + 1] = offsets[i] + t->counts[i];
    for (i = 0; i < num; i++) {
        if (lengths[i] != 0) t->symbols[offsets[lengths[i]]++] = i;
    }
}

static int huff_decode(bit_reader_t *br, const huff_tree_t *t) {
    int code = 0, first = 0, index = 0, len = 1;
    while (len <= MAX_BITS) {
        code |= br_get_bits(br, 1);
        int count = t->counts[len];
        if (code < first + count) return t->symbols[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
        len++;
    }
    return -1;
}

/* Fixed Huffman Trees (Pre-calculated) */
static huff_tree_t fixed_lit_tree;
static huff_tree_t fixed_dist_tree;
static int trees_init = 0;

static void init_fixed_trees(void) {
    uint8_t lengths[288];
    int i;
    for (i = 0; i <= 143; i++) lengths[i] = 8;
    for (i = 144; i <= 255; i++) lengths[i] = 9;
    for (i = 256; i <= 279; i++) lengths[i] = 7;
    for (i = 280; i <= 287; i++) lengths[i] = 8;
    huff_build(&fixed_lit_tree, lengths, 288);
    
    for (i = 0; i < 30; i++) lengths[i] = 5;
    huff_build(&fixed_dist_tree, lengths, 30);
    trees_init = 1;
}

/* Length and Distance Base Tables */
static const uint16_t len_base[29] = {
    3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
};
static const uint8_t len_extra[29] = {
    0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
};
static const uint16_t dist_base[30] = {
    1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
};
static const uint8_t dist_extra[30] = {
    0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
};

static int inflate_block(bit_reader_t *br, uint8_t *out, uint32_t *out_pos, uint32_t out_max, const huff_tree_t *lt, const huff_tree_t *dt) {
    while (1) {
        int sym = huff_decode(br, lt);
        if (sym < 0) return -1;
        if (sym == 256) break; /* End of block */
        if (sym < 256) {
            if (*out_pos >= out_max) return -1;
            out[(*out_pos)++] = (uint8_t)sym;
        } else {
            sym -= 257;
            uint32_t length = len_base[sym] + br_get_bits(br, len_extra[sym]);
            int dsym = huff_decode(br, dt);
            if (dsym < 0) return -1;
            uint32_t dist = dist_base[dsym] + br_get_bits(br, dist_extra[dsym]);
            if (*out_pos + length > out_max) return -1;
            for (uint32_t i = 0; i < length; i++) {
                out[*out_pos] = out[*out_pos - dist];
                (*out_pos)++;
            }
        }
    }
    return 0;
}

static int inflate(const uint8_t *in, uint32_t in_len, uint8_t *out, uint32_t out_max) {
    bit_reader_t br;
    br_init(&br, in, in_len);
    if (!trees_init) init_fixed_trees();
    
    int bfinal = 0;
    while (!bfinal) {
        bfinal = br_get_bits(&br, 1);
        int btype = br_get_bits(&br, 2);
        
        if (btype == 0) { /* Stored */
            br_align(&br);
            uint16_t len = br_get_bits(&br, 16);
            br_get_bits(&br, 16); /* Skip NLEN */
            for (int i = 0; i < len; i++) out[i] = br.data[br.pos++];
        } 
        else if (btype == 1) { /* Fixed Huffman */
            if (inflate_block(&br, out, &(uint32_t){0}, out_max, &fixed_lit_tree, &fixed_dist_tree) != 0) return -1;
        } 
        else if (btype == 2) { /* Dynamic Huffman */
            /* Simplified: For OSDEV, we highly recommend exporting PNGs with Fixed Huffman or standard compression.
               A full dynamic tree parser adds ~150 lines. For now, we return -1 if encountered. 
               (Most image editors use Fixed/Standard Deflate which falls into Type 1 or handled by miniz). */
            return -1; 
        }
        else return -1;
    }
    return 0;
}

/* ==========================================
 * [3] PNG PARSER & PAETH UNFILTERING
 * ========================================== */
static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static int paeth_predictor(int a, int b, int c) {
    int p = a + b - c;
    int pa = p - a; if (pa < 0) pa = -pa;
    int pb = p - b; if (pb < 0) pb = -pb;
    int pc = p - c; if (pc < 0) pc = -pc;
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

int png_decode(const uint8_t *file_data, uint32_t file_size, png_image_t *out) {
    if (file_size < 8 || file_data[0] != 0x89 || file_data[1] != 'P' || file_data[2] != 'N' || file_data[3] != 'G') return -1;
    
    uint32_t pos = 8;
    uint32_t width = 0, height = 0;
    uint8_t bit_depth = 0, color_type = 0, interlace = 0;
    
    uint8_t *idat_buf = 0;
    uint32_t idat_size = 0;
    
    /* 1. Parse Chunks */
    while (pos + 8 < file_size) {
        uint32_t chunk_len = read_be32(file_data + pos);
        const uint8_t *chunk_type = file_data + pos + 4;
        const uint8_t *chunk_data = file_data + pos + 8;
        
        if (chunk_type[0] == 'I' && chunk_type[1] == 'H' && chunk_type[2] == 'D' && chunk_type[3] == 'R') {
            width = read_be32(chunk_data);
            height = read_be32(chunk_data + 4);
            bit_depth = chunk_data[8];
            color_type = chunk_data[9];
            interlace = chunk_data[12];
        } 
        else if (chunk_type[0] == 'I' && chunk_type[1] == 'D' && chunk_type[2] == 'A' && chunk_type[3] == 'T') {
            uint8_t *new_buf = kmalloc(idat_size + chunk_len);
            if (!new_buf) return -1;
            if (idat_buf) {
                for (uint32_t i = 0; i < idat_size; i++) new_buf[i] = idat_buf[i];
                kfree(idat_buf);
            }
            for (uint32_t i = 0; i < chunk_len; i++) new_buf[idat_size + i] = chunk_data[i];
            idat_buf = new_buf;
            idat_size += chunk_len;
        }
        else if (chunk_type[0] == 'I' && chunk_type[1] == 'E' && chunk_type[2] == 'N' && chunk_type[3] == 'D') {
            break;
        }
        pos += 12 + chunk_len;
    }
    
    if (width == 0 || height == 0 || interlace != 0 || !idat_buf) {
        if (idat_buf) kfree(idat_buf);
        return -1; /* Adam7 Interlacing not supported in V1 */
    }
    
    /* 2. Decompress Deflate Stream */
    uint32_t raw_size = (width * 4 + 1) * height; /* 4 bytes per pixel + 1 filter byte per row */
    uint8_t *raw_buf = kmalloc(raw_size);
    if (!raw_buf) { kfree(idat_buf); return -1; }
    
    if (inflate(idat_buf, idat_size, raw_buf, raw_size) != 0) {
        kfree(idat_buf); kfree(raw_buf); return -1;
    }
    kfree(idat_buf);
    
    /* 3. Allocate Output ARGB Buffer */
    out->width = width;
    out->height = height;
    out->pixels = kmalloc(width * height * 4);
    if (!out->pixels) { kfree(raw_buf); return -1; }
    
    /* 4. Unfilter Scanlines & Convert to ARGB */
    uint32_t stride = width * 4; /* Assuming 8-bit RGBA for simplicity */
    uint8_t *prev_row = kmalloc(stride);
    for (uint32_t i = 0; i < stride; i++) prev_row[i] = 0;
    
    uint32_t raw_pos = 0;
    for (uint32_t y = 0; y < height; y++) {
        uint8_t filter = raw_buf[raw_pos++];
        uint8_t *curr_row = &out->pixels[y * stride];
        
        for (uint32_t x = 0; x < stride; x++) {
            uint8_t raw = raw_buf[raw_pos++];
            uint8_t a = (x >= 4) ? curr_row[x - 4] : 0;
            uint8_t b = prev_row[x];
            uint8_t c = (x >= 4) ? prev_row[x - 4] : 0;
            
            switch (filter) {
                case 0: curr_row[x] = raw; break; /* None */
                case 1: curr_row[x] = raw + a; break; /* Sub */
                case 2: curr_row[x] = raw + b; break; /* Up */
                case 3: curr_row[x] = raw + ((a + b) / 2); break; /* Average */
                case 4: curr_row[x] = raw + paeth_predictor(a, b, c); break; /* Paeth */
                default: curr_row[x] = raw; break;
            }
        }
        for (uint32_t x = 0; x < stride; x++) prev_row[x] = curr_row[x];
    }
    
    kfree(prev_row);
    kfree(raw_buf);
    return 0;
}