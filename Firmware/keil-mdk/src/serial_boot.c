#include "serial_boot.h"
#include "main.h"
#include "nv3029.h"
#include "spi_flash.h"
#include "settings.h"
#include "serial_rpc.h"
#include "voltage_monitor.h"
#include "button.h"
#include "iwdg.h"
#include "n32g031_usart.h"
#include "n32g031_gpio.h"
#include "n32g031_rcc.h"
#include <stdio.h>
#include <string.h>
#ifndef LP4086_CHRG_PIN
  #define LP4086_CHRG_PIN   GPIOB, GPIO_PIN_1
#endif

#define REG32(addr) (*(volatile uint32_t *)(addr))

/* Verified N32G031 hardware addresses (match n32_swd_bridge.h) */
#define SBOOT_FLASH_KEYR_ADDR   0x40022004UL
#define SBOOT_FLASH_STS_ADDR    0x4002200CUL
#define SBOOT_FLASH_CTRL_ADDR   0x40022010UL
#define SBOOT_IWDG_KEY_ADDR     0x40003000UL
#define SBOOT_GPIOA_BASE        0x40010800UL
#define SBOOT_AIRCR_ADDR        0xE000ED0CUL

#define SBOOT_COPIER_MAX_BYTES  512U

/* Protocol opcodes: [0xAA][0x55][cmd][...payload...][crc16_lo][crc16_hi] */
#define PKT_SYNC0               0xAAU
#define PKT_SYNC1               0x55U
#define CMD_HELLO               0x01U   /* 8 B payload: u32 size, u32 crc32           */
#define CMD_DATA                0x02U   /* 4 B hdr (u16 seq, u16 len) + <=512 B data  */
#define CMD_COMMIT              0x03U   /* 0 B payload: verify SPI CRC32 & flash MCU  */

#define RSP_OK                  'K'
#define RSP_RETRY               'R'
#define RSP_ERR                 'E'

static void sboot_feed_wdg(void)
{
    if (IWDG_IsEnabled()) {
        IWDG_Feed();
    }
}

static void sboot_reset_mcu(void)
{
    __asm volatile("dsb");
    REG32(SBOOT_AIRCR_ADDR) = 0x05FA0004UL;
    while (1) {}
}

/* ============================================================================
 * POSITION-INDEPENDENT SRAM COPIER (Copied into SRAM buffer[] before execution)
 *
 * Rules enforced by verify_sram_copier.py:
 *  - Zero function calls (no BL/BLX/BX, no libc, no division/modulo)
 *  - Zero internal Flash reads (only 0x08000000 destination base allowed)
 *  - Streams SPI Flash (PA8=CS, PA9=SCK, PA10=MISO, PA11=MOSI) -> 0x08000000
 *  - Ends with SYSRESETREQ (never returns)
 * ============================================================================ */
__attribute__((noinline, section(".text.sram_copier")))
static void sram_spi_to_flash_copier(uint32_t spi_addr, uint32_t img_len)
{
    __asm volatile("cpsid i");
    REG32(SBOOT_IWDG_KEY_ADDR) = 0x0000AAAAUL;

    /* 1. Unlock N32G031 FMC & Mass Erase internal 64 KB Flash */
    REG32(SBOOT_FLASH_KEYR_ADDR) = 0x45670123UL;
    REG32(SBOOT_FLASH_KEYR_ADDR) = 0xCDEF89ABUL;
    REG32(SBOOT_FLASH_STS_ADDR)  = 0x00000034UL;

    REG32(SBOOT_FLASH_CTRL_ADDR) = (1UL << 2);              /* MER */
    REG32(SBOOT_FLASH_CTRL_ADDR) = (1UL << 2) | (1UL << 6); /* MER | START */
    while ((REG32(SBOOT_FLASH_STS_ADDR) & 1UL) != 0UL) {
        REG32(SBOOT_IWDG_KEY_ADDR) = 0x0000AAAAUL;
    }
    REG32(SBOOT_FLASH_CTRL_ADDR) = 0UL;

    /* 2. Take PA8(CS), PA9(SCK), PA10(MISO), PA11(MOSI) into GPIO Mode-0 bit-bang */
    uint32_t pm = REG32(SBOOT_GPIOA_BASE + 0x00UL);
    REG32(SBOOT_GPIOA_BASE + 0x00UL) = (pm & ~0x00FF0000UL) | 0x00450000UL;
    REG32(SBOOT_GPIOA_BASE + 0x04UL) &= ~0x00000B00UL;
    uint32_t pu = REG32(SBOOT_GPIOA_BASE + 0x0CUL);
    REG32(SBOOT_GPIOA_BASE + 0x0CUL) = (pu & ~0x00300000UL) | 0x00100000UL;

    REG32(SBOOT_GPIOA_BASE + 0x18UL) = (1UL << 8);               /* CS HIGH  */
    REG32(SBOOT_GPIOA_BASE + 0x28UL) = (1UL << 9) | (1UL << 11); /* SCK/MOSI LOW */

    /* 3. Assert CS LOW and clock out 32-bit SPI Read header: [0x03][addr23:0] */
    REG32(SBOOT_GPIOA_BASE + 0x28UL) = (1UL << 8);
    uint32_t hdr = (0x03UL << 24) | (spi_addr & 0x00FFFFFFUL);
    for (uint32_t bit = 0UL; bit < 32UL; bit++) {
        if ((hdr & 0x80000000UL) != 0UL) {
            REG32(SBOOT_GPIOA_BASE + 0x18UL) = (1UL << 11);
        } else {
            REG32(SBOOT_GPIOA_BASE + 0x28UL) = (1UL << 11);
        }
        hdr <<= 1;
        REG32(SBOOT_GPIOA_BASE + 0x18UL) = (1UL << 9); /* SCK HIGH */
        REG32(SBOOT_GPIOA_BASE + 0x28UL) = (1UL << 9); /* SCK LOW  */
    }
    REG32(SBOOT_GPIOA_BASE + 0x28UL) = (1UL << 11); /* MOSI LOW during RX */

    /* 4. Stream SPI Flash words directly into internal Flash (0x08000000+) */
    REG32(SBOOT_FLASH_CTRL_ADDR) = (1UL << 0); /* PG */
    for (uint32_t off = 0UL; off < img_len; off += 4UL) {
        REG32(SBOOT_IWDG_KEY_ADDR) = 0x0000AAAAUL;

        uint32_t word = 0UL;
        for (uint32_t b = 0UL; b < 4UL; b++) {
            uint32_t rx = 0UL;
            for (uint32_t k = 0UL; k < 8UL; k++) {
                rx <<= 1;
                REG32(SBOOT_GPIOA_BASE + 0x18UL) = (1UL << 9); /* SCK HIGH */
                if ((REG32(SBOOT_GPIOA_BASE + 0x10UL) & (1UL << 10)) != 0UL) {
                    rx |= 1UL;
                }
                REG32(SBOOT_GPIOA_BASE + 0x28UL) = (1UL << 9); /* SCK LOW  */
            }
            word |= (rx << (b << 3));
        }

        if (word != 0xFFFFFFFFUL) {
            REG32(0x08000000UL + off) = word;
            while ((REG32(SBOOT_FLASH_STS_ADDR) & 1UL) != 0UL) {}
        }
    }

    /* 5. Deassert CS, lock FMC, and reboot into new firmware */
    REG32(SBOOT_GPIOA_BASE + 0x18UL) = (1UL << 8);
    REG32(SBOOT_FLASH_CTRL_ADDR)     = (1UL << 7); /* LOCK */
    __asm volatile("dsb");
    REG32(SBOOT_AIRCR_ADDR) = 0x05FA0004UL;        /* SYSRESETREQ */
    while (1) {}
}

/* --- Polled USART1 Helpers (PA13 RX / PA14 TX, AF4, zero DMA clash) --- */

static void sboot_uart_init(uint32_t baud)
{
    GPIO_InitType  gpio;
    USART_InitType usart;

    SerialRPC_ReleaseToSWD(); /* Stop SerialRPC DMA channels cleanly */

    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOA | RCC_APB2_PERIPH_AFIO |
                            RCC_APB2_PERIPH_USART1, ENABLE);

    GPIO_InitStruct(&gpio);
    gpio.Pin            = GPIO_PIN_13 | GPIO_PIN_14;
    gpio.GPIO_Mode      = GPIO_MODE_AF_PP;
    gpio.GPIO_Pull      = GPIO_PULL_UP;
    gpio.GPIO_Alternate = GPIO_AF4_USART1;
    GPIO_InitPeripheral(GPIOA, &gpio);

    USART_DeInit(USART1);
    USART_StructInit(&usart);
    usart.BaudRate            = baud;
    usart.WordLength          = USART_WL_8B;
    usart.StopBits            = USART_STPB_1;
    usart.Parity              = USART_PE_NO;
    usart.HardwareFlowControl = USART_HFCTRL_NONE;
    usart.Mode                = USART_MODE_RX | USART_MODE_TX;
    USART_Init(USART1, &usart);
    USART_Enable(USART1, ENABLE);
}

static void sboot_tx_byte(uint8_t b)
{
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXDE) == RESET) {}
    USART_SendData(USART1, b);
}

static void sboot_tx_flush(void)
{
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXC) == RESET) {}
}

static void sboot_send_err(char code)
{
    sboot_tx_byte(RSP_ERR);
    sboot_tx_byte((uint8_t)code);
    sboot_tx_flush();
}

static bool sboot_rx_byte(uint8_t *out, uint32_t timeout_ms)
{
    uint32_t t0 = Button_GetTicks();
    while ((Button_GetTicks() - t0) < timeout_ms) {
        sboot_feed_wdg();
        if (USART_GetFlagStatus(USART1, USART_FLAG_OREF) != RESET) {
            (void)USART_ReceiveData(USART1);
        }
        if (USART_GetFlagStatus(USART1, USART_FLAG_RXDNE) != RESET) {
            *out = (uint8_t)(USART_ReceiveData(USART1) & 0xFFU);
            return true;
        }
    }
    return false;
}

static bool sboot_rx_exact(uint8_t *dst, uint32_t len, uint32_t byte_timeout_ms)
{
    for (uint32_t i = 0UL; i < len; i++) {
        if (!sboot_rx_byte(&dst[i], byte_timeout_ms)) return false;
    }
    return true;
}

static uint16_t crc16_ccitt(const uint8_t *data, uint32_t len, uint16_t seed)
{
    uint16_t crc = seed;
    for (uint32_t i = 0UL; i < len; i++) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (uint8_t b = 0U; b < 8U; b++) {
            crc = (crc & 0x8000U) ? (uint16_t)((crc << 1) ^ 0x1021U) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, uint32_t len)
{
    for (uint32_t i = 0UL; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (uint8_t b = 0U; b < 8U; b++) {
            crc = (crc & 1UL) ? ((crc >> 1) ^ 0xEDB88320UL) : (crc >> 1);
        }
    }
    return crc;
}

/* --- LCD Status UI --- */

static void sboot_ui_header(uint32_t baud)
{
    char line[24];
    LCD_fill_screen(COLOR_BLACK);
    LCD_FillRect(0U, 0U, NV3029_WIDTH, 11U, COLOR_YELLOW);
    LCD_draw_string(12U, 2U, "SERIAL FLASH MODE", COLOR_BLACK, COLOR_YELLOW, 1U);
    snprintf(line, sizeof(line), "UART: %lu 8N1", (unsigned long)baud);
    LCD_draw_string(4U, 18U, line, COLOR_CYAN, COLOR_BLACK, 1U);
    LCD_draw_string(4U, 30U, "PA13=RX   PA14=TX", COLOR_DARKGREY, COLOR_BLACK, 1U);
    LCD_FillRect(4U, 96U, 120U, 12U, COLOR_DARKGREY);
    LCD_FillRect(5U, 97U, 118U, 10U, COLOR_BLACK);
}

static void sboot_ui_status(const char *msg, uint16_t color)
{
    LCD_FillRect(0U, 50U, NV3029_WIDTH, 24U, COLOR_BLACK);
    LCD_draw_string(4U, 52U, msg, color, COLOR_BLACK, 1U);
}

static void sboot_ui_progress(uint32_t done, uint32_t total)
{
    char line[24];
    uint32_t pct = (total > 0UL) ? ((done * 100UL) / total) : 0UL;
    if (pct > 100UL) pct = 100UL;
    uint8_t fill_w = (uint8_t)((pct * 118UL) / 100UL);
    LCD_FillRect(5U, 97U, fill_w, 10U, COLOR_GREEN);
    snprintf(line, sizeof(line), "%lu/%lu B (%lu%%)   ",
             (unsigned long)done, (unsigned long)total, (unsigned long)pct);
    LCD_draw_string(4U, 114U, line, COLOR_WHITE, COLOR_BLACK, 1U);
}

void SerialBoot_Run(uint32_t baud)
{
    /* 1. Safety checks before leaving normal operation */
    Settings_ApplyOutputsOff();
    VoltageMonitor_UpdateReadings();
    bool is_charging = (GPIO_ReadInputDataBit(LP4086_CHRG_PIN) == RESET);
    if (!is_charging && g_voltage_readings.batt_mv < SBOOT_MIN_BATT_MV) {
        LCD_fill_screen(COLOR_BLACK);
        LCD_draw_string(10U, 56U, "BATT TOO LOW", COLOR_RED, COLOR_BLACK, 1U);
        LCD_draw_string(10U, 72U, "NEED >= 3.40V", COLOR_YELLOW, COLOR_BLACK, 1U);
        Delay(1500);
        LCD_fill_screen(COLOR_BLACK);
        return;
    }

    sboot_ui_header(baud);
    sboot_ui_status("WAITING FOR HOST...", COLOR_WHITE);
    sboot_uart_init(baud);

    uint32_t total_size   = 0UL;
    uint32_t expected_crc = 0UL;
    uint16_t expected_seq = 0U;
    uint32_t rx_bytes     = 0UL;
    bool     started      = false;
    uint32_t last_act_ms  = Button_GetTicks();
    uint32_t last_cd_sec  = 99UL;

    uint8_t  pkt_buf[516]; /* 4-byte DATA header + up to 512 B payload */

    while (1) {
        sboot_feed_wdg();

        uint32_t elapsed = Button_GetTicks() - last_act_ms;
        if (elapsed >= SBOOT_TIMEOUT_MS) {
            sboot_ui_status("TIMEOUT -> REBOOT", COLOR_RED);
            Delay(600);
            sboot_reset_mcu();
        }

        /* Update 1-second timeout countdown while waiting for HELLO */
        if (!started) {
            uint32_t rem = (SBOOT_TIMEOUT_MS - elapsed) / 1000UL;
            if (rem != last_cd_sec) {
                char cd[24];
                last_cd_sec = rem;
                snprintf(cd, sizeof(cd), "AUTO-RESET IN %2lus ", (unsigned long)rem);
                LCD_draw_string(4U, 74U, cd, COLOR_YELLOW, COLOR_BLACK, 1U);
            }
        }

        uint8_t b = 0U;
        if (!sboot_rx_byte(&b, 50U)) continue;
        if (b != PKT_SYNC0) continue;
        if (!sboot_rx_byte(&b, 200U) || b != PKT_SYNC1) continue;

        uint8_t cmd = 0U;
        if (!sboot_rx_byte(&cmd, 200U)) continue;
        last_act_ms = Button_GetTicks();

        if (cmd == CMD_HELLO) {
            uint8_t tail[10]; /* 8 B payload + 2 B CRC16 */
            if (!sboot_rx_exact(tail, sizeof(tail), 300U)) {
                sboot_tx_byte(RSP_RETRY);
                continue;
            }
            uint16_t calc = crc16_ccitt(&cmd, 1U, 0xFFFFU);
            calc = crc16_ccitt(tail, 8U, calc);
            uint16_t rx_c = (uint16_t)tail[8] | ((uint16_t)tail[9] << 8);
            if (calc != rx_c) {
                sboot_tx_byte(RSP_RETRY);
                continue;
            }

            uint32_t sz = (uint32_t)tail[0] | ((uint32_t)tail[1] << 8) |
                          ((uint32_t)tail[2] << 16) | ((uint32_t)tail[3] << 24);
            uint32_t c32 = (uint32_t)tail[4] | ((uint32_t)tail[5] << 8) |
                           ((uint32_t)tail[6] << 16) | ((uint32_t)tail[7] << 24);

            if (sz < SBOOT_MIN_BIN_SIZE || sz > SBOOT_MAX_BIN_SIZE || (sz & 3UL) != 0UL) {
                sboot_ui_status("BAD SIZE (<15K/64K)", COLOR_RED);
                sboot_send_err('S');
                continue;
            }

            total_size   = sz;
            expected_crc = c32;
            expected_seq = 0U;
            rx_bytes     = 0UL;
            started      = true;
            LCD_FillRect(0U, 74U, NV3029_WIDTH, 10U, COLOR_BLACK);
            sboot_ui_status("STAGING TO SPI...", COLOR_CYAN);
            sboot_ui_progress(0UL, total_size);
            sboot_tx_byte(RSP_OK);
            sboot_tx_flush();

        } else if (cmd == CMD_DATA && started) {
            uint8_t hdr[4];
            if (!sboot_rx_exact(hdr, 4U, 300U)) {
                sboot_tx_byte(RSP_RETRY);
                continue;
            }
            uint16_t seq  = (uint16_t)hdr[0] | ((uint16_t)hdr[1] << 8);
            uint16_t dlen = (uint16_t)hdr[2] | ((uint16_t)hdr[3] << 8);
            if (dlen == 0U || dlen > 512U) {
                sboot_send_err('L');
                continue;
            }

            uint8_t crc_bytes[2];
            if (!sboot_rx_exact(pkt_buf, dlen, 400U) ||
                !sboot_rx_exact(crc_bytes, 2U, 200U)) {
                sboot_tx_byte(RSP_RETRY);
                continue;
            }

            uint16_t calc = crc16_ccitt(&cmd, 1U, 0xFFFFU);
            calc = crc16_ccitt(hdr, 4U, calc);
            calc = crc16_ccitt(pkt_buf, dlen, calc);
            uint16_t rx_c = (uint16_t)crc_bytes[0] | ((uint16_t)crc_bytes[1] << 8);
            if (calc != rx_c) {
                sboot_tx_byte(RSP_RETRY);
                continue;
            }

            /* Idempotent retry if host missed our previous 'K' */
            if (expected_seq > 0U && seq == (uint16_t)(expected_seq - 1U)) {
                sboot_tx_byte(RSP_OK);
                sboot_tx_flush();
                continue;
            }
            if (seq != expected_seq) {
                sboot_send_err('Q');
                continue;
            }

            uint32_t off = (uint32_t)seq * 512UL;
            if ((off + dlen) > total_size) {
                sboot_send_err('O');
                continue;
            }

            /* Erase 4 KB SPI sector on sector boundaries */
            if ((off & 0xFFFUL) == 0UL) {
                sFLASH_EraseSector(SBOOT_SPI_STAGE_ADDR + off);
            }
            sFLASH_WriteBuffer(pkt_buf, SBOOT_SPI_STAGE_ADDR + off, dlen);

            expected_seq++;
            rx_bytes = off + dlen;
            sboot_ui_progress(rx_bytes, total_size);
            sboot_tx_byte(RSP_OK);
            sboot_tx_flush();

        } else if (cmd == CMD_COMMIT && started) {
            uint8_t crc_bytes[2];
            if (!sboot_rx_exact(crc_bytes, 2U, 200U)) {
                sboot_tx_byte(RSP_RETRY);
                continue;
            }
            uint16_t calc = crc16_ccitt(&cmd, 1U, 0xFFFFU);
            uint16_t rx_c = (uint16_t)crc_bytes[0] | ((uint16_t)crc_bytes[1] << 8);
            if (calc != rx_c) {
                sboot_tx_byte(RSP_RETRY);
                continue;
            }

            if (rx_bytes != total_size) {
                sboot_ui_status("INCOMPLETE IMAGE!", COLOR_RED);
                sboot_send_err('I');
                continue;
            }

            /* Read back entire staged image from SPI Flash to verify CRC32 + vectors */
            sboot_ui_status("VERIFYING SPI CRC...", COLOR_YELLOW);
            uint32_t crc = 0xFFFFFFFFUL;
            uint32_t init_sp = 0UL, reset_vec = 0UL;

            for (uint32_t off = 0UL; off < total_size; off += 256UL) {
                sboot_feed_wdg();
                uint16_t chunk = (uint16_t)((total_size - off >= 256UL) ? 256UL : (total_size - off));
                sFLASH_ReadBuffer(pkt_buf, SBOOT_SPI_STAGE_ADDR + off, chunk);
                if (off == 0UL) {
                    memcpy(&init_sp,   &pkt_buf[0], 4U);
                    memcpy(&reset_vec, &pkt_buf[4], 4U);
                }
                crc = crc32_update(crc, pkt_buf, chunk);
            }
            crc ^= 0xFFFFFFFFUL;

            bool vec_ok = (init_sp >= 0x20000100UL && init_sp <= 0x20002000UL && (init_sp & 3UL) == 0UL) &&
                          (reset_vec >= 0x080000C0UL && reset_vec < (0x08000000UL + total_size) && (reset_vec & 1UL) == 1UL);

            if (crc != expected_crc) {
                sboot_ui_status("SPI CRC32 MISMATCH!", COLOR_RED);
                sboot_send_err('C');
                continue;
            }
            if (!vec_ok) {
                sboot_ui_status("INVALID VECTOR TBL!", COLOR_RED);
                sboot_send_err('V');
                continue;
            }

            /* All checks passed -> notify host, update LCD, copy stub to SRAM, jump */
            sboot_ui_status("FLASHING MCU... WAIT", COLOR_RED);
            sboot_tx_byte(RSP_OK);
            sboot_tx_flush();

            /* Copy position-independent copier into 4-byte-aligned ping-pong buffer[] */
            uintptr_t dst_addr = ((uintptr_t)buffer + 3UL) & ~3UL;
            const uint8_t *src = (const uint8_t *)((uintptr_t)sram_spi_to_flash_copier & ~1UL);
            memcpy((void *)dst_addr, src, SBOOT_COPIER_MAX_BYTES);

            __asm volatile("dsb");
            __asm volatile("isb");

            typedef void (*copier_fn_t)(uint32_t, uint32_t);
            copier_fn_t run_in_sram = (copier_fn_t)(dst_addr | 1UL); /* Thumb bit = 1 */
            run_in_sram(SBOOT_SPI_STAGE_ADDR, total_size);
        }
    }
}
