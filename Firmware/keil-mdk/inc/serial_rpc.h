/**
 * @file serial_rpc.h
 * @brief DMA-backed USART1 (PA13 RX / PA14 TX) auto-scrolling terminal & '!' RPC engine
 *
 * Pin mapping (N32G031 AF4):
 *   PA13 = USART1_RX (shared with SWDIO / USB-C CC1)
 *   PA14 = USART1_TX (shared with SWCLK / USB-C CC2)
 *
 * DMA isolation:
 *   DMA_CH1 = USART1_RX (circular buffer, VERY_HIGH priority)
 *   DMA_CH2 = USART1_TX (normal buffer, MEDIUM priority)
 *   DMA_CH3/4/5 remain exclusively owned by SPI1 LCD & SPI2 Flash.
 */

#ifndef __SERIAL_RPC_H__
#define __SERIAL_RPC_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 0 = Always boot/wake in SWD mode; 5-second PA7 hold toggles UART <-> SWD.
 * 1 = Auto-enter UART after boot/wake guard (only if PA13 idles HIGH), with SWD noise auto-eject. */
#define SERIAL_RPC_AUTO_START       0

/* Require PA13 (RX) to idle HIGH before auto-starting USART1 (prevents 5.1k CC1 break-noise lockouts) */
#define SERIAL_RPC_REQUIRE_RX_HIGH  1

/* Set to 1 to use hardware vertical scroll (0x33/0x37); 0 uses universal 21x20 text redraw */
#define SERIAL_RPC_USE_HW_SCROLL    0

/* Terminal geometry for 128x160 display with 5x8 font (6x8 cells) */
#define TERM_COLS                   21U
#define TERM_ROWS                   20U

/* DMA & line buffer sizes */
#define SERIAL_RX_DMA_SIZE          128U
#define SERIAL_TX_DMA_SIZE          128U
#define SERIAL_LINE_MAX             80U

bool SerialRPC_ServiceAuto2Wire(uint32_t baudrate, uint32_t swd_hold_ms, bool enable);

typedef enum {
    SRPC_WIRE_OFF = 0,
    SRPC_WIRE_2WIRE,
    SRPC_WIRE_1W_PA13,
    SRPC_WIRE_1W_PA14
} SerialWireMode_t;

typedef enum {
    SRPC_MODE_TERM    = 0U, /* Terminal / raw graphics own LCD             */
    SRPC_MODE_MAIN    = 1U, /* Live telemetry dashboard while UART active  */
    SRPC_MODE_GALLERY = 2U  /* SPI Flash Gallery mode while UART active    */
} SerialRpcScreenMode_t;

bool     SerialRPC_OnModeCommand(SerialRpcScreenMode_t mode);
bool     SerialRPC_IsMainScreenMode(void);
uint32_t SerialRPC_TakePendingBootBaud(void);


void             SerialRPC_InitOneWire(uint32_t baudrate, bool use_pa14);
bool             SerialRPC_ServiceOneWire(uint32_t baudrate, bool enable);
SerialWireMode_t SerialRPC_GetWireMode(void);

void SerialRPC_Init(uint32_t baudrate);
bool SerialRPC_ServiceBootGuard(uint32_t baudrate, uint32_t swd_hold_ms);
void SerialRPC_ReleaseToSWD(void);
void SerialRPC_Suspend(void);
void SerialRPC_Resume(void);
void SerialRPC_OnWakeFromSleep(void);
bool SerialRPC_ToggleMode(uint32_t baudrate);
bool SerialRPC_IsActive(void);

bool SerialRPC_Poll(void);
void SerialRPC_SendString(const char *str);
void SerialRPC_WaitTxDone(void);

void SerialRPC_TermClear(uint16_t bg_color);
void SerialRPC_TermSetColors(uint16_t fg_color, uint16_t bg_color);
void SerialRPC_TermPrintLine(const char *line);

/* Weak hook overridden in mosfet_pwm.c to handle `!PWM ch freq duty` */
bool SerialRPC_OnPwmCommand(uint8_t ch, uint32_t freq_hz, uint8_t duty_pct);

#ifdef __cplusplus
}
#endif

#endif /* __SERIAL_RPC_H__ */
