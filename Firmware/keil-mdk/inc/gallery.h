/**
 * @file gallery.h
 * @brief SPI Flash TOC reader and non-blocking still/animation Gallery Mode
 *
 * TOC lives in a single 4 KB sector at 0x3FE000 (unused gap on 4 MB SPI Flash):
 *   [0x00..0x07] GalleryHeader_t (8 bytes)
 *   [0x08..    ] GalleryEntry_t[entry_count] (16 bytes each, up to 64 entries)
 */

#ifndef __GALLERY_H__
#define __GALLERY_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GALLERY_TOC_ADDR        0x3FE000UL
#define GALLERY_MAGIC           0x5A415247UL  /* "GRAZ" (little-endian) */
#define GALLERY_VERSION         1U
#define GALLERY_MAX_ENTRIES     64U

/* 1 = Fall back to stock XD0011V5 backgrounds & puff animations if no TOC at 0x3FE000 */
#define GALLERY_FALLBACK_STOCK  1

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t version;
    uint16_t entry_count;
} GalleryHeader_t;

typedef struct __attribute__((packed)) {
    uint32_t flash_addr;      /* Start address in external SPI2 Flash */
    uint8_t  x;               /* Top-left X (0..127) */
    uint8_t  y;               /* Top-left Y (0..159) */
    uint8_t  w;               /* Width in pixels (1..128) */
    uint8_t  h;               /* Height in pixels (1..160) */
    uint16_t frame_count;     /* 1 = still image, >1 = animation */
    uint16_t frame_delay_ms;  /* Inter-frame delay in ms (e.g. 50 ms = 20 FPS) */
    uint32_t frame_stride;    /* Bytes per frame (w * h * 2 = 0xA000 for 128x160) */
} GalleryEntry_t;

bool     Gallery_Init(void);
void     Gallery_Enter(void);
void     Gallery_Exit(void);
bool     Gallery_IsActive(void);
void     Gallery_Next(void);
void     Gallery_Prev(void);
void     Gallery_TogglePause(void);
void     Gallery_Update(void);
uint16_t Gallery_GetCount(void);
uint16_t Gallery_GetIndex(void);

#ifdef __cplusplus
}
#endif

#endif /* __GALLERY_H__ */
