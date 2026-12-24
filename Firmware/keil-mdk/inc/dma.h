/* dma.h - convenience wrapper for N32G031 DMA transfer setup and polling
 */
#ifndef N32G031_DMA_WRAPPER_H
#define N32G031_DMA_WRAPPER_H

#include <stdint.h>
#include <stdbool.h>
#include "n32g031.h"
#include "n32g031_dma.h"

/* ===== Initialization ===== */
void dma_init(void);

/* ===== Basic Transfer Control ===== */
/* Configure a DMA channel without starting it (for fast repeated ping-pong reloads) */
void dma_prepare_transfer(DMA_ChannelType* channel,
                          uint32_t periph_addr,
                          uint32_t mem_addr,
                          uint16_t bufsize,
                          uint32_t direction,
                          uint32_t periph_inc,
                          uint32_t mem_inc,
                          uint32_t periph_size,
                          uint32_t mem_size,
                          uint32_t mode,
                          uint32_t priority,
                          uint32_t m2m);

/* Fast reload of memory address + count, clear flags, and re-enable channel */
void dma_reload_and_start(DMA_ChannelType* channel, uint32_t mem_addr, uint16_t count);

/* Start a DMA transfer - convenience wrapper around dma_prepare_transfer + EnableChannel
 * direction: DMA_DIR_PERIPH_SRC or DMA_DIR_PERIPH_DST
 * periph_inc/mem_inc: DMA_PERIPH_INC_ENABLE/DMA_PERIPH_INC_DISABLE and DMA_MEM_INC_ENABLE/DMA_MEM_INC_DISABLE
 * periph_size / mem_size: DMA_PERIPH_DATA_SIZE_* / DMA_MemoryDataSize_*
 * mode: DMA_MODE_NORMAL or DMA_MODE_CIRCULAR
 */
void dma_start_transfer(DMA_ChannelType* channel,
                        uint32_t periph_addr,
                        uint32_t mem_addr,
                        uint16_t bufsize,
                        uint32_t direction,
                        uint32_t periph_inc,
                        uint32_t mem_inc,
                        uint32_t periph_size,
                        uint32_t mem_size,
                        uint32_t mode,
                        uint32_t priority,
                        uint32_t m2m);

void dma_stop_transfer(DMA_ChannelType* channel);

/* ===== Status and Polling ===== */
void dma_clear_flags(uint32_t flags, DMA_Module* DMAx);
FlagStatus dma_get_flag(uint32_t flag, DMA_Module* DMAx);

/* Poll until transfer complete (TC) flag set or timeout (ms). Returns true if complete. */
bool dma_wait_complete(DMA_ChannelType* channel, uint32_t timeout_ms);

/* Get remaining byte count in current transfer */
uint16_t dma_get_remaining_count(DMA_ChannelType* channel);

#endif
