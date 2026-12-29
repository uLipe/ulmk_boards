/* SPDX-License-Identifier: MIT */
#ifndef UL_TEST_BOARD_LL_H
#define UL_TEST_BOARD_LL_H

/* Witte I2C register stand-in. Not a memory map. */
#include <stdint.h>

typedef struct {
	uint32_t CR1;
	uint32_t CR2;
	uint32_t TIMINGR;
	uint32_t ISR;
	uint32_t ICR;
} I2C_TypeDef;
typedef struct gpio GPIO_TypeDef;

#define ULMK_DT_I2C3_BASE	0x1000u
#define ULMK_DT_I2C3_SIZE	0x400u
#define I2C_CR1_PE		1u
#define I2C_CR1_TXDMAEN		(1u << 14)
#define I2C_CR1_RXDMAEN		(1u << 15)
#define I2C_CR1_TCIE		(1u << 6)
#define I2C_CR1_STOPIE		(1u << 5)
#define I2C_CR1_NACKIE		(1u << 4)
#define I2C_CR1_ERRIE		(1u << 7)
#define I2C_CR2_START		(1u << 13)
#define I2C_CR2_STOP		(1u << 14)
#define I2C_CR2_RD_WRN		(1u << 10)
#define I2C_CR2_AUTOEND		(1u << 25)
#define I2C_CR2_NBYTES_Pos	16u
#define I2C_CR2_NBYTES		(0xffu << 16)
#define I2C_ISR_BUSY		(1u << 15)
#define I2C_ISR_STOPF		(1u << 5)
#define I2C_ISR_NACKF		(1u << 4)
#define I2C_ICR_NACKCF		I2C_ISR_NACKF
#define I2C_ICR_STOPCF		I2C_ISR_STOPF

#endif /* UL_TEST_BOARD_LL_H */
