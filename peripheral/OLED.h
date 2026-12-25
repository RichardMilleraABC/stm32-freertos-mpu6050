#ifndef __OLED_H__
#define __OLED_H__

#include "config.h"


#define 	RCC_OUT 	RCC_APB2Periph_GPIOB
#define 	PORT_OUT 	GPIOB
#define 	GPIO_OLED_SCL 	GPIO_Pin_12
#define		GPIO_OLED_SDA	GPIO_Pin_13


#define OLED_I2C_SCL_OUT PB_OUT(12)
#define OLED_I2C_SDA_OUT PB_OUT(13)


typedef enum {
    UI_HOME = 0,       // 主菜单
    UI_MENU,           // 功能选择
    UI_SETTINGS,       // 系统设置
    UI_ATTITUDE,       // 姿态显示
    UI_TEMPERATURE,    // 温度显示
    UI_STATE_MAX
} UI_State_t;


extern UI_State_t g_uiState;

/* 角度显示模式（主界面按 BACK 键切换） */
typedef enum
{
    ANGLE_MODE_ABSOLUTE = 0,   // 真实角度（绝对角）
    ANGLE_MODE_RELATIVE        // 相对角度（以切换瞬间为 0）
} AngleMode_t;

extern AngleMode_t g_angleMode;


/*
 * 显示驱动采用「本地显存 + 整屏刷新」：
 * 所有 OLED_ShowXxx 只改内存里的 8×128 显存，不产生 I2C 通信；
 * 调完一组内容后必须调用一次 OLED_Refresh() 才会真正发到屏幕。
 */
void OLED_Init(void);
void OLED_Refresh(void);
void OLED_Clear(void);

void OLED_ShowChar(uint8_t Line, uint8_t Column, char Char);
void OLED_ShowString(uint8_t Line, uint8_t Column, char *String);
void OLED_ShowNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);
void OLED_ShowSignedNum(uint8_t Line, uint8_t Column, int32_t Number, uint8_t Length);
void OLED_ShowHexNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);
void OLED_ShowBinNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);

void UI_Render(UI_State_t state);
void UI_HandleKey(UI_State_t *state, uint8_t key);


#endif
