#ifndef __key_H__
#define __key_H__

#include "config.h"


typedef enum {
    KEY_UP = 1,
    KEY_DOWN,
    KEY_OK,
    KEY_BACK
} KeyCode_t;


void KeyInit(void);
uint8_t Key_Scan(void);
void vKeyTask(void *pvParameters);

/* 调试用：被采纳的按键事件总数（vStackMonitorTask 打印） */
extern volatile uint32_t g_keyEventCount;


#endif
