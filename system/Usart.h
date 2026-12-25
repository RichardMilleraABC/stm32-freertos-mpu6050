#ifndef __Usart_H__
#define __Usart_H__

#include <stdint.h>
#include <stdio.h>

void serial_init(void); 
void serial_sendbyte(uint8_t byte);
void serial_sendArray(uint8_t *Array, uint16_t Length);
void serial_sendString(char *String);
uint32_t serial_Pow(uint32_t X, uint32_t Y);
void serial_sendNumber(uint32_t Number, uint8_t Length);
void safe_printf(const char *fmt, ...);


#endif
