/* SPDX-License-Identifier: MIT */
#ifndef UL_DMA_HARDWARE_H
#define UL_DMA_HARDWARE_H

#include <stdbool.h>
#include <stdint.h>

int dma_hw_prepare(void);
int dma_hw_validate(uint8_t slot, uint32_t request, uint32_t flags);
bool dma_hw_buffer_free(uint8_t slot);
int dma_hw_arm(uint8_t slot, uintptr_t periph, uint8_t *buf, uint32_t len);
int dma_hw_wait(uint8_t slot, uint32_t timeout_ms);

#endif
