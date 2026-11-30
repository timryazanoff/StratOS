#include <graphics/ttf.h>
#include <lib/libstrat.h>

/* ========== BIG-ENDIAN READERS ========== */
static inline uint16_t read_u16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static inline int16_t  read_i16(const uint8_t *p) { return (int16_t)read_u16(p); }
static inline uint32_t read_u32(const uint8_t *p) { return (p[0]<<24) | (p[1]<<16) | (p[2]<<8) | p[3]; }

/* ========== 1. TABLE DIRECTORY PARSER ========== */
int strat_ttf_init(strat_ttf_font_t *font, const uint8_t *data, uint32_t size) {
    if (!font || !data || size < 12) return -1;
    strat_memset(font, 0, sizeof(strat_ttf_font_t));
    font->data = data; font->size = size;
    
    uint32_t sfnt = read_u32(data);
    if (sfnt != 0x00010000 && sfnt != 0x74727565) return -1;
    
    uint16_t num_tables = read_u16(data + 4);
    const uint8_t *dir = data + 12;
    for (int i = 0; i < num_tables; i++) {
        const uint8_t *rec = dir + (i * 16);
        uint32_t tag = read_u32(rec);
        uint32_t off = read_u32(rec + 8);
        if (tag == 0x68656164) font->head = data + off;
        else if (tag == 0x6D617870) font->maxp = data + off;
        else if (tag == 0x636D6170) font->cmap = data + off;
        else if (tag == 0x6C6F6361) font->loca = data + off;
        else if (tag == 0x676C7966) font->glyf = data + off;
        else if (tag == 0x68686561) font->hhea = data + off;
        else if (tag == 0x686D7478) font->hmtx = data + off;
    }
    if (!font->head || !font->maxp || !font->cmap || !font->loca || !font->glyf) return -1;
    
    font->units_per_em = read_u16(font->head + 18);
    font->num_glyphs = read_u16(font->maxp + 4);
    font->index_to_loc_format = read_i16(font->head + 50);
    if (font->hhea) {
        font->ascent = read_i16(font->hhea + 4);
        font->descent = read_i16(font->hhea + 6);
        font->num_h_metrics = read_u16(font->hhea + 34);
    }
    return 0;
}

/* ========== 2. CMAP FORMAT 4 ========== */
uint16_t strat_ttf_get_glyph_index(const strat_ttf_font_t *font, uint32_t codepoint) {
    if (!font->cmap || codepoint > 0xFFFF) return 0;
    uint16_t num_tables = read_u16(font->cmap + 2);
    const uint8_t *enc_rec = font->cmap + 4;
    const uint8_t *fmt4 = 0;
    for (int i = 0; i < num_tables; i++) {
        uint16_t plat = read_u16(enc_rec + i * 8);
        uint16_t enc  = read_u16(enc_rec + i * 8 + 2);
        uint32_t off  = read_u32(enc_rec + i * 8 + 4);
        if (plat == 3 && enc == 1) { fmt4 = font->cmap + off; break; }
    }
    if (!fmt4 || read_u16(fmt4) != 4) return 0;
    
    uint16_t seg_count_x2 = read_u16(fmt4 + 6);
    uint16_t seg_count = seg_count_x2 / 2;
    const uint8_t *end_code   = fmt4 + 14;
    const uint8_t *start_code = end_code + seg_count_x2 + 2;
    const uint8_t *id_delta   = start_code + seg_count_x2;
    const uint8_t *id_range   = id_delta + seg_count_x2;
    
    for (int i = 0; i < seg_count; i++) {
        uint16_t end_c = read_u16(end_code + i * 2);
        if (codepoint <= end_c) {
            uint16_t start_c = read_u16(start_code + i * 2);
            if (codepoint >= start_c) {
                uint16_t range_off = read_u16(id_range + i * 2);
                uint16_t delta = read_u16(id_delta + i * 2);
                if (range_off == 0) return (uint16_t)((codepoint + delta) & 0xFFFF);
                uint32_t glyph_off = range_off + (codepoint - start_c) * 2 + (i * 2);
                uint16_t glyph_id = read_u16(id_range + glyph_off);
                return (glyph_id == 0) ? 0 : (uint16_t)((glyph_id + delta) & 0xFFFF);
            }
        }
    }
    return 0;
}

int strat_ttf_get_advance(const strat_ttf_font_t *font, uint16_t glyph_index) {
    if (!font->hmtx || !font->hhea) return 0;
    if (glyph_index < font->num_h_metrics) return read_u16(font->hmtx + glyph_index * 4);
    return read_u16(font->hmtx + (font->num_h_metrics - 1) * 4);
}

/* ========== 3. FREESTANDING SCANLINE RASTERIZER ========== */
#define MAX_POINTS 1024
#define MAX_CONTOURS 128
#define MAX_EDGES 2048

static uint8_t g_flags[MAX_POINTS];
static int g_x[MAX_POINTS];
static int g_y[MAX_POINTS];
static int g_contour_ends[MAX_CONTOURS];

typedef struct { int y_min, y_max, x, dx, dy, dir; } edge_t;
static edge_t g_edges[MAX_EDGES];
static int g_num_edges = 0;

static void add_edge(int x0, int y0, int x1, int y1) {
    if (y0 == y1) return;
    if (g_num_edges >= MAX_EDGES) return;
    edge_t *e = &g_edges[g_num_edges++];
    if (y0 > y1) {
        e->y_min = y1; e->y_max = y0;
        e->x = x1 << 16; e->dx = x0 - x1; e->dy = y0 - y1; e->dir = -1;
    } else {
        e->y_min = y0; e->y_max = y1;
        e->x = x0 << 16; e->dx = x1 - x0; e->dy = y1 - y0; e->dir = 1;
    }
}

static int parse_simple_glyph(const strat_ttf_font_t *font, uint16_t glyph_index) {
    uint32_t off1, off2;
    if (font->index_to_loc_format == 0) {
        off1 = read_u16(font->loca + glyph_index * 2) * 2;
        off2 = read_u16(font->loca + (glyph_index + 1) * 2) * 2;
    } else {
        off1 = read_u32(font->loca + glyph_index * 4);
        off2 = read_u32(font->loca + (glyph_index + 1) * 4);
    }
    if (off1 == off2) return 0;

    const uint8_t *g = font->glyf + off1;
    int16_t num_contours = read_i16(g);
    if (num_contours <= 0) return 0;

    int total_points = read_u16(g + 10 + (num_contours - 1) * 2) + 1;
    if (total_points > MAX_POINTS || num_contours > MAX_CONTOURS) return 0;

    for (int i = 0; i < num_contours; i++) g_contour_ends[i] = read_u16(g + 10 + i * 2);

    const uint8_t *instr_ptr = g + 10 + num_contours * 2;
    uint16_t instr_len = read_u16(instr_ptr);
    const uint8_t *flags_ptr = instr_ptr + 2 + instr_len;

    int pt_idx = 0;
    const uint8_t *fptr = flags_ptr;
    while (pt_idx < total_points) {
        uint8_t flag = *fptr++;
        g_flags[pt_idx] = flag; pt_idx++;
        if (flag & 0x08) {
            int repeat = *fptr++;
            for (int r = 0; r < repeat && pt_idx < total_points; r++) { g_flags[pt_idx] = flag; pt_idx++; }
        }
    }

    int x = 0; const uint8_t *x_ptr = fptr;
    for (int i = 0; i < total_points; i++) {
        uint8_t flag = g_flags[i];
        if (flag & 0x02) { int dx = *x_ptr++; if (!(flag & 0x10)) dx = -dx; x += dx; }
        else { if (!(flag & 0x10)) { x += read_i16(x_ptr); x_ptr += 2; } }
        g_x[i] = x;
    }

    int y = 0; const uint8_t *y_ptr = x_ptr;
    for (int i = 0; i < total_points; i++) {
        uint8_t flag = g_flags[i];
        if (flag & 0x04) { int dy = *y_ptr++; if (!(flag & 0x20)) dy = -dy; y += dy; }
        else { if (!(flag & 0x20)) { y += read_i16(y_ptr); y_ptr += 2; } }
        g_y[i] = y;
    }
    return total_points;
}

static void sort_edges(int *active, int count) {
    for (int i = 0; i < count - 1; i++) {
        for (int j = 0; j < count - i - 1; j++) {
            if (g_edges[active[j]].x > g_edges[active[j+1]].x) {
                int tmp = active[j]; active[j] = active[j+1]; active[j+1] = tmp;
            }
        }
    }
}

void strat_ttf_rasterize(const strat_ttf_font_t *font, uint16_t glyph_index, 
                         int pixel_height, uint8_t *out_bitmap, strat_ttf_glyph_metrics_t *metrics) {
    metrics->advance = strat_ttf_get_advance(font, glyph_index);
    int total_points = parse_simple_glyph(font, glyph_index);
    
    if (total_points == 0) {
        metrics->width = 0; metrics->height = 0;
        metrics->x_offset = 0; metrics->y_offset = 0;
        return;
    }

    int32_t scale = (pixel_height << 16) / font->units_per_em;
    int min_y = 0x7FFFFFFF, max_y = 0x80000000;
    
    for (int i = 0; i < total_points; i++) {
        g_x[i] = (g_x[i] * scale) >> 16;
        g_y[i] = (g_y[i] * scale) >> 16; 
        if (g_y[i] < min_y) min_y = g_y[i];
        if (g_y[i] > max_y) max_y = g_y[i];
    }
    
    int w = (metrics->advance * scale) >> 16;
    int h = max_y - min_y;
    if (w <= 0) w = pixel_height / 2;
    if (h <= 0) h = pixel_height;
    if (w > 256) w = 256; if (h > 256) h = 256;
    
    metrics->width = w;
    metrics->height = h;
    metrics->x_offset = 0;
    metrics->y_offset = max_y; 
    
    strat_memset(out_bitmap, 0, w * h);
    g_num_edges = 0;
    
    int start = 0;
    for (int c = 0; c < 128 && start < total_points; c++) {
        int end = g_contour_ends[c];
        if (end >= total_points) break;
        int prev = end;
        for (int i = start; i <= end; i++) {
            int y0 = max_y - g_y[prev];
            int y1 = max_y - g_y[i];
            add_edge(g_x[prev], y0, g_x[i], y1);
            prev = i;
        }
        start = end + 1;
    }

    int active[MAX_EDGES];
    int num_active = 0;

    for (int y = 0; y < h; y++) {
        for (int i = 0; i < g_num_edges; i++) {
            if (g_edges[i].y_min == y) active[num_active++] = i;
        }
        
        for (int i = 0; i < num_active; i++) {
            if (g_edges[active[i]].y_max <= y) {
                active[i] = active[--num_active];
                i--;
            }
        }
        
        sort_edges(active, num_active);
        
        for (int i = 0; i < num_active - 1; i += 2) {
            int x0 = g_edges[active[i]].x >> 16;
            int x1 = g_edges[active[i+1]].x >> 16;
            if (x0 < 0) x0 = 0; if (x1 > w) x1 = w;
            for (int x = x0; x < x1; x++) {
                out_bitmap[y * w + x] = 255; 
            }
        }
        
        for (int i = 0; i < num_active; i++) {
            edge_t *e = &g_edges[active[i]];
            if (e->dy != 0) e->x += (e->dx << 16) / e->dy;
        }
    }
}