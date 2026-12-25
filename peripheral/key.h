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
uint8_t Key_IsPressed(uint8_t key);

#endif
