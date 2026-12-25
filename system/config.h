#ifndef __config_H__
#define __config_H__

//header
#include "stm32f10x.h"
#include "Usart.h"
#include "KEY.h"
#include "led.h"
#include "OLED.h"
#include "MPU6050.h"
#include "IMU.h"


typedef unsigned char              u8;
typedef unsigned short int         u16;
typedef unsigned int               u32;

//DMT
#define DWT_CYCCNT   (*(volatile uint32_t *)0xE0001004)  
#define DWT_CTRL     (*(volatile uint32_t *)0xE0001000)  
#define DEMCR        (*(volatile uint32_t *)0xE000EDFC)  

#define TRCENA       (1UL << 24)   
#define CYCCNTENA    (1UL << 0)

//
#define BITBAND(addr, bitnum)	((addr&0xF0000000) + 0x2000000 +\
								((addr&0xFFFFF)<<5) + (bitnum<<2))

#define MEM_ADDR(addr)			*((volatile unsigned long *)(addr))
#define BIT_ADDR(addr, bitnum)	MEM_ADDR(BITBAND(addr, bitnum))


#define GPIOA_ODR_Addr			(GPIOA_BASE+12)
#define GPIOB_ODR_Addr			(GPIOB_BASE+12)
#define GPIOC_ODR_Addr			(GPIOC_BASE+12)
#define GPIOD_ODR_Addr			(GPIOD_BASE+12)
#define GPIOE_ODR_Addr			(GPIOE_BASE+12)
#define GPIOF_ODR_Addr			(GPIOF_BASE+12)
#define GPIOG_ODR_Addr			(GPIOG_BASE+12)


#define GPIOA_IDR_Addr			(GPIOA_BASE+8)
#define GPIOB_IDR_Addr			(GPIOB_BASE+8)
#define GPIOC_IDR_Addr			(GPIOC_BASE+8)
#define GPIOD_IDR_Addr			(GPIOD_BASE+8)
#define GPIOE_IDR_Addr			(GPIOE_BASE+8)
#define GPIOF_IDR_Addr			(GPIOF_BASE+8)
#define GPIOG_IDR_Addr			(GPIOG_BASE+8)


#define PA_OUT(n)				BIT_ADDR(GPIOA_ODR_Addr,n)
#define PA_IN(n)				BIT_ADDR(GPIOA_IDR_Addr,n)


#define PB_OUT(n)				BIT_ADDR(GPIOB_ODR_Addr,n)
#define PB_IN(n)				BIT_ADDR(GPIOB_IDR_Addr,n)


#define PC_OUT(n)				BIT_ADDR(GPIOC_ODR_Addr,n)
#define PC_IN(n)				BIT_ADDR(GPIOC_IDR_Addr,n)


#define PD_OUT(n)				BIT_ADDR(GPIOD_ODR_Addr,n)
#define PD_IN(n)				BIT_ADDR(GPIOD_IDR_Addr,n)


#define PE_OUT(n)				BIT_ADDR(GPIOE_ODR_Addr,n)
#define PE_IN(n)				BIT_ADDR(GPIOE_IDR_Addr,n)


#define PF_OUT(n)				BIT_ADDR(GPIOF_ODR_Addr,n)
#define PF_IN(n)				BIT_ADDR(GPIOF_IDR_Addr,n)


#define PG_OUT(n)				BIT_ADDR(GPIOG_ODR_Addr,n)
#define PG_IN(n)				BIT_ADDR(GPIOG_IDR_Addr,n)


void DWT_Init(void);
void Delay_us_DWT(uint32_t us);

#endif
