/**
 * @file settings.c
 * @brief Single-page 128x160 Settings UI with SPI Flash persistence & manual/MIC-auto output control
 */

#include "settings.h"
#include "main.h"
#include "nv3029.h"
#include "spi_flash.h"
#include "pwm.h"
#include "mosfet_pwm.h"
#include "serial_rpc.h"
#include "sleep_wake.h"
#include "button.h"
#include <stdio.h>
#include <string.h>

#ifndef MIC_PIN
  #define MIC_PIN           GPIOA, GPIO_PIN_3
#endif
#ifndef GPIO_PA4
  #define GPIO_PA4          GPIOA, GPIO_PIN_4
#endif
#ifndef LP4086_ISET_PIN
  #define LP4086_ISET_PIN   GPIOB, GPIO_PIN_0
#endif

/* 10 discrete sleep countdown levels (10 s .. 60 s) */
static const uint16_t k_sleep_sec[10] = { 10U, 15U, 20U, 25U, 30U, 35U, 40U, 45U, 50U, 60U };
/* 6 PWM frequency presets for TV1/TV2 */
static const uint32_t k_pwm_freq[6]   = { 100UL, 500UL, 1000UL, 5000UL, 10000UL, 20000UL };
static const char    *k_pwm_lbl[6]    = { "100Hz", "500Hz", " 1kHz", " 5kHz", "10kHz", "20kHz" };

/* 11x5 pixel infinity glyph bitmap (bit 10 = leftmost pixel) */
static const uint16_t k_inf_glyph[5] = {
    0x038EU, /* .###...###. */
    0x0451U, /* #...#.#...# */
    0x0421U, /* #....#....# */
    0x0451U, /* #...#.#...# */
    0x038EU  /* .###...###. */
};

typedef enum {
    SET_BRIGHT = 0,
    SET_MAIN_SLEEP,
    SET_GAL_SLEEP,
    SET_ONEWIRE_EN,
    SET_SER_SLEEP,
    SET_TV1_EN,
    SET_TV1_PWM,
    SET_TV2_EN,
    SET_TV2_PWM,
    SET_PWM_FREQ,
    SET_PA4_EN,
    SET_CHRG_PAUSE,
    SET_SAVE_EXIT,
    SET_ITEM_COUNT
} SettingItem_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;           /* offset 0..3:  SETTINGS_MAGIC ("SET1") */
    uint16_t version;         /* offset 4..5:  SETTINGS_VERSION (1) */
    uint8_t  bright_lvl;      /* offset 6:     1..10 -> 10%..100% */
    uint8_t  main_sleep_idx;  /* offset 7:     0..9 */
    uint8_t  gal_sleep_idx;   /* offset 8:     0..9 */
    uint8_t  ser_sleep_idx;   /* offset 9:     0..9 = 10..60s, 10 = NEVER (infinity) */
    uint8_t  onewire_en;      /* offset 10:    0 or 1 */
    uint8_t  tv1_pwm_lvl;     /* offset 11:    1..10 -> 10%..100% */
    uint8_t  tv2_pwm_lvl;     /* offset 12:    1..10 -> 10%..100% */
    uint8_t  pwm_freq_idx;    /* offset 13:    0..5 */
    uint8_t  boot_2wire_en;   /* offset 14:    0 = OFF, 1 = auto-start 2-wire UART after boot guard */
    uint8_t  tv_auto_mask;    /* offset 15:    bit 0 = TV1 AUTO, bit 1 = TV2 AUTO */
} SettingsPersist_t;

static SettingsPersist_t s_cfg;
static bool              s_active         = false;
static uint8_t           s_cursor         = 0U;
static bool              s_pa4_on         = false;
static bool              s_chrg_pause     = false;
static SerialWireMode_t  s_last_wire_mode = SRPC_WIRE_OFF;

static TvOutMode_t       s_tv1_mode       = TV_MODE_OFF;
static TvOutMode_t       s_tv2_mode       = TV_MODE_OFF;
static bool              s_tv1_auto_live  = false;
static bool              s_tv2_auto_live  = false;

static void settings_load_defaults(void)
{
    memset(&s_cfg, 0, sizeof(s_cfg));
    s_cfg.magic          = SETTINGS_MAGIC;
    s_cfg.version        = SETTINGS_VERSION;
    s_cfg.bright_lvl     = 5U;  /* 50% */
    s_cfg.main_sleep_idx = 0U;  /* 10 s */
    s_cfg.gal_sleep_idx  = 2U;  /* 20 s */
    s_cfg.ser_sleep_idx  = 10U; /* NEVER (infinity) */
    s_cfg.onewire_en     = 0U;  /* OFF */
    s_cfg.tv1_pwm_lvl    = 2U;  /* 20% */
    s_cfg.tv2_pwm_lvl    = 2U;  /* 20% */
    s_cfg.pwm_freq_idx   = 2U;  /* 1 kHz */
    s_cfg.boot_2wire_en  = 0U;  /* OFF */
    s_cfg.tv_auto_mask   = 0U;  /* Both OFF */
}

static void settings_apply_outputs(void)
{
    uint32_t freq     = k_pwm_freq[s_cfg.pwm_freq_idx];
    bool     mic_high = (GPIO_ReadInputDataBit(MIC_PIN) == SET);
    bool     tv1_act  = (s_tv1_mode == TV_MODE_ON) || ((s_tv1_mode == TV_MODE_AUTO) && mic_high);
    bool     tv2_act  = (s_tv2_mode == TV_MODE_ON) || ((s_tv2_mode == TV_MODE_AUTO) && mic_high);

    if (tv1_act) {
        SerialRPC_OnPwmCommand(1U, freq, (uint8_t)(s_cfg.tv1_pwm_lvl * 10U));
    } else {
        SerialRPC_OnPwmCommand(1U, freq, 0U);
    }
    s_tv1_auto_live = (s_tv1_mode == TV_MODE_AUTO) && mic_high;

    if (tv2_act) {
        SerialRPC_OnPwmCommand(2U, freq, (uint8_t)(s_cfg.tv2_pwm_lvl * 10U));
    } else {
        SerialRPC_OnPwmCommand(2U, freq, 0U);
    }
    s_tv2_auto_live = (s_tv2_mode == TV_MODE_AUTO) && mic_high;

    if (!tv1_act && !tv2_act) {
        MosfetPWM_AllOff();
    }

    if (s_pa4_on)     GPIO_On(GPIO_PA4);        else GPIO_Off(GPIO_PA4);
    if (s_chrg_pause) GPIO_On(LP4086_ISET_PIN); else GPIO_Off(LP4086_ISET_PIN);
}

static void draw_infinity_symbol(uint8_t x, uint8_t y, uint16_t fg, uint16_t bg)
{
    LCD_FillRect(x, y, 13U, 8U, bg);
    for (uint8_t r = 0U; r < 5U; r++) {
        uint16_t bits = k_inf_glyph[r];
        for (uint8_t c = 0U; c < 11U; c++) {
            if ((bits & (1U << (10U - c))) != 0U) {
                LCD_FillRect((uint8_t)(x + 1U + c), (uint8_t)(y + 1U + r), 1U, 1U, fg);
            }
        }
    }
}

static void draw_row(uint8_t idx)
{
    static const char * const k_names[SET_ITEM_COUNT] = {
        "BRIGHT   :",
        "MAIN SLP :",
        "GAL SLP  :",
        "1W SERIAL:",
        "SER SLP  :",
        "TV1 (PA5):",
        "TV1 PWM  :",
        "TV2 (PB8):",
        "TV2 PWM  :",
        "PWM FREQ :",
        "PA4 OUT  :",
        "CHRG PAUS:",
        "SAVE&EXIT "
    };
    static const char * const k_tv_labels[3] = { "OFF   ", "AUTO  ", "ON!   " };
    static const uint16_t     k_tv_colors[3] = { COLOR_DARKGREY, COLOR_CYAN, COLOR_RED };

    uint16_t y   = (uint16_t)(11U + (idx * 10U));
    bool     sel = (idx == s_cursor);
    uint16_t bg  = sel ? COLOR_BLUE : COLOR_BLACK;
    uint16_t fg  = sel ? COLOR_WHITE : COLOR_CYAN;
    uint16_t vfg = sel ? COLOR_YELLOW : COLOR_WHITE;

    char val[10];
    bool draw_inf = false;

    switch (idx) {
    case SET_BRIGHT:
        snprintf(val, sizeof(val), "%3u%%  ", (unsigned int)(s_cfg.bright_lvl * 10U));
        break;
    case SET_MAIN_SLEEP:
        if (s_cfg.main_sleep_idx >= 10U) {
            snprintf(val, sizeof(val), "      ");
            draw_inf = true;
            vfg = COLOR_GREEN;
        } else {
        snprintf(val, sizeof(val), "%3us  ", (unsigned int)k_sleep_sec[s_cfg.main_sleep_idx]);
        }
        break;
    case SET_GAL_SLEEP:
        if (s_cfg.gal_sleep_idx >= 10U) {
            snprintf(val, sizeof(val), "      ");
            draw_inf = true;
            vfg = COLOR_GREEN;
        } else {
        snprintf(val, sizeof(val), "%3us  ", (unsigned int)k_sleep_sec[s_cfg.gal_sleep_idx]);
        }
        break;
    case SET_ONEWIRE_EN:
        if (!s_cfg.onewire_en) {
            snprintf(val, sizeof(val), "OFF   ");
            vfg = COLOR_DARKGREY;
        } else {
            SerialWireMode_t wm = SerialRPC_GetWireMode();
            if (wm == SRPC_WIRE_1W_PA13)      snprintf(val, sizeof(val), "ON:A13");
            else if (wm == SRPC_WIRE_1W_PA14) snprintf(val, sizeof(val), "ON:A14");
            else                              snprintf(val, sizeof(val), "ON:SCN");
            vfg = COLOR_GREEN;
        }
        break;
    case SET_SER_SLEEP:
        if (s_cfg.ser_sleep_idx >= 10U) {
            snprintf(val, sizeof(val), "      ");
            draw_inf = true;
            vfg = COLOR_GREEN;
        } else {
            snprintf(val, sizeof(val), "%3us  ", (unsigned int)k_sleep_sec[s_cfg.ser_sleep_idx]);
        }
        break;
    case SET_TV1_EN:
        snprintf(val, sizeof(val), "%s", k_tv_labels[(uint8_t)s_tv1_mode % 3U]);
        vfg = k_tv_colors[(uint8_t)s_tv1_mode % 3U];
        break;
    case SET_TV1_PWM:
        snprintf(val, sizeof(val), "%3u%%  ", (unsigned int)(s_cfg.tv1_pwm_lvl * 10U));
        break;
    case SET_TV2_EN:
        snprintf(val, sizeof(val), "%s", k_tv_labels[(uint8_t)s_tv2_mode % 3U]);
        vfg = k_tv_colors[(uint8_t)s_tv2_mode % 3U];
        break;
    case SET_TV2_PWM:
        snprintf(val, sizeof(val), "%3u%%  ", (unsigned int)(s_cfg.tv2_pwm_lvl * 10U));
        break;
    case SET_PWM_FREQ:
        snprintf(val, sizeof(val), "%s ", k_pwm_lbl[s_cfg.pwm_freq_idx]);
        break;
    case SET_PA4_EN:
        snprintf(val, sizeof(val), s_pa4_on ? "ON    " : "OFF   ");
        vfg = s_pa4_on ? COLOR_GREEN : COLOR_DARKGREY;
        break;
    case SET_CHRG_PAUSE:
        snprintf(val, sizeof(val), s_chrg_pause ? "ON    " : "OFF   ");
        vfg = s_chrg_pause ? COLOR_YELLOW : COLOR_DARKGREY;
        break;
    case SET_SAVE_EXIT:
        snprintf(val, sizeof(val), "[1x]  ");
        fg  = sel ? COLOR_YELLOW : COLOR_GREEN;
        vfg = COLOR_GREEN;
        break;
    default:
        val[0] = '\0';
        break;
    }

    LCD_FillRect(0U, (uint8_t)y, NV3029_WIDTH, 9U, bg);
    LCD_draw_string(0U, y, sel ? ">" : " ", COLOR_YELLOW, bg, 1U);
    LCD_draw_string(6U, y, k_names[idx], fg, bg, 1U);
    LCD_draw_string(74U, y, val, vfg, bg, 1U);
    if (draw_inf) {
        draw_infinity_symbol(80U, (uint8_t)y, vfg, bg);
    }
}

static void draw_full_page(void)
{
    LCD_fill_screen(COLOR_BLACK);
    LCD_FillRect(0U, 0U, NV3029_WIDTH, 9U, COLOR_CYAN);
    LCD_draw_string(28U, 1U, "SETTINGS", COLOR_BLACK, COLOR_CYAN, 1U);

    for (uint8_t i = 0U; i < SET_ITEM_COUNT; i++) {
        draw_row(i);
    }

    LCD_FillRect(0U, 141U, NV3029_WIDTH, 1U, COLOR_DARKGREY);
    LCD_draw_string(0U, 143U, "L:Next   1:+/ON      ", COLOR_DARKGREY, COLOR_BLACK, 1U);
    LCD_draw_string(0U, 152U, "2:-/OFF  3:Save&Exit ", COLOR_DARKGREY, COLOR_BLACK, 1U);
}

void Settings_Init(void)
{
    SettingsPersist_t tmp;
    memset(&tmp, 0, sizeof(tmp));
    sFLASH_ReadBuffer((uint8_t *)&tmp, SETTINGS_FLASH_ADDR, (uint16_t)sizeof(tmp));

    if (tmp.magic == SETTINGS_MAGIC && tmp.version == SETTINGS_VERSION &&
        tmp.bright_lvl >= 1U && tmp.bright_lvl <= 10U &&
        tmp.main_sleep_idx <= 10U && tmp.gal_sleep_idx <= 10U &&
        tmp.ser_sleep_idx <= 10U && tmp.onewire_en <= 1U &&
        tmp.tv1_pwm_lvl >= 1U && tmp.tv1_pwm_lvl <= 10U &&
        tmp.tv2_pwm_lvl >= 1U && tmp.tv2_pwm_lvl <= 10U &&
        tmp.pwm_freq_idx < 6U) {
        s_cfg = tmp;
        if (s_cfg.boot_2wire_en > 1U) {
            s_cfg.boot_2wire_en = 0U;
        }
        if (s_cfg.tv_auto_mask == 0xFFU) {
            s_cfg.tv_auto_mask = 0U;
        }
    } else {
        settings_load_defaults();
    }

    /* Restore persisted AUTO modes; static ON and manual GPIOs always boot OFF */
    s_tv1_mode      = (s_cfg.tv_auto_mask & 0x01U) ? TV_MODE_AUTO : TV_MODE_OFF;
    s_tv2_mode      = (s_cfg.tv_auto_mask & 0x02U) ? TV_MODE_AUTO : TV_MODE_OFF;
    s_tv1_auto_live = false;
    s_tv2_auto_live = false;
    s_pa4_on        = false;
    s_chrg_pause    = false;
    s_active        = false;

    PWM_SetDutyCycle(Settings_GetBrightnessPct());
    SleepWake_EnableTimeout(Settings_GetMainSleepSec());
}

void Settings_Save(void)
{
    s_cfg.tv_auto_mask = ((s_tv1_mode == TV_MODE_AUTO) ? 0x01U : 0x00U) |
                         ((s_tv2_mode == TV_MODE_AUTO) ? 0x02U : 0x00U);
    s_cfg.magic   = SETTINGS_MAGIC;
    s_cfg.version = SETTINGS_VERSION;

    sFLASH_EraseSector(SETTINGS_FLASH_ADDR);
    sFLASH_WriteBuffer((uint8_t *)&s_cfg, SETTINGS_FLASH_ADDR, (uint16_t)sizeof(s_cfg));
}

void Settings_Enter(void)
{
    s_active         = true;
    s_cursor         = 0U;
    s_last_wire_mode = SerialRPC_GetWireMode();
    SleepWake_EnableTimeout(30U);
    SleepWake_ResetTimer();
    draw_full_page();
}

void Settings_Exit(bool save)
{
    if (!s_active) return;
    if (save) {
        Settings_Save();
    }
    s_active = false;
    SleepWake_EnableTimeout(Settings_GetMainSleepSec());
    SleepWake_ResetTimer();
    LCD_fill_screen(COLOR_BLACK);
}

bool Settings_IsActive(void)
{
    return s_active;
}

void Settings_NextItem(void)
{
    if (!s_active) return;
    uint8_t prev = s_cursor;
    s_cursor = (uint8_t)((s_cursor + 1U) % SET_ITEM_COUNT);
    draw_row(prev);
    draw_row(s_cursor);
}

void Settings_Adjust(int8_t delta)
{
    if (!s_active || delta == 0) return;

    switch (s_cursor) {
    case SET_BRIGHT:
        if (delta > 0 && s_cfg.bright_lvl < 10U) s_cfg.bright_lvl++;
        else if (delta < 0 && s_cfg.bright_lvl > 1U) s_cfg.bright_lvl--;
        PWM_SetDutyCycle(Settings_GetBrightnessPct());
        break;

    case SET_MAIN_SLEEP:
        if (delta > 0 && s_cfg.main_sleep_idx < 10U) s_cfg.main_sleep_idx++;
        else if (delta < 0 && s_cfg.main_sleep_idx > 0U) s_cfg.main_sleep_idx--;
        break;

    case SET_GAL_SLEEP:
        if (delta > 0 && s_cfg.gal_sleep_idx < 10U) s_cfg.gal_sleep_idx++;
        else if (delta < 0 && s_cfg.gal_sleep_idx > 0U) s_cfg.gal_sleep_idx--;
        break;

    case SET_ONEWIRE_EN:
        s_cfg.onewire_en = (delta > 0) ? 1U : 0U;
        if (!s_cfg.onewire_en) {
            SerialRPC_ReleaseToSWD();
        }
        break;

    case SET_SER_SLEEP:
        if (delta > 0 && s_cfg.ser_sleep_idx < 10U) s_cfg.ser_sleep_idx++;
        else if (delta < 0 && s_cfg.ser_sleep_idx > 0U) s_cfg.ser_sleep_idx--;
        break;

    case SET_TV1_EN:
        s_tv1_mode = (TvOutMode_t)(((uint8_t)s_tv1_mode + ((delta > 0) ? 1U : 2U)) % 3U);
        settings_apply_outputs();
        break;

    case SET_TV1_PWM:
        if (delta > 0 && s_cfg.tv1_pwm_lvl < 10U) s_cfg.tv1_pwm_lvl++;
        else if (delta < 0 && s_cfg.tv1_pwm_lvl > 1U) s_cfg.tv1_pwm_lvl--;
        settings_apply_outputs();
        break;

    case SET_TV2_EN:
        s_tv2_mode = (TvOutMode_t)(((uint8_t)s_tv2_mode + ((delta > 0) ? 1U : 2U)) % 3U);
        settings_apply_outputs();
        break;

    case SET_TV2_PWM:
        if (delta > 0 && s_cfg.tv2_pwm_lvl < 10U) s_cfg.tv2_pwm_lvl++;
        else if (delta < 0 && s_cfg.tv2_pwm_lvl > 1U) s_cfg.tv2_pwm_lvl--;
        settings_apply_outputs();
        break;

    case SET_PWM_FREQ:
        if (delta > 0 && s_cfg.pwm_freq_idx < 5U) s_cfg.pwm_freq_idx++;
        else if (delta < 0 && s_cfg.pwm_freq_idx > 0U) s_cfg.pwm_freq_idx--;
        settings_apply_outputs();
        break;

    case SET_PA4_EN:
        s_pa4_on = (delta > 0);
        settings_apply_outputs();
        break;

    case SET_CHRG_PAUSE:
        s_chrg_pause = (delta > 0);
        settings_apply_outputs();
        break;

    case SET_SAVE_EXIT:
        Settings_Exit(delta > 0);
        return;

    default:
        break;
    }

    draw_row(s_cursor);
}

void Settings_Update(void)
{
    if (!s_active) return;
    SerialWireMode_t wm = SerialRPC_GetWireMode();
    if (wm != s_last_wire_mode) {
        s_last_wire_mode = wm;
        draw_row(SET_ONEWIRE_EN);
    }
}

void Settings_ServiceMicAuto(bool low_batt_lockout)
{
    bool     mic_high = (GPIO_ReadInputDataBit(MIC_PIN) == SET);
    bool     want_on  = mic_high && !low_batt_lockout;
    uint32_t freq     = k_pwm_freq[s_cfg.pwm_freq_idx];
    bool     turned_off_any = false;

    if (s_tv1_mode == TV_MODE_AUTO) {
        if (want_on && !s_tv1_auto_live) {
            SerialRPC_OnPwmCommand(1U, freq, (uint8_t)(s_cfg.tv1_pwm_lvl * 10U));
            s_tv1_auto_live = true;
        } else if (!want_on && s_tv1_auto_live) {
            SerialRPC_OnPwmCommand(1U, freq, 0U);
            s_tv1_auto_live = false;
            turned_off_any  = true;
        }
    } else if (s_tv1_auto_live) {
        s_tv1_auto_live = false;
    }

    if (s_tv2_mode == TV_MODE_AUTO) {
        if (want_on && !s_tv2_auto_live) {
            SerialRPC_OnPwmCommand(2U, freq, (uint8_t)(s_cfg.tv2_pwm_lvl * 10U));
            s_tv2_auto_live = true;
        } else if (!want_on && s_tv2_auto_live) {
            SerialRPC_OnPwmCommand(2U, freq, 0U);
            s_tv2_auto_live = false;
            turned_off_any  = true;
        }
    } else if (s_tv2_auto_live) {
        s_tv2_auto_live = false;
    }

    if (turned_off_any &&
        s_tv1_mode != TV_MODE_ON && !s_tv1_auto_live &&
        s_tv2_mode != TV_MODE_ON && !s_tv2_auto_live) {
        MosfetPWM_AllOff();
    }
}

void Settings_ApplyOutputsOff(void)
{
    /* Keep AUTO armed across sleep; reset static ON! and manual GPIOs to OFF */
    if (s_tv1_mode == TV_MODE_ON) s_tv1_mode = TV_MODE_OFF;
    if (s_tv2_mode == TV_MODE_ON) s_tv2_mode = TV_MODE_OFF;
    s_tv1_auto_live = false;
    s_tv2_auto_live = false;
    s_pa4_on        = false;
    s_chrg_pause    = false;

    MosfetPWM_AllOff();
    GPIO_Off(GPIO_PA4);
    GPIO_Off(LP4086_ISET_PIN);
}

TvOutMode_t Settings_GetTv1Mode(void)        { return s_tv1_mode; }
TvOutMode_t Settings_GetTv2Mode(void)        { return s_tv2_mode; }
uint8_t     Settings_GetBrightnessPct(void)  { return (uint8_t)(s_cfg.bright_lvl * 10U); }
uint16_t    Settings_GetMainSleepSec(void)   { return (s_cfg.main_sleep_idx >= 10U) ? 0U : k_sleep_sec[s_cfg.main_sleep_idx]; }
uint16_t    Settings_GetGallerySleepSec(void){ return (s_cfg.gal_sleep_idx >= 10U) ? 0U : k_sleep_sec[s_cfg.gal_sleep_idx]; }
uint16_t    Settings_GetSerialSleepSec(void) { return (s_cfg.ser_sleep_idx >= 10U) ? 0U : k_sleep_sec[s_cfg.ser_sleep_idx]; }
bool        Settings_IsOneWireEnabled(void)  { return (s_cfg.onewire_en != 0U); }
bool        Settings_IsBoot2WireEnabled(void){ return (s_cfg.boot_2wire_en != 0U); }
