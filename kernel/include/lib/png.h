#ifndef STRATOS_PNG_H
#define STRATOS_PNG_H

#include <types.h>

/* Decoded PNG Image Structure (32-bit ARGB) */
typedef struct {
    uint32_t width;
    uint32_t height;
    uint8_t *pixels;  /* Raw ARGB buffer: [B, G, R, A] per pixel */
} png_image_t;

/* 
 * Decodes a raw PNG file from memory.
 * Returns 0 on success, -1 on failure.
 * Caller MUST kfree(out->pixels) when done.
 */
int png_decode(const uint8_t *file_data, uint32_t file_size, png_image_t *out);

#endif /* STRATOS_PNG_H */