/* dma.c - convenience wrapper for N32G031 DMA
 */
#include "dma.h"
#include "n32g031_rcc.h"

static uint32_t dma_get_all_flags(DMA_ChannelType* channel)
{
    int idx = channel - (DMA_ChannelType*)DMA_CH1;
    switch (idx)
    {
        case 0: return DMA_FLAG_TC1 | DMA_FLAG_HT1 | DMA_FLAG_TE1;
        case 1: return DMA_FLAG_TC2 | DMA_FLAG_HT2 | DMA_FLAG_TE2;
        case 2: return DMA_FLAG_TC3 | DMA_FLAG_HT3 | DMA_FLAG_TE3;
        case 3: return DMA_FLAG_TC4 | DMA_FLAG_HT4 | DMA_FLAG_TE4;
        case 4: return DMA_FLAG_TC5 | DMA_FLAG_HT5 | DMA_FLAG_TE5;
        default: return 0;
    }
}

void dma_init(void)
{
    RCC_EnableAHBPeriphClk(RCC_AHB_PERIPH_DMA, ENABLE);
}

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
                          uint32_t m2m)
{
    DMA_InitType init;
    DMA_DeInit(channel);
    DMA_StructInit(&init);
    init.PeriphAddr     = periph_addr;
    init.MemAddr        = mem_addr;
    init.Direction      = direction;
    init.BufSize        = bufsize;
    init.PeriphInc      = periph_inc;
    init.DMA_MemoryInc  = mem_inc;
    init.PeriphDataSize = periph_size;
    init.MemDataSize    = mem_size;
    init.CircularMode   = mode;
    init.Priority       = priority;
    init.Mem2Mem        = m2m;
    DMA_Init(channel, &init);
    DMA_ClearFlag(dma_get_all_flags(channel), DMA);
}

void dma_reload_and_start(DMA_ChannelType* channel, uint32_t mem_addr, uint16_t count)
{
    /* N32G031 DMA channel registers: [0]=CHCFG, [1]=TXNUM, [2]=PADDR, [3]=MADDR */
    volatile uint32_t* regs = (volatile uint32_t*)channel;
    DMA_EnableChannel(channel, DISABLE);
    DMA_ClearFlag(dma_get_all_flags(channel), DMA);
    regs[3] = mem_addr;
    regs[1] = count;
    DMA_EnableChannel(channel, ENABLE);
}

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
                        uint32_t m2m)
{
    dma_prepare_transfer(channel, periph_addr, mem_addr, bufsize,
                         direction, periph_inc, mem_inc,
                         periph_size, mem_size, mode, priority, m2m);
    DMA_EnableChannel(channel, ENABLE);
}

void dma_stop_transfer(DMA_ChannelType* channel)
{
    DMA_EnableChannel(channel, DISABLE);
}

void dma_clear_flags(uint32_t flags, DMA_Module* DMAx)
{
    DMA_ClearFlag(flags, DMAx);
}

FlagStatus dma_get_flag(uint32_t flag, DMA_Module* DMAx)
{
    return DMA_GetFlagStatus(flag, DMAx);
}

bool dma_wait_complete(DMA_ChannelType* channel, uint32_t timeout_ms)
{
    /* Determine TC flag for this channel */
    uint32_t tc_flag;
    DMA_Module* DMAx = (DMA_Module*)((uintptr_t)channel & 0xFFFFF000);
    int ch_idx = channel - (DMA_ChannelType*)DMA_CH1;
    if (ch_idx < 0 || ch_idx >= 5) return false;

    switch (ch_idx)
    {
        case 0: tc_flag = DMA_FLAG_TC1; break;
        case 1: tc_flag = DMA_FLAG_TC2; break;
        case 2: tc_flag = DMA_FLAG_TC3; break;
        case 3: tc_flag = DMA_FLAG_TC4; break;
        case 4: tc_flag = DMA_FLAG_TC5; break;
        default: return false;
    }

    /* Simple polling loop (not tick-based; adjust for real timer if needed) */
    volatile uint32_t wait_loops = timeout_ms * 1000;
    while (wait_loops--)
    {
        if (dma_get_flag(tc_flag, DMAx) == SET)
            return true;
    }
    return false;
}

uint16_t dma_get_remaining_count(DMA_ChannelType* channel)
{
    return DMA_GetCurrDataCounter(channel);
}
