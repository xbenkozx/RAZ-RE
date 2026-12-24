/* Minimal NV3029 driver implementation (renamed from st7735)
 * Uses SPI1 for the 128x160 LCD and SPI2 for external SPI flash,
 * with stock-style 3-channel ping-pong DMA streaming (CH3=SPI1_TX, CH4=SPI2_RX, CH5=SPI2_TX).
 *
 * Pin mapping (adjustable in nv3029.h):
 *   CS = PA15, SCLK = PB3, MOSI = PB5, RST = PB6, RS(DC) = PB7
 */

#include "nv3029.h"
#include "n32g031.h"
#include "n32g031_dma.h"
#include "n32g031_gpio.h"
#include "n32g031_spi.h"
#include "dma.h"
#include "spi_flash.h"
#include <string.h>

/* Ping-pong halves inside the existing 4096-byte global buffer (0 extra SRAM) */
#define PINGPONG_CHUNK_BYTES    (BUFFER_SIZE / 2U)  /* 2048 bytes per half */

/* Set to 1 to test polling flash reads if you ever want to isolate SPI2 DMA vs SPI1 DMA */
#define LCD_STREAM_POLL_FLASH   0

volatile uint16_t peek_value[] = {0,0,0,0,0,0,0,0,0,0,0};
volatile uint32_t peek_len = 0;
volatile uint8_t spi_rx_data[4]    = {0, 0, 0, 0};
volatile uint8_t spi_rx_data_04[4] = {0, 0, 0, 0};
volatile uint8_t spi_rx_data_d3[4] = {0, 0, 0, 0};

static bool spi1_hw_pins_ready = false;
static int8_t spi1_mode_state = -1;

/* Standard 5x8 font (ASCII 32-127), 5 bytes per character */
const uint8_t font5x8[][5] = {
{0x00,0x00,0x00,0x00,0x00}, // 32 ' '
{0x00,0x00,0x5F,0x00,0x00}, // 33 !
{0x00,0x07,0x00,0x07,0x00}, // 34 "
{0x14,0x7F,0x14,0x7F,0x14}, // 35 #
{0x24,0x2A,0x7F,0x2A,0x12}, // 36 $
{0x23,0x13,0x08,0x64,0x62}, // 37 %
{0x36,0x49,0x55,0x22,0x50}, // 38 &
{0x00,0x05,0x03,0x00,0x00}, // 39 '
{0x00,0x1C,0x22,0x41,0x00}, // 40 (
{0x00,0x41,0x22,0x1C,0x00}, // 41 )
{0x14,0x08,0x3E,0x08,0x14}, // 42 *
{0x08,0x08,0x3E,0x08,0x08}, // 43 +
{0x00,0x50,0x30,0x00,0x00}, // 44 ,
{0x08,0x08,0x08,0x08,0x08}, // 45 -
{0x00,0x60,0x60,0x00,0x00}, // 46 .
{0x20,0x10,0x08,0x04,0x02}, // 47 /
{0x3E,0x51,0x49,0x45,0x3E}, // 48 0
{0x00,0x42,0x7F,0x40,0x00}, // 49 1
{0x42,0x61,0x51,0x49,0x46}, // 50 2
{0x21,0x41,0x45,0x4B,0x31}, // 51 3
{0x18,0x14,0x12,0x7F,0x10}, // 52 4
{0x27,0x45,0x45,0x45,0x39}, // 53 5
{0x3C,0x4A,0x49,0x49,0x30}, // 54 6
{0x01,0x71,0x09,0x05,0x03}, // 55 7
{0x36,0x49,0x49,0x49,0x36}, // 56 8
{0x06,0x49,0x49,0x29,0x1E}, // 57 9
{0x00,0x36,0x36,0x00,0x00}, // 58 :
{0x00,0x56,0x36,0x00,0x00}, // 59 ;
{0x08,0x14,0x22,0x41,0x00}, // 60 <
{0x14,0x14,0x14,0x14,0x14}, // 61 =
{0x00,0x41,0x22,0x14,0x08}, // 62 >
{0x02,0x01,0x51,0x09,0x06}, // 63 ?
{0x32,0x49,0x79,0x41,0x3E}, // 64 @
{0x7E,0x11,0x11,0x11,0x7E}, // 65 A
{0x7F,0x49,0x49,0x49,0x36}, // 66 B
{0x3E,0x41,0x41,0x41,0x22}, // 67 C
{0x7F,0x41,0x41,0x22,0x1C}, // 68 D
{0x7F,0x49,0x49,0x49,0x41}, // 69 E
{0x7F,0x09,0x09,0x09,0x01}, // 70 F
{0x3E,0x41,0x49,0x49,0x7A}, // 71 G
{0x7F,0x08,0x08,0x08,0x7F}, // 72 H
{0x00,0x41,0x7F,0x41,0x00}, // 73 I
{0x20,0x40,0x41,0x3F,0x01}, // 74 J
{0x7F,0x08,0x14,0x22,0x41}, // 75 K
{0x7F,0x40,0x40,0x40,0x40}, // 76 L
{0x7F,0x02,0x0C,0x02,0x7F}, // 77 M
{0x7F,0x04,0x08,0x10,0x7F}, // 78 N
{0x3E,0x41,0x41,0x41,0x3E}, // 79 O
{0x7F,0x09,0x09,0x09,0x06}, // 80 P
{0x3E,0x41,0x51,0x21,0x5E}, // 81 Q
{0x7F,0x09,0x19,0x29,0x46}, // 82 R
{0x46,0x49,0x49,0x49,0x31}, // 83 S
{0x01,0x01,0x7F,0x01,0x01}, // 84 T
{0x3F,0x40,0x40,0x40,0x3F}, // 85 U
{0x1F,0x20,0x40,0x20,0x1F}, // 86 V
{0x7F,0x20,0x18,0x20,0x7F}, // 87 W
{0x63,0x14,0x08,0x14,0x63}, // 88 X
{0x03,0x04,0x78,0x04,0x03}, // 89 Y
{0x61,0x51,0x49,0x45,0x43}, // 90 Z
{0x00,0x7F,0x41,0x41,0x00}, // 91 [
{0x02,0x04,0x08,0x10,0x20}, // 92 backslash
{0x00,0x41,0x41,0x7F,0x00}, // 93 ]
{0x04,0x02,0x01,0x02,0x04}, // 94 ^
{0x40,0x40,0x40,0x40,0x40}, // 95 _
{0x00,0x01,0x02,0x04,0x00}, // 96 `
{0x20,0x54,0x54,0x54,0x78}, // 97 a
{0x7F,0x48,0x44,0x44,0x38}, // 98 b
{0x38,0x44,0x44,0x44,0x20}, // 99 c
{0x38,0x44,0x44,0x48,0x7F}, //100 d
{0x38,0x54,0x54,0x54,0x18}, //101 e
{0x08,0x7E,0x09,0x01,0x02}, //102 f
{0x0C,0x52,0x52,0x52,0x3E}, //103 g
{0x7F,0x08,0x04,0x04,0x78}, //104 h
{0x00,0x44,0x7D,0x40,0x00}, //105 i
{0x20,0x40,0x44,0x3D,0x00}, //106 j
{0x7F,0x10,0x28,0x44,0x00}, //107 k
{0x00,0x41,0x7F,0x40,0x00}, //108 l
{0x7C,0x04,0x18,0x04,0x78}, //109 m
{0x7C,0x08,0x04,0x04,0x78}, //110 n
{0x38,0x44,0x44,0x44,0x38}, //111 o
{0x7C,0x14,0x14,0x14,0x08}, //112 p
{0x08,0x14,0x14,0x18,0x7C}, //113 q
{0x7C,0x08,0x04,0x04,0x08}, //114 r
{0x48,0x54,0x54,0x54,0x20}, //115 s
{0x04,0x3F,0x44,0x40,0x20}, //116 t
{0x3C,0x40,0x40,0x20,0x7C}, //117 u
{0x1C,0x20,0x40,0x20,0x1C}, //118 v
{0x3C,0x40,0x30,0x40,0x3C}, //119 w
{0x44,0x28,0x10,0x28,0x44}, //120 x
{0x0C,0x50,0x50,0x50,0x3C}, //121 y
{0x44,0x64,0x54,0x4C,0x44}, //122 z
{0x00,0x08,0x36,0x41,0x00}, //123 {
{0x00,0x00,0x7F,0x00,0x00}, //124 |
{0x00,0x41,0x36,0x08,0x00}, //125 }
{0x10,0x08,0x08,0x10,0x08}, //126 ~
{0x00,0x00,0x00,0x00,0x00}  //127 DEL
};

static const LcdPacket screen_init_seq_0[] = { // SCREEN TYPE 0
    {CMD_LOW, 0xFF}, {DATA_HIGH, 0xA5},
    {CMD_LOW, 0x3E}, {DATA_HIGH, 0x08},
    {CMD_LOW, LCD_CMD_COLMOD}, {DATA_HIGH, 0x65},
    {CMD_LOW, 0x82}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x98}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x63}, {DATA_HIGH, 0x0F},
    {CMD_LOW, 0x64}, {DATA_HIGH, 0x0F},
    {CMD_LOW, LCD_CMD_INVCTR}, {DATA_HIGH, 0x34},
    {CMD_LOW, 0xB5}, {DATA_HIGH, 0x30},
    {CMD_LOW, 0x83}, {DATA_HIGH, 0x13},
    {CMD_LOW, 0x86}, {DATA_HIGH, 0x04},
    {CMD_LOW, 0x87}, {DATA_HIGH, 0x16},
    {CMD_LOW, 0x88}, {DATA_HIGH, 0x25},
    {CMD_LOW, 0x89}, {DATA_HIGH, 0x2F},
    {CMD_LOW, 0x93}, {DATA_HIGH, 0x63},
    {CMD_LOW, 0x96}, {DATA_HIGH, 0x81},
    {CMD_LOW, LCD_CMD_PWCTR4}, {DATA_HIGH, 0x10},
    {CMD_LOW, 0xE6}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x99}, {DATA_HIGH, 0x01},
    {CMD_LOW, 0x44}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x70}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0x71}, {DATA_HIGH, 0x19},
    {CMD_LOW, 0x72}, {DATA_HIGH, 0x1A},
    {CMD_LOW, 0x73}, {DATA_HIGH, 0x13},
    {CMD_LOW, 0x74}, {DATA_HIGH, 0x19},
    {CMD_LOW, 0x75}, {DATA_HIGH, 0x1D},
    {CMD_LOW, 0x76}, {DATA_HIGH, 0x47},
    {CMD_LOW, 0x77}, {DATA_HIGH, 0x0A},
    {CMD_LOW, 0x78}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0x79}, {DATA_HIGH, 0x47},
    {CMD_LOW, 0x7A}, {DATA_HIGH, 0x05},
    {CMD_LOW, 0x7B}, {DATA_HIGH, 0x09},
    {CMD_LOW, 0x7C}, {DATA_HIGH, 0x0D},
    {CMD_LOW, 0x7D}, {DATA_HIGH, 0x0C},
    {CMD_LOW, 0x7E}, {DATA_HIGH, 0x0C},
    {CMD_LOW, 0x7F}, {DATA_HIGH, 0x08},
    {CMD_LOW, 0xA0}, {DATA_HIGH, 0x0B},
    {CMD_LOW, 0xA1}, {DATA_HIGH, 0x36},
    {CMD_LOW, 0xA2}, {DATA_HIGH, 0x09},
    {CMD_LOW, 0xA3}, {DATA_HIGH, 0x0D},
    {CMD_LOW, 0xA4}, {DATA_HIGH, 0x08},
    {CMD_LOW, 0xA5}, {DATA_HIGH, 0x23},
    {CMD_LOW, 0xA6}, {DATA_HIGH, 0x3B},
    {CMD_LOW, 0xA7}, {DATA_HIGH, 0x04},
    {CMD_LOW, 0xA8}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0xA9}, {DATA_HIGH, 0x38},
    {CMD_LOW, 0xAA}, {DATA_HIGH, 0x0A},
    {CMD_LOW, 0xAB}, {DATA_HIGH, 0x12},
    {CMD_LOW, 0xAC}, {DATA_HIGH, 0x0C},
    {CMD_LOW, 0xAD}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0xAE}, {DATA_HIGH, 0x2F},
    {CMD_LOW, 0xAF}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0xFF}, {DATA_HIGH, 0x00}
};

static const LcdPacket screen_init_seq_1_alt[] = { // SCREEN TYPE 1 (alt)
    {CMD_LOW, 0xFF}, {DATA_HIGH, 0xA5},
    {CMD_LOW, 0x3E}, {DATA_HIGH, 0x08},
    {CMD_LOW, LCD_CMD_COLMOD}, {DATA_HIGH, 0x65},
    {CMD_LOW, 0x82}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x98}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x63}, {DATA_HIGH, 0x0F},
    {CMD_LOW, 0x64}, {DATA_HIGH, 0x0F},
    {CMD_LOW, LCD_CMD_INVCTR}, {DATA_HIGH, 0x34},
    {CMD_LOW, 0xB5}, {DATA_HIGH, 0x30},
    {CMD_LOW, 0x83}, {DATA_HIGH, 0x13},
    {CMD_LOW, 0x86}, {DATA_HIGH, 0x04},
    {CMD_LOW, 0x87}, {DATA_HIGH, 0x19},
    {CMD_LOW, 0x88}, {DATA_HIGH, 0x2F},
    {CMD_LOW, 0x89}, {DATA_HIGH, 0x36},
    {CMD_LOW, 0x93}, {DATA_HIGH, 0x63},
    {CMD_LOW, 0x96}, {DATA_HIGH, 0x81},
    {CMD_LOW, LCD_CMD_PWCTR4}, {DATA_HIGH, 0x10},
    {CMD_LOW, 0xE6}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x99}, {DATA_HIGH, 0x01},
    {CMD_LOW, 0x44}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x70}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0x71}, {DATA_HIGH, 0x19},
    {CMD_LOW, 0x72}, {DATA_HIGH, 0x1A},
    {CMD_LOW, 0x73}, {DATA_HIGH, 0x13},
    {CMD_LOW, 0x74}, {DATA_HIGH, 0x19},
    {CMD_LOW, 0x75}, {DATA_HIGH, 0x1D},
    {CMD_LOW, 0x76}, {DATA_HIGH, 0x47},
    {CMD_LOW, 0x77}, {DATA_HIGH, 0x0A},
    {CMD_LOW, 0x78}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0x79}, {DATA_HIGH, 0x47},
    {CMD_LOW, 0x7A}, {DATA_HIGH, 0x05},
    {CMD_LOW, 0x7B}, {DATA_HIGH, 0x09},
    {CMD_LOW, 0x7C}, {DATA_HIGH, 0x0D},
    {CMD_LOW, 0x7D}, {DATA_HIGH, 0x0C},
    {CMD_LOW, 0x7E}, {DATA_HIGH, 0x0C},
    {CMD_LOW, 0x7F}, {DATA_HIGH, 0x08},
    {CMD_LOW, 0xA0}, {DATA_HIGH, 0x0B},
    {CMD_LOW, 0xA1}, {DATA_HIGH, 0x36},
    {CMD_LOW, 0xA2}, {DATA_HIGH, 0x09},
    {CMD_LOW, 0xA3}, {DATA_HIGH, 0x0D},
    {CMD_LOW, 0xA4}, {DATA_HIGH, 0x08},
    {CMD_LOW, 0xA5}, {DATA_HIGH, 0x23},
    {CMD_LOW, 0xA6}, {DATA_HIGH, 0x3B},
    {CMD_LOW, 0xA7}, {DATA_HIGH, 0x04},
    {CMD_LOW, 0xA8}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0xA9}, {DATA_HIGH, 0x38},
    {CMD_LOW, 0xAA}, {DATA_HIGH, 0x0A},
    {CMD_LOW, 0xAB}, {DATA_HIGH, 0x12},
    {CMD_LOW, 0xAC}, {DATA_HIGH, 0x0C},
    {CMD_LOW, 0xAD}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0xAE}, {DATA_HIGH, 0x2F},
    {CMD_LOW, 0xAF}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0xFF}, {DATA_HIGH, 0x00}
};

static const LcdPacket screen_init_seq_1[] = { // SCREEN TYPE 1
    {CMD_LOW, 0xFF}, {DATA_HIGH, 0xA5},
    {CMD_LOW, 0x3E}, {DATA_HIGH, 0x08},
    {CMD_LOW, 0x3A}, {DATA_HIGH, 0x65},
    {CMD_LOW, 0x82}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x98}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x63}, {DATA_HIGH, 0x0F},
    {CMD_LOW, 0x64}, {DATA_HIGH, 0x0F},
    {CMD_LOW, 0xB4}, {DATA_HIGH, 0x34},
    {CMD_LOW, 0xB5}, {DATA_HIGH, 0x30},
    {CMD_LOW, 0x83}, {DATA_HIGH, 0x13},
    {CMD_LOW, 0x86}, {DATA_HIGH, 0x04},
    {CMD_LOW, 0x87}, {DATA_HIGH, 0x16},
    {CMD_LOW, 0x88}, {DATA_HIGH, 0x25},
    {CMD_LOW, 0x89}, {DATA_HIGH, 0x2F},
    {CMD_LOW, 0x93}, {DATA_HIGH, 0x63},
    {CMD_LOW, 0x96}, {DATA_HIGH, 0x81},
    {CMD_LOW, 0xC3}, {DATA_HIGH, 0x10},
    {CMD_LOW, 0xE6}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x99}, {DATA_HIGH, 0x01},
    {CMD_LOW, 0x44}, {DATA_HIGH, 0x00},
    {CMD_LOW, 0x70}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0x71}, {DATA_HIGH, 0x19},
    {CMD_LOW, 0x72}, {DATA_HIGH, 0x1A},
    {CMD_LOW, 0x73}, {DATA_HIGH, 0x13},
    {CMD_LOW, 0x74}, {DATA_HIGH, 0x19},
    {CMD_LOW, 0x75}, {DATA_HIGH, 0x1D},
    {CMD_LOW, 0x76}, {DATA_HIGH, 0x47},
    {CMD_LOW, 0x77}, {DATA_HIGH, 0x0A},
    {CMD_LOW, 0x78}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0x79}, {DATA_HIGH, 0x47},
    {CMD_LOW, 0x7A}, {DATA_HIGH, 0x05},
    {CMD_LOW, 0x7B}, {DATA_HIGH, 0x09},
    {CMD_LOW, 0x7C}, {DATA_HIGH, 0x0D},
    {CMD_LOW, 0x7D}, {DATA_HIGH, 0x0C},
    {CMD_LOW, 0x7E}, {DATA_HIGH, 0x0C},
    {CMD_LOW, 0x7F}, {DATA_HIGH, 0x08},
    {CMD_LOW, 0xA0}, {DATA_HIGH, 0x0B},
    {CMD_LOW, 0xA1}, {DATA_HIGH, 0x36},
    {CMD_LOW, 0xA2}, {DATA_HIGH, 0x09},
    {CMD_LOW, 0xA3}, {DATA_HIGH, 0x0D},
    {CMD_LOW, 0xA4}, {DATA_HIGH, 0x08},
    {CMD_LOW, 0xA5}, {DATA_HIGH, 0x23},
    {CMD_LOW, 0xA6}, {DATA_HIGH, 0x3B},
    {CMD_LOW, 0xA7}, {DATA_HIGH, 0x04},
    {CMD_LOW, 0xA8}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0xA9}, {DATA_HIGH, 0x38},
    {CMD_LOW, 0xAA}, {DATA_HIGH, 0x0A},
    {CMD_LOW, 0xAB}, {DATA_HIGH, 0x12},
    {CMD_LOW, 0xAC}, {DATA_HIGH, 0x0C},
    {CMD_LOW, 0xAD}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0xAE}, {DATA_HIGH, 0x2F},
    {CMD_LOW, 0xAF}, {DATA_HIGH, 0x07},
    {CMD_LOW, 0xFF}, {DATA_HIGH, 0x00}
};

static const LcdPacket screen_init_seq_2[] = { // SCREEN TYPE 3 (ST7735-style)
    {CMD_LOW, LCD_CMD_FRMCTR1}, {DATA_HIGH, 0x05}, {DATA_HIGH, 0x3C}, {DATA_HIGH, 0x3C},
    {CMD_LOW, LCD_CMD_FRMCTR2}, {DATA_HIGH, 0x05}, {DATA_HIGH, 0x3C}, {DATA_HIGH, 0x3C},
    {CMD_LOW, LCD_CMD_FRMCTR3}, {DATA_HIGH, 0x05}, {DATA_HIGH, 0x3C}, {DATA_HIGH, 0x3C},
                                {DATA_HIGH, 0x05}, {DATA_HIGH, 0x3C}, {DATA_HIGH, 0x3C},
    {CMD_LOW, LCD_CMD_INVCTR},  {DATA_HIGH, 0x03},
    {CMD_LOW, LCD_CMD_PWCTR1},  {DATA_HIGH, 0xA4}, {DATA_HIGH, 0x04}, {DATA_HIGH, 0x84},
    {CMD_LOW, LCD_CMD_PWCTR2},  {DATA_HIGH, 0xC1},
    {CMD_LOW, LCD_CMD_PWCTR3},  {DATA_HIGH, 0x0D}, {DATA_HIGH, 0x00},
    {CMD_LOW, LCD_CMD_PWCTR4},  {DATA_HIGH, 0x8D}, {DATA_HIGH, 0x2A},
    {CMD_LOW, LCD_CMD_PWCTR5},  {DATA_HIGH, 0x8D}, {DATA_HIGH, 0xEE},
    {CMD_LOW, LCD_CMD_VMCTR1},  {DATA_HIGH, 0x0C},
    /* Gamma Correction positive polarity */
    {CMD_LOW, LCD_CMD_GMCTRP1}, {DATA_HIGH, 0x0B}, {DATA_HIGH, 0x21}, {DATA_HIGH, 0x0C},
                                {DATA_HIGH, 0x16}, {DATA_HIGH, 0x2E}, {DATA_HIGH, 0x27},
                                {DATA_HIGH, 0x1F}, {DATA_HIGH, 0x25}, {DATA_HIGH, 0x25},
                                {DATA_HIGH, 0x24}, {DATA_HIGH, 0x2C}, {DATA_HIGH, 0x38},
                                {DATA_HIGH, 0x00}, {DATA_HIGH, 0x03}, {DATA_HIGH, 0x00},
                                {DATA_HIGH, 0x10},
    /* Gamma Correction negative polarity */
    {CMD_LOW, LCD_CMD_GMCTRN1}, {DATA_HIGH, 0x0E}, {DATA_HIGH, 0x1E}, {DATA_HIGH, 0x0E},
                                {DATA_HIGH, 0x18}, {DATA_HIGH, 0x33}, {DATA_HIGH, 0x2D},
                                {DATA_HIGH, 0x28}, {DATA_HIGH, 0x2A}, {DATA_HIGH, 0x28},
                                {DATA_HIGH, 0x26}, {DATA_HIGH, 0x2F}, {DATA_HIGH, 0x3C},
                                {DATA_HIGH, 0x00}, {DATA_HIGH, 0x05}, {DATA_HIGH, 0x05},
                                {DATA_HIGH, 0x10},
    {CMD_LOW, LCD_CMD_TEON},    {DATA_HIGH, 0x00},
    {CMD_LOW, LCD_CMD_COLMOD},  {DATA_HIGH, 0x55}
};

void LCD_cs_low(void)          { GPIO_ResetBits(NV3029_CS_GPIO_PORT,   NV3029_CS_PIN);   }
void LCD_cs_high(void)         { GPIO_SetBits(NV3029_CS_GPIO_PORT,     NV3029_CS_PIN);   }
void LCD_dc_cmd(void)          { GPIO_ResetBits(NV3029_DC_GPIO_PORT,   NV3029_DC_PIN);   }
void LCD_dc_data(void)         { GPIO_SetBits(NV3029_DC_GPIO_PORT,     NV3029_DC_PIN);   }
static void LCD_rst_low(void)  { GPIO_ResetBits(NV3029_RST_GPIO_PORT,  NV3029_RST_PIN);  }
static void LCD_rst_high(void) { GPIO_SetBits(NV3029_RST_GPIO_PORT,    NV3029_RST_PIN);  }
static void LCD_sclk_high(void){ GPIO_SetBits(NV3029_SCLK_GPIO_PORT,   NV3029_SCLK_PIN); }
static void LCD_sclk_low(void) { GPIO_ResetBits(NV3029_SCLK_GPIO_PORT, NV3029_SCLK_PIN); }
static void LCD_mosi_high(void){ GPIO_SetBits(NV3029_MOSI_GPIO_PORT,   NV3029_MOSI_PIN); }
static void LCD_mosi_low(void) { GPIO_ResetBits(NV3029_MOSI_GPIO_PORT, NV3029_MOSI_PIN); }

/**
 * DMA-based SPI1 transmit with mode support
 * mode: 0 = 8-bit standard, 1 = 16-bit (pixel data), 3 = 8-bit
 */
bool SPI1_tx_dma_mode(const uint8_t* buff, uint16_t len, uint32_t timeout_ms, uint8_t mode)
{
    if (buff == NULL || len == 0)
        return false;

    DMA_RequestRemap(DMA_REMAP_SPI1_TX, DMA, DMA_CH3, ENABLE);
    dma_clear_flags(DMA_FLAG_TC3 | DMA_FLAG_HT3 | DMA_FLAG_TE3, DMA);

    uint32_t mem_size  = DMA_MemoryDataSize_Byte;
    uint32_t peri_size = DMA_PERIPH_DATA_SIZE_BYTE;
    if (mode == 1) {
        mem_size  = DMA_MemoryDataSize_HalfWord;
        peri_size = DMA_PERIPH_DATA_SIZE_HALFWORD;
    }

    SPI_Enable(NV3029_SPI, ENABLE);
    SPI_I2S_EnableDma(NV3029_SPI, SPI_I2S_DMA_TX, ENABLE);

    dma_start_transfer(DMA_CH3,
                       (uint32_t)&(NV3029_SPI->DAT),
                       (uint32_t)buff,
                       len,
                       DMA_DIR_PERIPH_DST,
                       DMA_PERIPH_INC_DISABLE,
                       DMA_MEM_INC_ENABLE,
                       peri_size,
                       mem_size,
                       DMA_MODE_NORMAL,
                       DMA_PRIORITY_HIGH,
                       DMA_M2M_DISABLE);

    bool ok = dma_wait_complete(DMA_CH3, timeout_ms);
    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) {}
    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_BUSY_FLAG) == SET) {}

    DMA_EnableChannel(DMA_CH3, DISABLE);
    SPI_I2S_EnableDma(NV3029_SPI, SPI_I2S_DMA_TX, DISABLE);
    dma_clear_flags(DMA_FLAG_TC3 | DMA_FLAG_HT3 | DMA_FLAG_TE3, DMA);

    return ok;
}

bool SPI1_tx_dma(const uint8_t* buff, uint16_t len, uint32_t timeout_ms)
{
    return SPI1_tx_dma_mode(buff, len, timeout_ms, 0);
}

bool SPI1_tx_dma_16bit(const uint16_t* buff, uint16_t count, uint32_t timeout_ms)
{
    return SPI1_tx_dma_mode((const uint8_t*)buff, count, timeout_ms, 1);
}

bool SPI1_tx_dma_async(const uint8_t* buff, uint16_t len, uint32_t timeout_ms)
{
    return SPI1_tx_dma_mode(buff, len, timeout_ms, 3);
}

/**
 * DMA-based SPI1 fill operation with fixed-address read
 * Repeatedly reads from single memory location to fill area
 */
bool SPI1_tx_dma_fill(const uint16_t* pattern, uint32_t total_count, uint32_t timeout_ms)
{
    if (pattern == NULL || total_count == 0)
        return false;

    DMA_RequestRemap(DMA_REMAP_SPI1_TX, DMA, DMA_CH3, ENABLE);
    dma_clear_flags(DMA_FLAG_TC3 | DMA_FLAG_HT3 | DMA_FLAG_TE3, DMA);

    SPI_I2S_EnableDma(NV3029_SPI, SPI_I2S_DMA_TX, ENABLE);

    dma_start_transfer(DMA_CH3,
                       (uint32_t)&(NV3029_SPI->DAT),
                       (uint32_t)pattern,
                       (uint16_t)total_count,
                       DMA_DIR_PERIPH_DST,
                       DMA_PERIPH_INC_DISABLE,
                       DMA_MEM_INC_DISABLE,
                       DMA_PERIPH_DATA_SIZE_HALFWORD,
                       DMA_MemoryDataSize_HalfWord,
                       DMA_MODE_NORMAL,
                       DMA_PRIORITY_HIGH,
                       DMA_M2M_DISABLE);

    bool ok = dma_wait_complete(DMA_CH3, timeout_ms);
    uint32_t wait_count = 10000;
    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_BUSY_FLAG) == SET && wait_count--) {}

    DMA_EnableChannel(DMA_CH3, DISABLE);
    SPI_I2S_EnableDma(NV3029_SPI, SPI_I2S_DMA_TX, DISABLE);
    dma_clear_flags(DMA_FLAG_TC3 | DMA_FLAG_HT3 | DMA_FLAG_TE3, DMA);

    return ok;
}

static void spi1_write_poll_8bit(const uint8_t* buf, uint16_t len)
{
    uint32_t guard;
    for (uint16_t i = 0; i < len; i++) {
        guard = 50000U;
        while ((SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) && --guard) {}
        SPI_I2S_TransmitData(NV3029_SPI, buf[i]);
    }
    guard = 50000U;
    while ((SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) && --guard) {}
    guard = 50000U;
    while ((SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_BUSY_FLAG) == SET) && --guard) {}
}


void LCD_SendCommand_DMA(uint8_t cmd)
{
    LCD_dc_cmd();
    spi1_write_poll_8bit(&cmd, 1);
}

void LCD_SendData_DMA(const uint8_t* data, uint16_t len)
{
    LCD_dc_data();
    if (len <= 8U) {
        spi1_write_poll_8bit(data, len);
    } else {
        SPI1_tx_dma(data, len, 100);
    }
}

void LCD_SendPixels_DMA(const uint16_t* pixels, uint16_t count)
{
    LCD_dc_data();
    SPI1_tx_dma_16bit(pixels, count, 100);
}

void LCD_DrawPixel(uint8_t x, uint8_t y, uint16_t color)
{
    spi1_config(false);
    LCD_cs_low();
    LCD_SetWindow(x, y, x, y);
    spi1_config(true);
    LCD_SendPixels_DMA(&color, 1);
    LCD_cs_high();
}

void LCD_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color)
{
    uint32_t total_pixels = (uint32_t)w * (uint32_t)h;
    spi1_config(false);
    LCD_cs_low();
    LCD_SetWindow(x, y, (uint8_t)(x + w - 1U), (uint8_t)(y + h - 1U));
    LCD_dc_data();

    spi1_config(true);

    if (total_pixels <= 0xFFFFU) {
        SPI1_tx_dma_fill(&color, total_pixels, 1000);
    } else {
        uint16_t full_chunks = (uint16_t)(total_pixels / 0xFFFFU);
        uint16_t remainder   = (uint16_t)(total_pixels % 0xFFFFU);
        for (uint16_t i = 0; i < full_chunks; i++) {
            SPI1_tx_dma_fill(&color, 0xFFFFU, 1000);
        }
        if (remainder > 0U) {
            SPI1_tx_dma_fill(&color, remainder, 1000);
        }
    }

    LCD_cs_high();
}

void LCD_Send_Sequence(const LcdPacket* packet_array, uint32_t length)
{
    for (uint32_t i = 0; i < length; i++) {
        if (packet_array[i].type == CMD_LOW) {
            LCD_SendCommand_DMA(packet_array[i].value);
        } else if (packet_array[i].type == DATA_HIGH) {
            LCD_SendData_DMA(&packet_array[i].value, 1);
        } else if (packet_array[i].type == DELAY_TIME) {
            Delay(packet_array[i].value);
        }
    }
}

void screen_Init(uint8_t screen_type)
{
    switch (screen_type) {
        case 0:
            LCD_Send_Sequence(screen_init_seq_0, sizeof(screen_init_seq_0) / sizeof(LcdPacket));
            break;
        case 1:
            LCD_Send_Sequence(screen_init_seq_1, sizeof(screen_init_seq_1) / sizeof(LcdPacket));
            break;
        case 2:
            LCD_Send_Sequence(screen_init_seq_1_alt, sizeof(screen_init_seq_1_alt) / sizeof(LcdPacket));
            break;
        case 3:
            LCD_Send_Sequence(screen_init_seq_2, sizeof(screen_init_seq_2) / sizeof(LcdPacket));
            break;
        default:
            break;
    }
}

void spi1_pin_init(void)
{
    GPIO_InitType GPIO_InitStructure;

    RCC_EnableAPB2PeriphClk(NV3029_SPI_CLK | RCC_APB2_PERIPH_AFIO |
                            RCC_APB2_PERIPH_GPIOA | RCC_APB2_PERIPH_GPIOB, ENABLE);

    /* CS (PA15) */
    GPIO_InitStruct(&GPIO_InitStructure);
    GPIO_InitStructure.Pin          = NV3029_CS_PIN;
    GPIO_InitStructure.GPIO_Mode    = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.GPIO_Current = GPIO_DC_HIGH;
    GPIO_InitStructure.GPIO_Speed   = GPIO_SPEED_HIGH;
    GPIO_InitStructure.GPIO_Pull    = GPIO_NO_PULL;
    GPIO_InitPeripheral(NV3029_CS_GPIO_PORT, &GPIO_InitStructure);

    /* DC (PB7), RST (PB6) */
    GPIO_InitStructure.Pin = NV3029_DC_PIN | NV3029_RST_PIN;
    GPIO_InitPeripheral(NV3029_DC_GPIO_PORT, &GPIO_InitStructure);

    /* SCLK (PB3) & MOSI (PB5) AF push-pull */
    GPIO_InitStructure.Pin            = NV3029_SCLK_PIN;
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_AF_PP;
    GPIO_InitStructure.GPIO_Alternate = NV3029_SPI_AF;
    GPIO_InitPeripheral(NV3029_SCLK_GPIO_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.Pin = NV3029_MOSI_PIN;
    GPIO_InitPeripheral(NV3029_MOSI_GPIO_PORT, &GPIO_InitStructure);

spi1_hw_pins_ready = true;
spi1_mode_state    = -1; /* Force spi1_config() to re-init SPI1 after sleep/DeInit */
}

void spi1_config(bool sixteen_bit)
{
    int8_t target = sixteen_bit ? 1 : 0;
    if (spi1_hw_pins_ready &&
        spi1_mode_state == target &&
        (NV3029_SPI->CTRL1 & 0x0040U) != 0U) {
        return;
    }
    if (!spi1_hw_pins_ready) {
        spi1_pin_init();
    }
    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_BUSY_FLAG) == SET) {}
    SPI_Enable(NV3029_SPI, DISABLE);

    SPI_InitType spi;
    SPI_InitStruct(&spi);
    spi.DataDirection = SPI_DIR_DOUBLELINE_FULLDUPLEX;
    spi.SpiMode       = SPI_MODE_MASTER;
    spi.DataLen       = sixteen_bit ? SPI_DATA_SIZE_16BITS : SPI_DATA_SIZE_8BITS;
    spi.CLKPOL        = SPI_CLKPOL_HIGH;          /* Mode 3 */
    spi.CLKPHA        = SPI_CLKPHA_SECOND_EDGE;   /* Mode 3 */
    spi.NSS           = SPI_NSS_SOFT;
    spi.BaudRatePres  = SPI_BR_PRESCALER_2;       /* 24 MHz (matches stock speed) */
    spi.FirstBit      = SPI_FB_MSB;
    spi.CRCPoly       = 7;

    SPI_Init(NV3029_SPI, &spi);
    SPI_Enable(NV3029_SPI, ENABLE);
    spi1_mode_state = target;
}

void spi1_init_bitbang(void)
{
    GPIO_InitType GPIO_InitStructure;

    SPI_Enable(NV3029_SPI, DISABLE);
    spi1_hw_pins_ready = false;

    GPIO_InitStruct(&GPIO_InitStructure);
    GPIO_InitStructure.Pin          = NV3029_SCLK_PIN;
    GPIO_InitStructure.GPIO_Mode    = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.GPIO_Speed   = GPIO_SPEED_HIGH;
    GPIO_InitStructure.GPIO_Current = GPIO_DC_HIGH;
    GPIO_InitPeripheral(NV3029_SCLK_GPIO_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.Pin = NV3029_MOSI_PIN;
    GPIO_InitPeripheral(NV3029_MOSI_GPIO_PORT, &GPIO_InitStructure);
    spi1_mode_state = -1;
}

/**
 * @brief One-wire SPI protocol: send command byte, then read 4 bytes via bit-banging
 */
static void spi1_onewire_bitbang(uint8_t tx_byte, uint8_t low_or_high)
{
    uint8_t byte_idx, bit_idx, bit_val;
    GPIO_InitType GPIO_InitStructure;

    spi1_init_bitbang();

    LCD_cs_high();
    LCD_mosi_high();
    LCD_sclk_high();
    LCD_dc_data();
    LCD_cs_low();

    if (low_or_high)
        LCD_dc_data();
    else
        LCD_dc_cmd();

    for (bit_idx = 0; bit_idx < 8; ++bit_idx) {
        bit_val = (tx_byte >> (7 - bit_idx)) & 0x01;
        if (bit_val) {
            LCD_mosi_high();
        } else {
            LCD_mosi_low();
        }
        LCD_sclk_low();
        LCD_sclk_high();
    }

    /* Switch MOSI to input to read response bytes */
    GPIO_InitStruct(&GPIO_InitStructure);
    GPIO_InitStructure.Pin       = NV3029_MOSI_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_MODE_INPUT;
    GPIO_InitStructure.GPIO_Pull = GPIO_NO_PULL;
    GPIO_InitPeripheral(NV3029_MOSI_GPIO_PORT, &GPIO_InitStructure);

    LCD_sclk_low();
    LCD_sclk_high();

    for (byte_idx = 0; byte_idx < 4; ++byte_idx) {
        spi_rx_data[byte_idx] = 0x00;
        for (bit_idx = 0; bit_idx < 8; ++bit_idx) {
            LCD_sclk_low();
            bit_val = (GPIO_ReadInputDataBit(NV3029_MOSI_GPIO_PORT, NV3029_MOSI_PIN) != 0) ? 1 : 0;
            spi_rx_data[byte_idx] = (uint8_t)((spi_rx_data[byte_idx] << 1) | bit_val);
            LCD_sclk_high();
        }
    }

    LCD_cs_high();
}

void LCD_init(void)
{
    GPIO_Init(LCD_FLASH_PWR_EN_PIN, GPIO_MODE_OUTPUT_OD);
    GPIO_Off(LCD_FLASH_PWR_EN_PIN);

    spi1_pin_init();

    LCD_rst_high();
    Delay(50);
    LCD_rst_low();
    Delay(50);
    LCD_rst_high();
    Delay(50);
    LCD_cs_low();
    LCD_dc_cmd();

    spi1_config(false);
    LCD_rst_low();
    Delay(10);
    LCD_rst_high();
    Delay(20);
    LCD_SendCommand_DMA(LCD_CMD_SWRESET);
    Delay(10);
    LCD_SendCommand_DMA(LCD_CMD_SLPOUT);
    Delay(20);
    LCD_SendCommand_DMA(LCD_CMD_DISPON);

    spi1_onewire_bitbang(0x04, 0x00);
    spi_rx_data_04[0] = spi_rx_data[0];
    spi_rx_data_04[1] = spi_rx_data[1];
    spi_rx_data_04[2] = spi_rx_data[2];

    uint8_t screen_type = 0xFF;
    if (spi_rx_data[0] == 0x33 && spi_rx_data[1] == 0x30 && spi_rx_data[2] == 0x25) {
        spi1_onewire_bitbang(0xD3, 0x00);
        spi_rx_data_d3[0] = spi_rx_data[0];
        spi_rx_data_d3[1] = spi_rx_data[1];
        spi_rx_data_d3[2] = spi_rx_data[2];
        if (spi_rx_data[0] == 0x33 && spi_rx_data[1] == 0x30 && spi_rx_data[2] == 0x25) {
            screen_type = 0;
        } else {
            screen_type = 2;
        }
    } else if (spi_rx_data[0] == 0x7C && spi_rx_data[1] == 0x89 && spi_rx_data[2] == 0xF0) {
        screen_type = 3;
    } else {
        screen_type = 2;
    }

    spi1_config(false);
    LCD_cs_low();
    LCD_rst_low();
    Delay(150);
    LCD_rst_high();
    Delay(200);
    LCD_SendCommand_DMA(LCD_CMD_SWRESET);
    Delay(150);
    LCD_SendCommand_DMA(LCD_CMD_SLPOUT);
    Delay(200);

    screen_Init(screen_type);

    LCD_SendCommand_DMA(LCD_CMD_MADCTL);
    if (screen_type == 0 || screen_type == 1 || screen_type == 2) {
        uint8_t madctl = 0x80;
        LCD_SendData_DMA(&madctl, 1);
    } else if (screen_type == 3) {
        uint8_t madctl = 0xC0;
        LCD_SendData_DMA(&madctl, 1);
    }

    LCD_SendCommand_DMA(LCD_CMD_DISPON);
    LCD_SendCommand_DMA(LCD_CMD_RAMWR);
    LCD_cs_high();
    LCD_fill_screen(COLOR_BLACK);
}

void LCD_fill_screen(uint16_t color)
{
    uint32_t total_pixels = (uint32_t)NV3029_WIDTH * (uint32_t)NV3029_HEIGHT;
    spi1_config(false);
    LCD_cs_low();
    LCD_SetWindow(0, 0, NV3029_WIDTH - 1, NV3029_HEIGHT - 1);
    LCD_dc_data();
    spi1_config(true);

    if (total_pixels <= 0xFFFFU) {
        SPI1_tx_dma_fill(&color, total_pixels, 1000);
    } else {
        uint16_t full_chunks = (uint16_t)(total_pixels / 0xFFFFU);
        uint16_t remainder   = (uint16_t)(total_pixels % 0xFFFFU);
        for (uint16_t i = 0; i < full_chunks; i++) {
            SPI1_tx_dma_fill(&color, 0xFFFFU, 1000);
        }
        if (remainder > 0U) {
            SPI1_tx_dma_fill(&color, remainder, 1000);
        }
    }

    LCD_cs_high();
}

void LCD_draw_char(uint16_t x, uint16_t y, char c, uint16_t color, uint16_t bgcolor, uint8_t scale)
{
    if (c < 32 || c > 127) c = '?';
    if (scale == 0) scale = 1;

    uint8_t index = (uint8_t)(c - 32);
    if (index >= 96) index = 0;

    const uint8_t* glyph = font5x8[index];
    uint16_t char_width  = (uint16_t)(6U * scale);
    uint16_t char_height = (uint16_t)(8U * scale);

    LCD_SetWindow((uint8_t)x, (uint8_t)y,
                  (uint8_t)(x + char_width - 1U),
                  (uint8_t)(y + char_height - 1U));
    LCD_dc_data();

    uint8_t fg_hi = (uint8_t)(color >> 8);
    uint8_t fg_lo = (uint8_t)(color & 0xFFU);
    uint8_t bg_hi = (uint8_t)(bgcolor >> 8);
    uint8_t bg_lo = (uint8_t)(bgcolor & 0xFFU);

    for (uint16_t py = 0; py < char_height; py++) {
        uint8_t row = (uint8_t)(py / scale);
        for (uint16_t px = 0; px < char_width; px++) {
            uint8_t col = (uint8_t)(px / scale);
            bool set = (col < 5U) && ((glyph[col] & (1U << row)) != 0U);

            while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) {}
            SPI_I2S_TransmitData(NV3029_SPI, set ? fg_hi : bg_hi);
            while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) {}
            SPI_I2S_TransmitData(NV3029_SPI, set ? fg_lo : bg_lo);
        }
    }

    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) {}
    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_BUSY_FLAG) == SET) {}
}



void LCD_SetWindow(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1)
{
    uint8_t data[4];

    /* Safety guard: switch back to 8-bit with CS HIGH if previous call used 16-bit */
    if (spi1_mode_state != 0) {
        LCD_cs_high();
        spi1_config(false);
        LCD_cs_low();
    }

    LCD_SendCommand_DMA(LCD_CMD_CASET);
    data[0] = 0x00; data[1] = x0; data[2] = 0x00; data[3] = x1;
    LCD_SendData_DMA(data, 4);

    LCD_SendCommand_DMA(LCD_CMD_RASET);
    data[0] = 0x00; data[1] = y0; data[2] = 0x00; data[3] = y1;
    LCD_SendData_DMA(data, 4);

    LCD_SendCommand_DMA(LCD_CMD_RAMWR);
}

void LCD_draw_string(uint16_t x, uint16_t y, const char* s, uint16_t color, uint16_t bgcolor, uint8_t scale)
{
    if (scale == 0) scale = 1;
    if (s == NULL) return;

    spi1_config(false);
    LCD_cs_low();
    uint16_t cx = x;
    for (size_t i = 0; s[i] != '\0'; ++i) {
        LCD_draw_char(cx, y, s[i], color, bgcolor, scale);
        cx = (uint16_t)(cx + (6U * scale));
    }
    LCD_cs_high();
}

void LCD_test_grid(void)
{
    Delay(500);

    for (uint16_t x = 0; x < NV3029_WIDTH; x += 16) {
        LCD_cs_low();
        LCD_SetWindow((uint8_t)x, 0, (uint8_t)x, NV3029_HEIGHT - 1);
        spi1_config(true);
        LCD_dc_data();
        uint16_t white = COLOR_WHITE;
        SPI1_tx_dma_fill(&white, NV3029_HEIGHT, 100);
        LCD_cs_high();
    }
    Delay(500);

    for (uint16_t y = 0; y < NV3029_HEIGHT; y += 16) {
        LCD_cs_low();
        LCD_SetWindow(0, (uint8_t)y, NV3029_WIDTH - 1, (uint8_t)y);
        spi1_config(true);
        LCD_dc_data();
        uint16_t red = COLOR_RED;
        SPI1_tx_dma_fill(&red, NV3029_WIDTH, 100);
        LCD_cs_high();
    }
    Delay(500);

    LCD_FillRect(10, 10, 10, 10, COLOR_WHITE);
}

void LCD_test_char(void)
{
    LCD_cs_low();
    for (uint8_t index = 32; index <= 127; index++) {
        LCD_draw_char(0, 0, (char)index, COLOR_WHITE, COLOR_BLACK, 4);
        Delay(100);
    }
    LCD_cs_high();
}

void LCD_diag(void)
{
    LCD_fill_screen(COLOR_RED);
    Delay(200);
    LCD_fill_screen(COLOR_GREEN);
    Delay(200);
    LCD_fill_screen(COLOR_BLUE);
    Delay(200);
    LCD_fill_screen(COLOR_WHITE);
    Delay(200);
    LCD_FillRect(0, 10, 10, 100, COLOR_RED);
    Delay(200);
    LCD_fill_screen(COLOR_BLACK);
    Delay(200);
    LCD_test_grid();
    Delay(200);
    LCD_fill_screen(COLOR_BLUE);
    Delay(200);
    LCD_test_char();
    Delay(200);
    LCD_fill_screen(COLOR_WHITE);
    Delay(200);
    LCD_draw_string(0, 0,  "Hello world", COLOR_WHITE, COLOR_MAGENTA, 1);
    LCD_draw_string(0, 20, "Hello world", COLOR_RED,   COLOR_WHITE,   2);
    LCD_draw_string(0, 40, "Hello world", COLOR_BLACK, COLOR_NAVY,    1);
    LCD_draw_string(0, 60, "Hello world", COLOR_NAVY,  COLOR_GREEN,   2);
    Delay(1000);
    LCD_fill_screen(COLOR_BLACK);
}

/* ======================================================================
 *  3-CHANNEL PING-PONG FLASH-TO-LCD DMA STREAMER (mirrors stock FUN_08001948)
 * ====================================================================== */

static uint8_t* flash_buffer_ptr = NULL;
static uint32_t flash_buffer_size = 0;
static volatile uint32_t flash_read_addr = 0;
static volatile uint16_t flash_read_count = 0;
static volatile bool flash_dma_busy = false;
static uint8_t spi2_dummy_tx = 0xFF; /* Single dummy byte to clock SPI2 RX (MEM_INC_DISABLE) */

void LCD_flash_dma_init(void)
{
    /* Map all three channels once:
     *   DMA_CH3 = SPI1_TX (LCD)
     *   DMA_CH4 = SPI2_RX (Flash read)
     *   DMA_CH5 = SPI2_TX (Flash dummy clocks / Flash write)
     */
    DMA_RequestRemap(DMA_REMAP_SPI1_TX, DMA, DMA_CH3, ENABLE);
    DMA_RequestRemap(DMA_REMAP_SPI2_RX, DMA, DMA_CH4, ENABLE);
    DMA_RequestRemap(DMA_REMAP_SPI2_TX, DMA, DMA_CH5, ENABLE);
}

/* Wait for SPI2 idle, drain any queued RNE bytes, and clear OVR (DAT then STS read) */
static void spi2_flush_rx_ovr(void)
{
    while (SPI_I2S_GetStatus(sFLASH_SPI, SPI_I2S_BUSY_FLAG) == SET) {}
    while (SPI_I2S_GetStatus(sFLASH_SPI, SPI_I2S_RNE_FLAG) == SET) {
        (void)SPI_I2S_ReceiveData(sFLASH_SPI);
    }
    (void)SPI_I2S_ReceiveData(sFLASH_SPI);
    (void)SPI_I2S_GetStatus(sFLASH_SPI, SPI_I2S_RNE_FLAG);
}


/**
 * @brief Stream an RGB565 (big-endian) image directly from SPI2 flash to an LCD window
 *        using 3-channel ping-pong DMA (mirrors stock FUN_08001948).
 *
 * Uses global `buffer[BUFFER_SIZE]` split into two halves (2048 B each):
 *   pingpong[0] = &buffer[0]
 *   pingpong[1] = &buffer[BUFFER_SIZE / 2]
 *
 * SPI2 reads the next chunk into pingpong[!bank] at the exact same time SPI1
 * transmits pingpong[bank] to the LCD, with both CS lines held LOW for the entire image.
 */
bool LCD_StreamFromFlash(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint32_t flash_addr)
{
    uint32_t total_bytes = (uint32_t)w * (uint32_t)h * 2U;
    if (total_bytes == 0U) {
        return true;
    }

    /* Switch SPI1 to 8-bit BEFORE pulling LCD CS low (prevents SCLK glitch) */
    spi1_config(false);
    LCD_cs_low();
    LCD_SetWindow(x, y, (uint8_t)(x + w - 1U), (uint8_t)(y + h - 1U));
    LCD_dc_data();

    uint32_t offset = 0U;
    bool ok = true;

    while (offset < total_bytes) {
        uint32_t rem = total_bytes - offset;
        uint16_t chunk_len = (rem > BUFFER_SIZE) ? (uint16_t)BUFFER_SIZE : (uint16_t)rem;

#if LCD_STREAM_POLL_FLASH
        sFLASH_ReadBuffer(buffer, flash_addr + offset, chunk_len);
#else
        /* 1. Read chunk_len bytes from SPI2 Flash with clean CS framing */
        DMA_RequestRemap(DMA_REMAP_SPI2_RX, DMA, DMA_CH4, ENABLE);
        DMA_RequestRemap(DMA_REMAP_SPI2_TX, DMA, DMA_CH5, ENABLE);
        spi2_flush_rx_ovr();

        sFLASH_StartReadSequence(flash_addr + offset);
        spi2_flush_rx_ovr();

        dma_prepare_transfer(DMA_CH4,
                             (uint32_t)&sFLASH_SPI->DAT,
                             (uint32_t)buffer,
                             chunk_len,
                             DMA_DIR_PERIPH_SRC,
                             DMA_PERIPH_INC_DISABLE,
                             DMA_MEM_INC_ENABLE,
                             DMA_PERIPH_DATA_SIZE_BYTE,
                             DMA_MemoryDataSize_Byte,
                             DMA_MODE_NORMAL,
                             DMA_PRIORITY_VERY_HIGH,
                             DMA_M2M_DISABLE);

        dma_prepare_transfer(DMA_CH5,
                             (uint32_t)&sFLASH_SPI->DAT,
                             (uint32_t)&spi2_dummy_tx,
                             chunk_len,
                             DMA_DIR_PERIPH_DST,
                             DMA_PERIPH_INC_DISABLE,
                             DMA_MEM_INC_DISABLE,
                             DMA_PERIPH_DATA_SIZE_BYTE,
                             DMA_MemoryDataSize_Byte,
                             DMA_MODE_NORMAL,
                             DMA_PRIORITY_MEDIUM,
                             DMA_M2M_DISABLE);

        /* Arm DMA channels BEFORE enabling SPI2 DMA requests */
        DMA_EnableChannel(DMA_CH4, ENABLE);
        SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_RX, ENABLE);
        DMA_EnableChannel(DMA_CH5, ENABLE);
        SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_TX, ENABLE);

        if (!dma_wait_complete(DMA_CH4, 500)) {
            ok = false;
        }
        while (SPI_I2S_GetStatus(sFLASH_SPI, SPI_I2S_BUSY_FLAG) == SET) {}

        DMA_EnableChannel(DMA_CH5, DISABLE);
        DMA_EnableChannel(DMA_CH4, DISABLE);
        SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_TX, DISABLE);
        SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_RX, DISABLE);
        DMA_ClearFlag(DMA_FLAG_TC4 | DMA_FLAG_HT4 | DMA_FLAG_TE4 |
                      DMA_FLAG_TC5 | DMA_FLAG_HT5 | DMA_FLAG_TE5, DMA);
        spi2_flush_rx_ovr();
        sFLASH_CS_HIGH();
        if (!ok) break;
#endif

        /* 2. Stream chunk_len bytes to NV3029 LCD via SPI1 TX DMA */
        if (!SPI1_tx_dma(buffer, chunk_len, 500)) {
            ok = false;
            break;
        }

        offset += chunk_len;
    }

    LCD_cs_high();
    return ok;
}
void displayPhoto(uint32_t addr, uint32_t byteCount)
{
    (void)byteCount;
    LCD_StreamFromFlash(80, 0, 40, 40, addr);
}

void displayFullPhotoChunked(uint32_t startAddr)
{
    LCD_StreamFromFlash(0, 0, NV3029_WIDTH, NV3029_HEIGHT, startAddr);
}

void LCD_animation(LCD_Window lcdAnimWindow, uint8_t frame_count, uint32_t anim_addr)
{
    uint8_t  w = (uint8_t)(lcdAnimWindow.x1 - lcdAnimWindow.x0 + 1U);
    uint8_t  h = (uint8_t)(lcdAnimWindow.y1 - lcdAnimWindow.y0 + 1U);
    uint32_t frame_size = (uint32_t)w * (uint32_t)h * 2U;

    for (uint8_t frame = 0; frame < frame_count; frame++) {
        LCD_StreamFromFlash(lcdAnimWindow.x0, lcdAnimWindow.y0, w, h,
                            anim_addr + (uint32_t)frame * frame_size);
    }
}

bool LCD_write_buffer_to_window(const uint16_t* data, uint32_t pixel_count, uint32_t wait_ms)
{
    spi1_config(true);
    LCD_dc_data();
    return SPI1_tx_dma_16bit(data, (uint16_t)pixel_count, wait_ms);
}

/* ======================================================================
 *  ASYNC FLASH READ FUNCTIONS (used by flashScreen)
 * ====================================================================== */

void LCD_flash_read_async(uint32_t flash_addr, uint16_t byte_count, uint8_t* dest_buffer, uint32_t dest_size)
{
    if (flash_dma_busy) return;
    if (dest_buffer == NULL || dest_size < byte_count || byte_count == 0U) return;

    flash_read_addr   = flash_addr;
    flash_read_count  = byte_count;
    flash_buffer_ptr  = dest_buffer;
    flash_buffer_size = dest_size;
    flash_dma_busy    = true;

    DMA_RequestRemap(DMA_REMAP_SPI2_RX, DMA, DMA_CH4, ENABLE);
    DMA_RequestRemap(DMA_REMAP_SPI2_TX, DMA, DMA_CH5, ENABLE);

    /* 1. Start flash READ stream (CS stays LOW, 0x03 + 24-bit addr) */
    sFLASH_StartReadSequence(flash_addr);
    spi2_flush_rx_ovr();
    /* 2. Enable SPI2 DMA requests for both RX and TX */
    SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_RX, ENABLE);
    SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_TX, ENABLE);

    /* 3. Start RX DMA (CH4) before TX dummy-clock DMA (CH5) */
    dma_start_transfer(DMA_CH4,
                       (uint32_t)&sFLASH_SPI->DAT,
                       (uint32_t)dest_buffer,
                       byte_count,
                       DMA_DIR_PERIPH_SRC,
                       DMA_PERIPH_INC_DISABLE,
                       DMA_MEM_INC_ENABLE,
                       DMA_PERIPH_DATA_SIZE_BYTE,
                       DMA_MemoryDataSize_Byte,
                       DMA_MODE_NORMAL,
                       DMA_PRIORITY_HIGH,
                       DMA_M2M_DISABLE);

    dma_start_transfer(DMA_CH5,
                       (uint32_t)&sFLASH_SPI->DAT,
                       (uint32_t)&spi2_dummy_tx,
                       byte_count,
                       DMA_DIR_PERIPH_DST,
                       DMA_PERIPH_INC_DISABLE,
                       DMA_MEM_INC_DISABLE,
                       DMA_PERIPH_DATA_SIZE_BYTE,
                       DMA_MemoryDataSize_Byte,
                       DMA_MODE_NORMAL,
                       DMA_PRIORITY_HIGH,
                       DMA_M2M_DISABLE);
}

bool LCD_is_flash_read_complete(void)
{
    if (!flash_dma_busy) return true;

    if (DMA_GetFlagStatus(DMA_FLAG_TC4, DMA) == SET ||
        DMA_GetFlagStatus(DMA_FLAG_TE4, DMA) == SET) {
        DMA_EnableChannel(DMA_CH5, DISABLE);
        DMA_EnableChannel(DMA_CH4, DISABLE);
        while (SPI_I2S_GetStatus(sFLASH_SPI, SPI_I2S_BUSY_FLAG) == SET) {}

        SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_RX, DISABLE);
        SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_TX, DISABLE);
        (void)SPI_I2S_ReceiveData(sFLASH_SPI);

        sFLASH_CS_HIGH();

        DMA_ClearFlag(DMA_FLAG_TC4 | DMA_FLAG_HT4 | DMA_FLAG_TE4, DMA);
        DMA_ClearFlag(DMA_FLAG_TC5 | DMA_FLAG_HT5 | DMA_FLAG_TE5, DMA);

        flash_dma_busy = false;
        return true;
    }

    return false;
}

const uint8_t* LCD_get_flash_buffer(void)
{
    return flash_buffer_ptr;
}

/* ======================================================================
 *  ASYNC FLASH WRITE FUNCTIONS (DMA-based with page boundary handling)
 * ====================================================================== */

#define FLASH_PAGE_SIZE 256

typedef enum {
    FLASH_WRITE_IDLE = 0,
    FLASH_WRITE_DMA_IN_PROGRESS,
    FLASH_WRITE_WAITING_FOR_FLASH
} FlashWriteState;

static volatile FlashWriteState flash_write_state = FLASH_WRITE_IDLE;
static const uint8_t* flash_write_buffer_start = NULL;
static uint32_t flash_write_start_addr = 0;
static uint32_t flash_write_total_bytes = 0;
static uint32_t flash_write_bytes_written = 0;

void LCD_flash_write_async(uint32_t flash_addr, uint32_t byte_count, const uint8_t* src_buffer)
{
    if (flash_write_state != FLASH_WRITE_IDLE) return;
    if (src_buffer == NULL || byte_count == 0) return;

    flash_write_buffer_start  = src_buffer;
    flash_write_start_addr    = flash_addr;
    flash_write_total_bytes   = byte_count;
    flash_write_bytes_written = 0;

    DMA_RequestRemap(DMA_REMAP_SPI2_TX, DMA, DMA_CH5, ENABLE);

    uint32_t current_addr      = flash_write_start_addr;
    uint32_t bytes_remaining   = flash_write_total_bytes;
    uint32_t bytes_to_page_end = FLASH_PAGE_SIZE - (current_addr % FLASH_PAGE_SIZE);
    uint16_t bytes_this_write  = (uint16_t)((bytes_remaining < bytes_to_page_end)
                                            ? bytes_remaining : bytes_to_page_end);

    sFLASH_WriteEnable();

    sFLASH_CS_LOW();
    sFLASH_SendByte(sFLASH_CMD_WRITE);
    sFLASH_SendByte((uint8_t)((current_addr >> 16) & 0xFFU));
    sFLASH_SendByte((uint8_t)((current_addr >> 8)  & 0xFFU));
    sFLASH_SendByte((uint8_t)(current_addr         & 0xFFU));

    SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_TX, ENABLE);

    dma_start_transfer(DMA_CH5,
                       (uint32_t)&sFLASH_SPI->DAT,
                       (uint32_t)src_buffer,
                       bytes_this_write,
                       DMA_DIR_PERIPH_DST,
                       DMA_PERIPH_INC_DISABLE,
                       DMA_MEM_INC_ENABLE,
                       DMA_PERIPH_DATA_SIZE_BYTE,
                       DMA_MemoryDataSize_Byte,
                       DMA_MODE_NORMAL,
                       DMA_PRIORITY_HIGH,
                       DMA_M2M_DISABLE);

    flash_write_state = FLASH_WRITE_DMA_IN_PROGRESS;
}

bool LCD_is_flash_write_complete(void)
{
    if (flash_write_state == FLASH_WRITE_IDLE) return true;

    if (flash_write_state == FLASH_WRITE_DMA_IN_PROGRESS) {
        if (DMA_GetFlagStatus(DMA_FLAG_TC5, DMA) == SET) {
            DMA_EnableChannel(DMA_CH5, DISABLE);
            /* Wait for SPI2 shift register to finish clocking out the last byte before CS HIGH */
            while (SPI_I2S_GetStatus(sFLASH_SPI, SPI_I2S_BUSY_FLAG) == SET) {}
            SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_TX, DISABLE);
            (void)SPI_I2S_ReceiveData(sFLASH_SPI); /* Drain RX overrun/RNE from TX-only DMA */
            sFLASH_CS_HIGH();
            DMA_ClearFlag(DMA_FLAG_TC5 | DMA_FLAG_HT5 | DMA_FLAG_TE5, DMA);

            uint32_t current_addr      = flash_write_start_addr + flash_write_bytes_written;
            uint32_t bytes_remaining   = flash_write_total_bytes - flash_write_bytes_written;
            uint32_t bytes_to_page_end = FLASH_PAGE_SIZE - (current_addr % FLASH_PAGE_SIZE);
            uint16_t bytes_written_now = (uint16_t)((bytes_remaining < bytes_to_page_end)
                                                    ? bytes_remaining : bytes_to_page_end);

            flash_write_bytes_written += bytes_written_now;
            flash_write_state = FLASH_WRITE_WAITING_FOR_FLASH;
        } else if (DMA_GetFlagStatus(DMA_FLAG_TE5, DMA) == SET) {
            DMA_EnableChannel(DMA_CH5, DISABLE);
            while (SPI_I2S_GetStatus(sFLASH_SPI, SPI_I2S_BUSY_FLAG) == SET) {}
            SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_TX, DISABLE);
            (void)SPI_I2S_ReceiveData(sFLASH_SPI);
            sFLASH_CS_HIGH();
            DMA_ClearFlag(DMA_FLAG_TC5 | DMA_FLAG_HT5 | DMA_FLAG_TE5, DMA);
            flash_write_state = FLASH_WRITE_IDLE;
            return true;
        }
    }

    if (flash_write_state == FLASH_WRITE_WAITING_FOR_FLASH) {
        sFLASH_CS_LOW();
        sFLASH_SendByte(sFLASH_CMD_RDSR_1);
        uint8_t status = sFLASH_SendByte(sFLASH_DUMMY_BYTE);
        sFLASH_CS_HIGH();

        if ((status & sFLASH_WIP_FLAG) == 0) {
            if (flash_write_bytes_written >= flash_write_total_bytes) {
                flash_write_state = FLASH_WRITE_IDLE;
                return true;
            }

            uint32_t current_addr      = flash_write_start_addr + flash_write_bytes_written;
            uint32_t bytes_remaining   = flash_write_total_bytes - flash_write_bytes_written;
            uint32_t bytes_to_page_end = FLASH_PAGE_SIZE - (current_addr % FLASH_PAGE_SIZE);
            uint16_t bytes_this_write  = (uint16_t)((bytes_remaining < bytes_to_page_end)
                                                    ? bytes_remaining : bytes_to_page_end);

            sFLASH_WriteEnable();

            sFLASH_CS_LOW();
            sFLASH_SendByte(sFLASH_CMD_WRITE);
            sFLASH_SendByte((uint8_t)((current_addr >> 16) & 0xFFU));
            sFLASH_SendByte((uint8_t)((current_addr >> 8)  & 0xFFU));
            sFLASH_SendByte((uint8_t)(current_addr         & 0xFFU));

            SPI_I2S_EnableDma(sFLASH_SPI, SPI_I2S_DMA_TX, ENABLE);

            dma_start_transfer(DMA_CH5,
                               (uint32_t)&sFLASH_SPI->DAT,
                               (uint32_t)(flash_write_buffer_start + flash_write_bytes_written),
                               bytes_this_write,
                               DMA_DIR_PERIPH_DST,
                               DMA_PERIPH_INC_DISABLE,
                               DMA_MEM_INC_ENABLE,
                               DMA_PERIPH_DATA_SIZE_BYTE,
                               DMA_MemoryDataSize_Byte,
                               DMA_MODE_NORMAL,
                               DMA_PRIORITY_HIGH,
                               DMA_M2M_DISABLE);

            flash_write_state = FLASH_WRITE_DMA_IN_PROGRESS;
        }
    }

    return false;
}
