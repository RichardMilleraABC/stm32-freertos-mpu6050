#include "stm32f10x.h"                  // Device header
#include <stdio.h>
#include <stdarg.h>
#include "FreeRTOS.h"
#include "semphr.h"

extern SemaphoreHandle_t xPrintMutex;


void serial_init(void)
{
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	
	// enable clock
	GPIO_InitTypeDef GPIO_InitStructure;	
	// Setting push-pull output
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	// Pin settings
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;
	// Output speed
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	// Initialization
	GPIO_Init(GPIOB, &GPIO_InitStructure);
	
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	// Pin settings
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_11;
	// Output speed
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	// Initialization
	GPIO_Init(GPIOB, &GPIO_InitStructure);
	
	
	USART_InitTypeDef USART_InitStructure;
	USART_InitStructure.USART_BaudRate = 115200;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_Init(USART3, &USART_InitStructure);
	
	USART_Cmd(USART3, ENABLE);
}


void serial_sendbyte(uint8_t byte)
{
	USART_SendData(USART3, byte);
	while(USART_GetFlagStatus(USART3, USART_FLAG_TXE) == RESET);
}


void serial_sendArray(uint8_t *Array, uint16_t Length)
{
	uint16_t i = 0;
	for (i = 0; i < Length; i++)
	{
		serial_sendbyte(Array[i]);
	}
	
}

void serial_sendString(char *String)
{
	uint8_t i;
	for (i = 0; String[i] != '\0'; i ++)
	{
		serial_sendbyte(String[i]);		
	}
}


//A power function that returns a value equal to the Yth power of X
uint32_t serial_Pow(uint32_t X, uint32_t Y)
{
	uint32_t Result = 1;
	while (Y --)		
	{
		Result *= X;		
	}
	return Result;
}


void serial_sendNumber(uint32_t Number, uint8_t Length)
{
	uint8_t i;
	for (i = 0; i < Length; i ++)		
	{
		serial_sendbyte(Number / serial_Pow(10, Length - i - 1) % 10 + '0');
	}
}


int fputc(int ch, FILE *f)
{
	serial_sendbyte(ch);
	return ch;
}


// 打印封装
void safe_printf(const char *fmt, ...)
{
    va_list ap;
    if (xSemaphoreTake(xPrintMutex, portMAX_DELAY) == pdTRUE) {
        va_start(ap, fmt);
        vprintf(fmt, ap);
        va_end(ap);
        xSemaphoreGive(xPrintMutex);
    }
}
