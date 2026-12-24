/**
 * @file serial_rpc.c
 * @brief DMA-backed USART1 (2-wire + auto-detect 1-wire CC1/CC2) terminal & '!' RPC handler
 */

#include "serial_rpc.h"
#include "dma.h"
#include "nv3029.h"
#include "pwm.h"
#include "button.h"
#include "sleep_wake.h"
#include "voltage_monitor.h"
#include "n32g031.h"
#include "n32g031_rcc.h"
#include "n32g031_gpio.h"
#include "n32g031_usart.h"
#include "n32g031_dma.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "main.h"
#include "serial_boot.h"

#ifndef GPIO_AF4_USART1
  #define GPIO_AF4_USART1       ((uint8_t)0x04U)
#endif

#if defined(USART_DMAREQ_RX)
  #define SRPC_DMA_REQ_RX       USART_DMAREQ_RX
  #define SRPC_DMA_REQ_TX       USART_DMAREQ_TX
#elif defined(USART_DMA_REQ_RX)
  #define SRPC_DMA_REQ_RX       USART_DMA_REQ_RX
  #define SRPC_DMA_REQ_TX       USART_DMA_REQ_TX
#else
  #define SRPC_DMA_REQ_RX       ((uint16_t)0x0040U)
  #define SRPC_DMA_REQ_TX       ((uint16_t)0x0080U)
#endif

#if defined(USART_FLAG_TXC)
  #define SRPC_FLAG_TXC         USART_FLAG_TXC
#else
  #define SRPC_FLAG_TXC         ((uint16_t)0x0040U)
#endif

#if defined(CoreDebug)
  #define SRPC_DEBUG_ATTACHED() ((CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk) != 0UL)
#else
  #define SRPC_DEBUG_ATTACHED() (((*(volatile uint32_t *)0xE000EDF0UL) & 0x00000001UL) != 0UL)
#endif

#define SRPC_USART              USART1
#define SRPC_DMA_RX_CH          DMA_CH1
#define SRPC_DMA_TX_CH          DMA_CH2
#define SRPC_CTRL1_RXEN         ((uint16_t)0x0004U)
#define SRPC_CTRL1_TXEN         ((uint16_t)0x0008U)
#define SRPC_CTRL3_HDSEL        ((uint16_t)0x0008U)

/* DMA & state tracking */
static uint8_t          s_rx_dma_buf[SERIAL_RX_DMA_SIZE];
static uint8_t          s_tx_dma_buf[SERIAL_TX_DMA_SIZE];
static char             s_line_buf[SERIAL_LINE_MAX];
static uint16_t         s_rx_read_pos             = 0U;
static uint8_t          s_line_len                = 0U;
static uint8_t          s_garbage_cnt             = 0U;
static uint32_t         s_baudrate                = 115200UL;
static uint32_t         s_boot_tick_ms            = 0U;
static bool             s_tx_busy                 = false;
static bool             s_usart_active            = false;
static bool             s_was_active_before_sleep = false;
static bool             s_swd_locked              = false;
static bool             s_boot_started            = false;

/* One-wire CC auto-detect state */
static SerialWireMode_t s_wire_mode               = SRPC_WIRE_OFF;
static uint8_t          s_ow_cand_pin             = 0U; /* 13 or 14 */
static uint32_t         s_ow_cand_since_ms        = 0U;
static uint32_t         s_ow_low_since_ms         = 0U;

/* Auto-scrolling 21x20 terminal ring buffer */
static char             s_term_lines[TERM_ROWS][TERM_COLS + 1U];
static uint16_t         s_term_fg_row[TERM_ROWS];
static uint8_t          s_term_head               = 0U;
static uint8_t          s_term_count              = 0U;
static uint16_t         s_term_fg                 = COLOR_GREEN;
static uint16_t         s_term_bg                 = COLOR_BLACK;

static bool     s_main_screen_mode  = false;
static uint32_t s_pending_boot_baud = 0UL;

__attribute__((weak))
bool SerialRPC_OnModeCommand(SerialRpcScreenMode_t mode)
{
    (void)mode;
    return false;
}

bool SerialRPC_IsMainScreenMode(void)
{
    return s_usart_active && s_main_screen_mode;
}

uint32_t SerialRPC_TakePendingBootBaud(void)
{
    uint32_t baud = s_pending_boot_baud;
    s_pending_boot_baud = 0UL;
    return baud;
}

__attribute__((weak))
bool SerialRPC_OnPwmCommand(uint8_t ch, uint32_t freq_hz, uint8_t duty_pct)
{
    (void)ch; (void)freq_hz; (void)duty_pct;
    return false;
}

/* ============================================================================
 *  LOW-LEVEL PIN HELPERS & CYCLE-ACCURATE BIT-BANG TX (FOR PA13 1-WIRE)
 * ============================================================================ */

static void srpc_cfg_pin(uint16_t pin, uint32_t mode, uint32_t pull, uint8_t af)
{
    GPIO_InitType g;
    GPIO_InitStruct(&g);
    g.Pin            = pin;
    g.GPIO_Mode      = mode;
    g.GPIO_Pull      = pull;
    g.GPIO_Speed     = GPIO_SPEED_HIGH;
    g.GPIO_Alternate = af;
    GPIO_InitPeripheral(GPIOA, &g);
}

static void srpc_delay_4cyc(uint32_t iters)
{
    if (iters == 0UL) return;
    __asm volatile(
        "1: subs %0, #1 \n"
        "   bne  1b     \n"
        : "+r"(iters)
        :
        : "cc"
    );
}

static void srpc_pa13_bitbang_tx(const uint8_t *buf, size_t len)
{
    uint32_t bit_cyc   = SystemCoreClock / ((s_baudrate > 0UL) ? s_baudrate : 115200UL);
    uint32_t bit_iters = (bit_cyc > 24UL) ? ((bit_cyc - 24UL) / 4UL) : 1UL;

    /* Pause USART1 RX so we don't capture our own bits */
    SRPC_USART->CTRL1 &= (uint16_t)~SRPC_CTRL1_RXEN;

    /* Drive PA13 push-pull HIGH for 1 idle bit time */
    GPIO_SetBits(GPIOA, GPIO_PIN_13);
    srpc_cfg_pin(GPIO_PIN_13, GPIO_MODE_OUTPUT_PP, GPIO_NO_PULL, 0U);
    srpc_delay_4cyc(bit_iters);

    for (size_t i = 0U; i < len; i++) {
        uint8_t b = buf[i];
        __disable_irq();

        /* Start bit (LOW) */
        GPIO_ResetBits(GPIOA, GPIO_PIN_13);
        srpc_delay_4cyc(bit_iters);

        /* 8 data bits LSB-first */
        for (uint8_t bit = 0U; bit < 8U; bit++) {
            if ((b & (1U << bit)) != 0U) {
                GPIO_SetBits(GPIOA, GPIO_PIN_13);
            } else {
                GPIO_ResetBits(GPIOA, GPIO_PIN_13);
            }
            srpc_delay_4cyc(bit_iters);
        }

        /* Stop bit (HIGH) */
        GPIO_SetBits(GPIOA, GPIO_PIN_13);
        __enable_irq();
        srpc_delay_4cyc(bit_iters);
    }

    /* Release PA13 immediately back to AF4 USART1_RX (Hi-Z open-drain input) */
    srpc_cfg_pin(GPIO_PIN_13, GPIO_MODE_AF_OD, GPIO_NO_PULL, GPIO_AF4_USART1);
    (void)SRPC_USART->STS;
    (void)SRPC_USART->DAT;
    SRPC_USART->CTRL1 |= SRPC_CTRL1_RXEN;
}

static void srpc_pa14_halfduplex_finish_rx(void)
{
    /* Switch PA14 back to Hi-Z AF_OD input and re-enable RX */
    SRPC_USART->CTRL1 &= (uint16_t)~SRPC_CTRL1_TXEN;
    srpc_cfg_pin(GPIO_PIN_14, GPIO_MODE_AF_OD, GPIO_NO_PULL, GPIO_AF4_USART1);
    (void)SRPC_USART->STS;
    (void)SRPC_USART->DAT;
    SRPC_USART->CTRL1 |= SRPC_CTRL1_RXEN;
}

/* ============================================================================
 *  DMA-BACKED USART1 LOW-LEVEL TX / RX & LIFECYCLE
 * ============================================================================ */

void SerialRPC_WaitTxDone(void)
{
    if (!s_usart_active || !s_tx_busy)
    {
        return;
    }

    dma_wait_complete(SRPC_DMA_TX_CH, 100U);
    DMA_EnableChannel(SRPC_DMA_TX_CH, DISABLE);
    DMA_ClearFlag(DMA_FLAG_TC2 | DMA_FLAG_HT2 | DMA_FLAG_TE2, DMA);

    uint32_t timeout = 50000UL;
    while ((USART_GetFlagStatus(SRPC_USART, SRPC_FLAG_TXC) == RESET) && --timeout) {}
    s_tx_busy = false;

    if (s_wire_mode == SRPC_WIRE_1W_PA14)
    {
        srpc_pa14_halfduplex_finish_rx();
    }
}

void SerialRPC_SendString(const char *str)
{
    if (!s_usart_active || str == NULL)
    {
        return;
    }

    size_t len = strlen(str);
    if (len == 0U)
    {
        return;
    }
    if (len > SERIAL_TX_DMA_SIZE)
    {
        len = SERIAL_TX_DMA_SIZE;
    }

    if (s_wire_mode == SRPC_WIRE_1W_PA13)
    {
        srpc_pa13_bitbang_tx((const uint8_t *)str, len);
        return;
    }

    SerialRPC_WaitTxDone();

    if (s_wire_mode == SRPC_WIRE_1W_PA14)
    {
        /* Turn bus around: disable RX, drive PA14 push-pull, enable TX */
        SRPC_USART->CTRL1 &= (uint16_t)~SRPC_CTRL1_RXEN;
        srpc_cfg_pin(GPIO_PIN_14, GPIO_MODE_AF_PP, GPIO_NO_PULL, GPIO_AF4_USART1);
        SRPC_USART->CTRL1 |= SRPC_CTRL1_TXEN;
    }

    memcpy(s_tx_dma_buf, str, len);
    USART_ClrFlag(SRPC_USART, SRPC_FLAG_TXC);
    DMA_ClearFlag(DMA_FLAG_TC2 | DMA_FLAG_HT2 | DMA_FLAG_TE2, DMA);

    dma_reload_and_start(SRPC_DMA_TX_CH, (uint32_t)s_tx_dma_buf, (uint16_t)len);
    s_tx_busy = true;

    /* For 1-wire PA14, turn the line back to RX immediately so we never miss the host's next packet */
    if (s_wire_mode == SRPC_WIRE_1W_PA14)
    {
        SerialRPC_WaitTxDone();
    }
}

static void srpc_start_usart_dma(uint32_t baudrate, SerialWireMode_t mode)
{
    USART_InitType usart_init;
    s_main_screen_mode  = false;
    s_pending_boot_baud = 0UL;

    if (baudrate == 0UL)
    {
        baudrate = 115200UL;
    }
    s_baudrate = baudrate;

    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOA | RCC_APB2_PERIPH_AFIO |
                            RCC_APB2_PERIPH_USART1, ENABLE);
    RCC_EnableAHBPeriphClk(RCC_AHB_PERIPH_DMA, ENABLE);

    USART_DeInit(SRPC_USART);
    USART_StructInit(&usart_init);
    usart_init.BaudRate            = baudrate;
    usart_init.WordLength          = USART_WL_8B;
    usart_init.StopBits            = USART_STPB_1;
    usart_init.Parity              = USART_PE_NO;
    usart_init.HardwareFlowControl = USART_HFCTRL_NONE;

    if (mode == SRPC_WIRE_1W_PA14)
    {
        /* Hardware single-wire half-duplex on PA14 (idle Hi-Z RX; PA13 stays untouched) */
        srpc_cfg_pin(GPIO_PIN_14, GPIO_MODE_AF_OD, GPIO_NO_PULL, GPIO_AF4_USART1);
        usart_init.Mode = USART_MODE_RX;
        USART_Init(SRPC_USART, &usart_init);
        SRPC_USART->CTRL3 |= SRPC_CTRL3_HDSEL;
    }
    else if (mode == SRPC_WIRE_1W_PA13)
    {
        /* Hardware RX on PA13 (AF4); bit-bang TX on PA13 when replying (PA14 untouched) */
        srpc_cfg_pin(GPIO_PIN_13, GPIO_MODE_AF_OD, GPIO_NO_PULL, GPIO_AF4_USART1);
        usart_init.Mode = USART_MODE_RX;
        USART_Init(SRPC_USART, &usart_init);
        SRPC_USART->CTRL3 &= (uint16_t)~SRPC_CTRL3_HDSEL;
    }
    else
    {
        /* Standard 2-wire UART: PA14 = TX, PA13 = RX */
        srpc_cfg_pin(GPIO_PIN_14, GPIO_MODE_AF_PP, GPIO_PULL_UP, GPIO_AF4_USART1);
        srpc_cfg_pin(GPIO_PIN_13, GPIO_MODE_AF_PP, GPIO_PULL_UP, GPIO_AF4_USART1);
        usart_init.Mode = USART_MODE_RX | USART_MODE_TX;
        USART_Init(SRPC_USART, &usart_init);
        SRPC_USART->CTRL3 &= (uint16_t)~SRPC_CTRL3_HDSEL;
    }

    DMA_RequestRemap(DMA_REMAP_USART1_RX, DMA, SRPC_DMA_RX_CH, ENABLE);
    dma_prepare_transfer(SRPC_DMA_RX_CH,
                         (uint32_t)&SRPC_USART->DAT,
                         (uint32_t)s_rx_dma_buf,
                         SERIAL_RX_DMA_SIZE,
                         DMA_DIR_PERIPH_SRC,
                         DMA_PERIPH_INC_DISABLE,
                         DMA_MEM_INC_ENABLE,
                         DMA_PERIPH_DATA_SIZE_BYTE,
                         DMA_MemoryDataSize_Byte,
                         DMA_MODE_CIRCULAR,
                         DMA_PRIORITY_VERY_HIGH,
                         DMA_M2M_DISABLE);

    DMA_RequestRemap(DMA_REMAP_USART1_TX, DMA, SRPC_DMA_TX_CH, ENABLE);
    dma_prepare_transfer(SRPC_DMA_TX_CH,
                         (uint32_t)&SRPC_USART->DAT,
                         (uint32_t)s_tx_dma_buf,
                         1U,
                         DMA_DIR_PERIPH_DST,
                         DMA_PERIPH_INC_DISABLE,
                         DMA_MEM_INC_ENABLE,
                         DMA_PERIPH_DATA_SIZE_BYTE,
                         DMA_MemoryDataSize_Byte,
                         DMA_MODE_NORMAL,
                         DMA_PRIORITY_MEDIUM,
                         DMA_M2M_DISABLE);

    s_rx_read_pos     = 0U;
    s_line_len        = 0U;
    s_garbage_cnt     = 0U;
    s_tx_busy         = false;
    s_ow_low_since_ms = 0U;

    USART_EnableDMA(SRPC_USART, SRPC_DMA_REQ_RX | SRPC_DMA_REQ_TX, ENABLE);
    DMA_EnableChannel(SRPC_DMA_RX_CH, ENABLE);
    USART_Enable(SRPC_USART, ENABLE);

    s_wire_mode    = mode;
    s_usart_active = true;
    s_swd_locked   = false;
}

void SerialRPC_Init(uint32_t baudrate)
{
    srpc_start_usart_dma(baudrate, SRPC_WIRE_2WIRE);
    SerialRPC_SendString("OK READY\r\n");
}

void SerialRPC_InitOneWire(uint32_t baudrate, bool use_pa14)
{
    srpc_start_usart_dma(baudrate, use_pa14 ? SRPC_WIRE_1W_PA14 : SRPC_WIRE_1W_PA13);
    SerialRPC_SendString(use_pa14 ? "OK 1W PA14\r\n" : "OK 1W PA13\r\n");
}

SerialWireMode_t SerialRPC_GetWireMode(void)
{
    return s_wire_mode;
}

void SerialRPC_Suspend(void)
{
    s_was_active_before_sleep = s_usart_active;
    if (!s_usart_active)
    {
        return;
    }

    SerialRPC_WaitTxDone();
    USART_EnableDMA(SRPC_USART, SRPC_DMA_REQ_RX | SRPC_DMA_REQ_TX, DISABLE);
    DMA_EnableChannel(SRPC_DMA_RX_CH, DISABLE);
    DMA_EnableChannel(SRPC_DMA_TX_CH, DISABLE);
    USART_Enable(SRPC_USART, DISABLE);
    USART_DeInit(SRPC_USART);
    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_USART1, DISABLE);
    s_usart_active = false;
    s_wire_mode    = SRPC_WIRE_OFF;
}

void SerialRPC_Resume(void)
{
    if (s_was_active_before_sleep && !s_swd_locked)
    {
        s_was_active_before_sleep = false;
        SerialRPC_Init(s_baudrate);
    }
}

void SerialRPC_OnWakeFromSleep(void)
{
    s_was_active_before_sleep = false;
    s_boot_started            = false;
    s_garbage_cnt             = 0U;
    s_ow_cand_pin             = 0U;
    s_ow_low_since_ms         = 0U;
}

static void srpc_release_internal(bool lock_swd)
{
s_main_screen_mode  = false;
s_pending_boot_baud = 0UL;

    if (s_usart_active)
    {
        SerialRPC_WaitTxDone();
        USART_EnableDMA(SRPC_USART, SRPC_DMA_REQ_RX | SRPC_DMA_REQ_TX, DISABLE);
        DMA_EnableChannel(SRPC_DMA_RX_CH, DISABLE);
        DMA_EnableChannel(SRPC_DMA_TX_CH, DISABLE);
        USART_Enable(SRPC_USART, DISABLE);
        USART_DeInit(SRPC_USART);
        RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_USART1, DISABLE);
        s_usart_active = false;
    }

    /* Restore PA13 (SWDIO) and PA14 (SWCLK) to AF0 SWD */
    srpc_cfg_pin(GPIO_PIN_13, GPIO_MODE_AF_PP, GPIO_PULL_UP,   0U);
    srpc_cfg_pin(GPIO_PIN_14, GPIO_MODE_AF_PP, GPIO_PULL_DOWN, 0U);

    s_wire_mode       = SRPC_WIRE_OFF;
    s_ow_cand_pin     = 0U;
    s_ow_low_since_ms = 0U;
    s_swd_locked      = lock_swd;
}

void SerialRPC_ReleaseToSWD(void)
{
    srpc_release_internal(true);
}

bool SerialRPC_ToggleMode(uint32_t baudrate)
{
    if (s_usart_active)
    {
        SerialRPC_ReleaseToSWD();
        return false;
    }

    s_swd_locked  = false;
    s_garbage_cnt = 0U;
    SerialRPC_Init(baudrate);
    return true;
}

bool SerialRPC_IsActive(void)
{
    return s_usart_active;
}

bool SerialRPC_ServiceBootGuard(uint32_t baudrate, uint32_t swd_hold_ms)
{
    if (s_usart_active)
    {
        return true;
    }

#if !SERIAL_RPC_AUTO_START
    (void)baudrate;
    (void)swd_hold_ms;
    return false;
#else
    if (s_swd_locked)
    {
        return false;
    }

    if (!s_boot_started)
    {
        s_boot_tick_ms = Button_GetTicks();
        s_boot_started = true;
    }

    if (SRPC_DEBUG_ATTACHED() || Button_IsPressed())
    {
        s_boot_tick_ms = Button_GetTicks();
        return false;
    }

#if SERIAL_RPC_REQUIRE_RX_HIGH
    if (GPIO_ReadInputDataBit(GPIOA, GPIO_PIN_13) == RESET)
    {
        s_boot_tick_ms = Button_GetTicks();
        return false;
    }
#endif

    if ((Button_GetTicks() - s_boot_tick_ms) >= swd_hold_ms)
    {
        s_garbage_cnt = 0U;
        SerialRPC_Init(baudrate);
        return true;
    }

    return false;
#endif
}

/* Definition in src/serial_rpc.c (right below SerialRPC_ServiceBootGuard) */
bool SerialRPC_ServiceAuto2Wire(uint32_t baudrate, uint32_t swd_hold_ms, bool enable)
{
    if (s_usart_active) return true;
    if (!enable || s_swd_locked) return false;

    if (!s_boot_started) {
        s_boot_tick_ms = Button_GetTicks();
        s_boot_started = true;
    }
    if (SRPC_DEBUG_ATTACHED() || Button_IsPressed() ||
        GPIO_ReadInputDataBit(GPIOA, GPIO_PIN_13) == RESET) {
        s_boot_tick_ms = Button_GetTicks();
        return false;
    }
    if ((Button_GetTicks() - s_boot_tick_ms) >= swd_hold_ms) {
        s_garbage_cnt = 0U;
        SerialRPC_Init(baudrate);
        return true;
    }
    return false;
}


bool SerialRPC_ServiceOneWire(uint32_t baudrate, bool enable)
{
    if (!enable)
    {
        if (s_wire_mode == SRPC_WIRE_1W_PA13 || s_wire_mode == SRPC_WIRE_1W_PA14)
        {
            srpc_release_internal(false);
        }
        s_ow_cand_pin = 0U;
        return s_usart_active;
    }

    /* Debugger always takes priority over 1-wire serial */
    if (SRPC_DEBUG_ATTACHED())
    {
        if (s_swd_locked) return false;
        if (s_usart_active) srpc_release_internal(true);
        return false;
    }

    /* Already running (either 1-wire or manual 2-wire) */
    if (s_usart_active)
    {
        if (s_wire_mode == SRPC_WIRE_1W_PA13 || s_wire_mode == SRPC_WIRE_1W_PA14)
        {
            /* Monitor active CC pin: if pulled LOW continuously for >600 ms, cable was unplugged */
            uint16_t pin = (s_wire_mode == SRPC_WIRE_1W_PA14) ? GPIO_PIN_14 : GPIO_PIN_13;
            if (GPIO_ReadInputDataBit(GPIOA, pin) == RESET)
            {
                if (s_ow_low_since_ms == 0U)
                {
                    s_ow_low_since_ms = Button_GetTicks();
                }
                else if ((Button_GetTicks() - s_ow_low_since_ms) >= 600U)
                {
                    srpc_release_internal(false); /* Back to scanning + AF0 SWD */
                    return false;
                }
            }
            else
            {
                s_ow_low_since_ms = 0U;
            }
        }
        return true;
    }

    /* Wait 3 s after boot before auto-claiming a CC pin */
    if (!s_boot_started)
    {
        s_boot_tick_ms = Button_GetTicks();
        s_boot_started = true;
    }
    if ((Button_GetTicks() - s_boot_tick_ms) < 3000U)
    {
        return false;
    }

    /* Passively read live CC1 (PA13) & CC2 (PA14) levels while pins remain in AF0 SWD.
     * Both CC lines have 5.1k pulldowns, so a 1-wire host MCU drives EXCLUSIVELY ONE pin HIGH. */
    bool pa13_hi = (GPIO_ReadInputDataBit(GPIOA, GPIO_PIN_13) == SET);
    bool pa14_hi = (GPIO_ReadInputDataBit(GPIOA, GPIO_PIN_14) == SET);

    if (pa13_hi ^ pa14_hi)
    {
        uint8_t cand = pa14_hi ? 14U : 13U;
        if (s_ow_cand_pin != cand)
        {
            s_ow_cand_pin      = cand;
            s_ow_cand_since_ms = Button_GetTicks();
        }
        else if ((Button_GetTicks() - s_ow_cand_since_ms) >= 150U)
        {
            SerialRPC_InitOneWire(baudrate, (cand == 14U));
            return true;
        }
    }
    else
    {
        /* Both LOW (unplugged) or both HIGH (2-wire SWD bridge) -> keep AF0 SWD */
        s_ow_cand_pin = 0U;
    }

    return false;
}

/* ============================================================================
 *  21x20 AUTO-SCROLLING TERMINAL
 * ============================================================================ */

static void term_draw_row(uint8_t screen_row, uint8_t buf_idx)
{
    char padded[TERM_COLS + 1U];
    size_t len = strlen(s_term_lines[buf_idx]);
    if (len > TERM_COLS) len = TERM_COLS;
    memcpy(padded, s_term_lines[buf_idx], len);
    memset(padded + len, ' ', TERM_COLS - len);
    padded[TERM_COLS] = '\0';

    LCD_draw_string(0U, (uint16_t)screen_row * 8U, padded, s_term_fg_row[buf_idx], s_term_bg, 1U);
}

#if SERIAL_RPC_USE_HW_SCROLL
static void term_set_hw_scroll(uint16_t y_offset)
{
    uint8_t vscrdef[6]  = { 0x00, 0x00, 0x00, NV3029_HEIGHT, 0x00, 0x00 };
    uint8_t vscrsadd[2] = { (uint8_t)(y_offset >> 8), (uint8_t)(y_offset & 0xFFU) };

    spi1_config(false);
    LCD_cs_low();
    LCD_SendCommand_DMA(LCD_CMD_VSCRDEF);
    LCD_SendData_DMA(vscrdef, 6U);
    LCD_SendCommand_DMA(LCD_CMD_VSCRSADD);
    LCD_SendData_DMA(vscrsadd, 2U);
    LCD_cs_high();
}
#endif

void SerialRPC_TermClear(uint16_t bg_color)
{
if (s_main_screen_mode) {
    s_main_screen_mode = false;
}
SerialRPC_OnModeCommand(SRPC_MODE_TERM);

    s_term_bg    = bg_color;
    s_term_head  = 0U;
    s_term_count = 0U;
    memset(s_term_lines, 0, sizeof(s_term_lines));

#if SERIAL_RPC_USE_HW_SCROLL
    term_set_hw_scroll(0U);
#endif
    LCD_fill_screen(bg_color);
}

void SerialRPC_TermSetColors(uint16_t fg_color, uint16_t bg_color)
{
    s_term_fg = fg_color;
    s_term_bg = bg_color;
}

static void term_append_chunk(const char *text, size_t len)
{
    uint8_t slot;
    if (len > TERM_COLS) len = TERM_COLS;

    if (s_term_count < TERM_ROWS)
    {
        slot = (uint8_t)((s_term_head + s_term_count) % TERM_ROWS);
        memcpy(s_term_lines[slot], text, len);
        s_term_lines[slot][len] = '\0';
        s_term_fg_row[slot]     = s_term_fg;
        term_draw_row(s_term_count, slot);
        s_term_count++;
    }
    else
    {
        slot        = s_term_head;
        s_term_head = (uint8_t)((s_term_head + 1U) % TERM_ROWS);
        memcpy(s_term_lines[slot], text, len);
        s_term_lines[slot][len] = '\0';
        s_term_fg_row[slot]     = s_term_fg;

#if SERIAL_RPC_USE_HW_SCROLL
        term_draw_row(slot, slot);
        term_set_hw_scroll((uint16_t)s_term_head * 8U);
#else
        for (uint8_t r = 0U; r < TERM_ROWS; r++)
        {
            uint8_t idx = (uint8_t)((s_term_head + r) % TERM_ROWS);
            term_draw_row(r, idx);
        }
#endif
    }
}

void SerialRPC_TermPrintLine(const char *line)
{
if (s_main_screen_mode) {
    s_main_screen_mode = false;
}
SerialRPC_OnModeCommand(SRPC_MODE_TERM);

    if (line == NULL) return;
    size_t len = strlen(line);
    if (len == 0U) { term_append_chunk("", 0U); return; }

    size_t pos = 0U;
    while (pos < len)
    {
        size_t chunk = len - pos;
        if (chunk > TERM_COLS) chunk = TERM_COLS;
        term_append_chunk(line + pos, chunk);
        pos += chunk;
    }
}

/* ============================================================================
 *  '!' RPC COMMAND PARSER
 * ============================================================================ */

static const char *skip_spaces(const char *p)
{
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static bool parse_u32(const char **pp, uint32_t *out, int base)
{
    const char *p = skip_spaces(*pp);
    char *end     = NULL;
    if (*p == '\0') return false;
    unsigned long val = strtoul(p, &end, base);
    if (end == p) return false;
    *out = (uint32_t)val;
    *pp  = end;
    return true;
}

static void handle_rpc_line(const char *cmd_line)
{
    const char *p = skip_spaces(cmd_line + 1);
    char verb[12];
    size_t vlen = 0U;

    while (*p != '\0' && *p != ' ' && *p != '\t' && vlen < (sizeof(verb) - 1U))
    {
        char c = *p++;
        if (c >= 'a' && c <= 'z') c = (char)(c - ('a' - 'A'));
        verb[vlen++] = c;
    }
    verb[vlen] = '\0';

    if (strcmp(verb, "PING") == 0) {
        SerialRPC_SendString("OK PONG\r\n");
    } else if (strcmp(verb, "CLR") == 0) {
        uint32_t col = COLOR_BLACK;
        (void)parse_u32(&p, &col, 16);
        SerialRPC_TermClear((uint16_t)col);
        SerialRPC_SendString("OK\r\n");
    } else if (strcmp(verb, "COLOR") == 0) {
        uint32_t fg = s_term_fg, bg = s_term_bg;
        if (!parse_u32(&p, &fg, 16)) { SerialRPC_SendString("ERR ARGS\r\n"); return; }
        (void)parse_u32(&p, &bg, 16);
        SerialRPC_TermSetColors((uint16_t)fg, (uint16_t)bg);
        SerialRPC_SendString("OK\r\n");
    } else if (strcmp(verb, "RECT") == 0) {
s_main_screen_mode = false; SerialRPC_OnModeCommand(SRPC_MODE_TERM);
        uint32_t x, y, w, h, col;
        if (!parse_u32(&p, &x, 0) || !parse_u32(&p, &y, 0) ||
            !parse_u32(&p, &w, 0) || !parse_u32(&p, &h, 0) ||
            !parse_u32(&p, &col, 16)) { SerialRPC_SendString("ERR ARGS\r\n"); return; }
        LCD_FillRect((uint8_t)x, (uint8_t)y, (uint8_t)w, (uint8_t)h, (uint16_t)col);
        SerialRPC_SendString("OK\r\n");
    } else if (strcmp(verb, "TXT") == 0) {
s_main_screen_mode = false; SerialRPC_OnModeCommand(SRPC_MODE_TERM);
        uint32_t x, y, scale, fg, bg;
        if (!parse_u32(&p, &x, 0) || !parse_u32(&p, &y, 0) ||
            !parse_u32(&p, &scale, 0) || !parse_u32(&p, &fg, 16) ||
            !parse_u32(&p, &bg, 16)) { SerialRPC_SendString("ERR ARGS\r\n"); return; }
        p = skip_spaces(p);
        LCD_draw_string((uint16_t)x, (uint16_t)y, p, (uint16_t)fg, (uint16_t)bg, (uint8_t)scale);
        SerialRPC_SendString("OK\r\n");
    } else if (strcmp(verb, "IMG") == 0) {
s_main_screen_mode = false; SerialRPC_OnModeCommand(SRPC_MODE_TERM);
        uint32_t x, y, w, h, addr;
        if (!parse_u32(&p, &x, 0) || !parse_u32(&p, &y, 0) ||
            !parse_u32(&p, &w, 0) || !parse_u32(&p, &h, 0) ||
            !parse_u32(&p, &addr, 16)) { SerialRPC_SendString("ERR ARGS\r\n"); return; }
        bool ok = LCD_StreamFromFlash((uint8_t)x, (uint8_t)y, (uint8_t)w, (uint8_t)h, addr);
        SerialRPC_SendString(ok ? "OK\r\n" : "ERR IMG\r\n");
    } else if (strcmp(verb, "BL") == 0) {
        uint32_t duty;
        if (!parse_u32(&p, &duty, 0)) { SerialRPC_SendString("ERR ARGS\r\n"); return; }
        if (duty > 100UL) duty = 100UL;
        PWM_SetDutyCycle((uint8_t)duty);
        SerialRPC_SendString("OK\r\n");
    } else if (strcmp(verb, "PWM") == 0) {
        uint32_t ch, freq, duty;
        if (!parse_u32(&p, &ch, 0) || !parse_u32(&p, &freq, 0) || !parse_u32(&p, &duty, 0)) {
            SerialRPC_SendString("ERR ARGS\r\n"); return;
        }
        if (duty > 100UL) duty = 100UL;
        bool ok = SerialRPC_OnPwmCommand((uint8_t)ch, freq, (uint8_t)duty);
        SerialRPC_SendString(ok ? "OK\r\n" : "ERR PWM\r\n");
    } else if (strcmp(verb, "STAT") == 0) {
        char resp[96];
        bool mic  = (GPIO_ReadInputDataBit(GPIOA, GPIO_PIN_3) == SET);
        bool chrg = (GPIO_ReadInputDataBit(GPIOB, GPIO_PIN_1) == RESET);
        snprintf(resp, sizeof(resp),
                 "OK BAT=%u PCT=%u VDD=%u TMP=%d MIC=%u CHRG=%u BTN=%u\r\n",
                 (unsigned int)g_voltage_readings.batt_mv,
                 (unsigned int)g_voltage_readings.batt_percent,
                 (unsigned int)g_voltage_readings.vdd_mv,
                 (int)g_voltage_readings.temp_c_x100,
                 mic ? 1U : 0U, chrg ? 1U : 0U,
                 (unsigned int)Button_GetPressDuration());
        SerialRPC_SendString(resp);
    } else if (strcmp(verb, "WAKE") == 0) {
        SleepWake_ResetTimer();
        SerialRPC_SendString("OK\r\n");
    } else if (strcmp(verb, "SLEEP") == 0) {
        SerialRPC_SendString("OK SLEEP\r\n");
        SerialRPC_WaitTxDone();
        SleepWake_GoToSleep();
    } else if (strcmp(verb, "TIME") == 0) {
        p = skip_spaces(p);
        if (*p != '\0') {
            uint32_t yy, mo, dd, hh, mm, ss, wd = 1UL;
            if (!parse_u32(&p, &yy, 10) || !parse_u32(&p, &mo, 10) ||
                !parse_u32(&p, &dd, 10) || !parse_u32(&p, &hh, 10) ||
                !parse_u32(&p, &mm, 10) || !parse_u32(&p, &ss, 10)) {
                SerialRPC_SendString("ERR TIME ARGS\r\n");
                return;
            }
            (void)parse_u32(&p, &wd, 10);
            if (yy >= 2000UL) yy -= 2000UL;
            if (!rtcSetDateTime((uint8_t)yy, (uint8_t)mo, (uint8_t)dd,
                                (uint8_t)hh, (uint8_t)mm, (uint8_t)ss, (uint8_t)wd)) {
                char err[64];
                snprintf(err, sizeof(err), "ERR TIME SET CTRL=%08lX INIT=%08lX\r\n",
                         (unsigned long)RTC->CTRL, (unsigned long)RTC->INITSTS);
                SerialRPC_SendString(err);
                return;
            }
        }
        uint8_t ry, rmo, rd, rh, rmi, rs;
        rtcGetDateTime(&ry, &rmo, &rd, &rh, &rmi, &rs);
        char resp[48];
        snprintf(resp, sizeof(resp), "OK TIME 20%02u-%02u-%02u %02u:%02u:%02u\r\n",
                 (unsigned int)ry, (unsigned int)rmo, (unsigned int)rd,
                 (unsigned int)rh, (unsigned int)rmi, (unsigned int)rs);
        SerialRPC_SendString(resp);

    } else if (strcmp(verb, "MAIN") == 0) {
        s_main_screen_mode = true;
        bool ok = SerialRPC_OnModeCommand(SRPC_MODE_MAIN);
        SerialRPC_SendString(ok ? "OK MAIN\r\n" : "ERR MAIN\r\n");
    } else if (strcmp(verb, "GALLERY") == 0) {
        s_main_screen_mode = false;
        bool ok = SerialRPC_OnModeCommand(SRPC_MODE_GALLERY);
        SerialRPC_SendString(ok ? "OK GALLERY\r\n" : "ERR GALLERY\r\n");
    } else if (strcmp(verb, "BOOT") == 0) {
        uint32_t baud = SBOOT_DEFAULT_BAUD;
        p = skip_spaces(p);
        if (*p != '\0') {
            if (!parse_u32(&p, &baud, 10) || baud < 9600UL || baud > 115200UL) {
                SerialRPC_SendString("ERR BAUD\r\n");
                return;
            }
        }
        bool is_charging = (GPIO_ReadInputDataBit(GPIOB, GPIO_PIN_1) == RESET);
        if (!is_charging && g_voltage_readings.batt_mv < SBOOT_MIN_BATT_MV) {
            SerialRPC_SendString("ERR LOWBATT\r\n");
            return;
        }
        char resp[32];
        snprintf(resp, sizeof(resp), "OK BOOT %lu\r\n", (unsigned long)baud);
        SerialRPC_SendString(resp);
        SerialRPC_WaitTxDone();
        s_main_screen_mode  = false;
        s_pending_boot_baud = baud;

    }else if (strcmp(verb, "SWD") == 0) {
        SerialRPC_SendString("OK SWD\r\n");
        SerialRPC_ReleaseToSWD();
    } else {
        SerialRPC_SendString("ERR CMD\r\n");
    }
}

/* ============================================================================
 *  MAIN-LOOP POLLING ENGINE
 * ============================================================================ */

bool SerialRPC_Poll(void)
{
    if (!s_usart_active)
    {
        return false;
    }

    uint16_t sts = SRPC_USART->STS;
    if ((sts & 0x000FU) != 0U)
    {
        (void)SRPC_USART->DAT;
        if (s_wire_mode == SRPC_WIRE_2WIRE && ++s_garbage_cnt >= 8U)
        {
            SerialRPC_ReleaseToSWD();
            return false;
        }
    }

    if (s_tx_busy && (DMA_GetFlagStatus(DMA_FLAG_TC2, DMA) == SET))
    {
        DMA_EnableChannel(SRPC_DMA_TX_CH, DISABLE);
        DMA_ClearFlag(DMA_FLAG_TC2 | DMA_FLAG_HT2 | DMA_FLAG_TE2, DMA);
        s_tx_busy = false;
    }

    uint16_t remaining = dma_get_remaining_count(SRPC_DMA_RX_CH);
    uint16_t write_pos = (uint16_t)((SERIAL_RX_DMA_SIZE - remaining) % SERIAL_RX_DMA_SIZE);
    bool got_valid_data = false;

    while (s_rx_read_pos != write_pos)
    {
        uint8_t b = s_rx_dma_buf[s_rx_read_pos];
        s_rx_read_pos = (uint16_t)((s_rx_read_pos + 1U) % SERIAL_RX_DMA_SIZE);

        if (b == 0x00U || b == '\r')
        {
            continue;
        }

        if (b == '\n')
        {
            if (s_line_len == 0U) continue;
            s_line_buf[s_line_len] = '\0';
            s_line_len     = 0U;
            s_garbage_cnt  = 0U;
            got_valid_data = true;

            if (s_line_buf[0] == '!') {
                handle_rpc_line(s_line_buf);
                if (s_pending_boot_baud != 0UL) {
                    break;
                }
            } else {
                SerialRPC_TermPrintLine(s_line_buf);
            }
        }
        else if (b >= 0x20U && b <= 0x7EU)
        {
            s_garbage_cnt  = 0U;
            got_valid_data = true;
            if (s_line_len < (SERIAL_LINE_MAX - 1U))
            {
                s_line_buf[s_line_len++] = (char)b;
            }
        }
        else if (s_wire_mode == SRPC_WIRE_2WIRE)
        {
            if (++s_garbage_cnt >= 8U)
            {
                SerialRPC_ReleaseToSWD();
                return false;
            }
        }
    }

    return got_valid_data;
}

