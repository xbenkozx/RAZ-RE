/**
 * @file gallery.c
 * @brief Low-SRAM SPI Flash Gallery Mode (stills + non-blocking DMA animations)
 */

#include "gallery.h"
#include "spi_flash.h"
#include "nv3029.h"
#include "button.h"
#include <string.h>

#if GALLERY_FALLBACK_STOCK
/* Built-in fallback table matching stock XD0011V5 4 MB SPI Flash layout */
static const GalleryEntry_t k_stock_entries[] = {
    /* Normal Mode 128x160 background */
    { 0x000008UL, 0U, 0U, 128U, 160U,  1U,  0U, 0xA000UL },
    /* Boost Mode 128x160 background */
    { 0x00A008UL, 0U, 0U, 128U, 160U,  1U,  0U, 0xA000UL },
    /* Normal Mode 42-frame 128x160 puff animation */
    { 0x0B2A68UL, 0U, 0U, 128U, 160U, 42U, 45U, 0xA000UL },
    /* Boost Mode 42-frame 128x160 puff animation */
    { 0x256A68UL, 0U, 0U, 128U, 160U, 42U, 45U, 0xA000UL }
};
#define STOCK_ENTRY_COUNT ((uint16_t)(sizeof(k_stock_entries) / sizeof(k_stock_entries[0])))
#endif

static GalleryEntry_t s_cur_entry;
static uint16_t       s_entry_count  = 0U;
static uint16_t       s_cur_index    = 0U;
static uint16_t       s_cur_frame    = 0U;
static uint32_t       s_last_ms      = 0U;
static bool           s_active       = false;
static bool           s_paused       = false;
static bool           s_using_toc    = false;
static bool           s_frame_drawn  = false;

static bool gallery_load_entry(uint16_t idx)
{
    if (idx >= s_entry_count)
    {
        return false;
    }

    if (s_using_toc)
    {
        uint32_t addr = GALLERY_TOC_ADDR +
                        (uint32_t)sizeof(GalleryHeader_t) +
                        ((uint32_t)idx * (uint32_t)sizeof(GalleryEntry_t));
        sFLASH_ReadBuffer((uint8_t *)&s_cur_entry, addr, (uint16_t)sizeof(GalleryEntry_t));
    }
    else
    {
#if GALLERY_FALLBACK_STOCK
        s_cur_entry = k_stock_entries[idx];
#else
        return false;
#endif
    }

    /* Sanity-clamp fields so a corrupt TOC entry cannot hang DMA */
    if (s_cur_entry.w == 0U || s_cur_entry.w > NV3029_WIDTH)  s_cur_entry.w = NV3029_WIDTH;
    if (s_cur_entry.h == 0U || s_cur_entry.h > NV3029_HEIGHT) s_cur_entry.h = NV3029_HEIGHT;
    if (s_cur_entry.frame_count == 0U)                        s_cur_entry.frame_count = 1U;
    if (s_cur_entry.frame_stride == 0UL) {
        s_cur_entry.frame_stride = (uint32_t)s_cur_entry.w * (uint32_t)s_cur_entry.h * 2UL;
    }

    /* Clear screen when switching to a non-fullscreen asset */
    if (s_cur_entry.x != 0U || s_cur_entry.y != 0U ||
        s_cur_entry.w < NV3029_WIDTH || s_cur_entry.h < NV3029_HEIGHT)
    {
        LCD_fill_screen(COLOR_BLACK);
    }

    s_cur_index   = idx;
    s_cur_frame   = 0U;
    s_paused      = false;
    s_frame_drawn = false;
    s_last_ms     = Button_GetTicks();
    return true;
}

static void gallery_render_current_frame(void)
{
    uint32_t addr = s_cur_entry.flash_addr +
                    ((uint32_t)s_cur_frame * s_cur_entry.frame_stride);

    LCD_StreamFromFlash(s_cur_entry.x,
                        s_cur_entry.y,
                        s_cur_entry.w,
                        s_cur_entry.h,
                        addr);
    s_frame_drawn = true;
}

bool Gallery_Init(void)
{
    GalleryHeader_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    sFLASH_ReadBuffer((uint8_t *)&hdr, GALLERY_TOC_ADDR, (uint16_t)sizeof(hdr));

    if (hdr.magic == GALLERY_MAGIC &&
        hdr.version == GALLERY_VERSION &&
        hdr.entry_count > 0U)
    {
        s_entry_count = (hdr.entry_count > GALLERY_MAX_ENTRIES)
                            ? GALLERY_MAX_ENTRIES
                            : hdr.entry_count;
        s_using_toc = true;
        return true;
    }

    s_using_toc = false;
#if GALLERY_FALLBACK_STOCK
    s_entry_count = STOCK_ENTRY_COUNT;
    return true;
#else
    s_entry_count = 0U;
    return false;
#endif
}

void Gallery_Enter(void)
{
    if (!Gallery_Init() || s_entry_count == 0U)
    {
        LCD_fill_screen(COLOR_BLACK);
        LCD_draw_string(16, 70, "NO GALLERY", COLOR_RED, COLOR_BLACK, 1);
        return;
    }

    s_active = true;
    gallery_load_entry(0U);
    gallery_render_current_frame();
}

void Gallery_Exit(void)
{
    if (!s_active)
    {
        return;
    }
    s_active = false;
    s_paused = false;
    LCD_fill_screen(COLOR_BLACK);
}

bool Gallery_IsActive(void)
{
    return s_active;
}

void Gallery_Next(void)
{
    if (!s_active || s_entry_count == 0U) return;
    uint16_t next = (uint16_t)((s_cur_index + 1U) % s_entry_count);
    gallery_load_entry(next);
    gallery_render_current_frame();
}

void Gallery_Prev(void)
{
    if (!s_active || s_entry_count == 0U) return;
    uint16_t prev = (s_cur_index == 0U) ? (uint16_t)(s_entry_count - 1U) : (uint16_t)(s_cur_index - 1U);
    gallery_load_entry(prev);
    gallery_render_current_frame();
}

void Gallery_TogglePause(void)
{
    if (!s_active) return;
    s_paused  = !s_paused;
    s_last_ms = Button_GetTicks();
}

void Gallery_Update(void)
{
    if (!s_active || s_paused)
    {
        return;
    }

    if (!s_frame_drawn)
    {
        gallery_render_current_frame();
        s_last_ms = Button_GetTicks();
        return;
    }

    /* Still images only draw once */
    if (s_cur_entry.frame_count <= 1U)
    {
        return;
    }

    uint32_t now   = Button_GetTicks();
    uint32_t delay = (s_cur_entry.frame_delay_ms > 0U) ? s_cur_entry.frame_delay_ms : 40U;

    if ((now - s_last_ms) >= delay)
    {
        s_last_ms   = now;
        s_cur_frame = (uint16_t)((s_cur_frame + 1U) % s_cur_entry.frame_count);
        gallery_render_current_frame();
    }
}

uint16_t Gallery_GetCount(void) { return s_entry_count; }
uint16_t Gallery_GetIndex(void) { return s_cur_index; }
