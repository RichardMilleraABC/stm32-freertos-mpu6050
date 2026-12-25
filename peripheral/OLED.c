#include "OLED.h"
#include "OLED_Font.h"
#include <string.h>

/*
 * 0.96 寸 OLED（SSD1306，128×64，地址 0x78）
 * 驱动结构：
 *   - 软件 I2C（PB12=SCL、PB13=SDA，开漏 + 位带宏打拍）
 *   - 本地显存 OLED_GRam[8][128]：绘图只写内存，OLED_Refresh() 再整屏发出
 *   - 页寻址：每页 128 列，每个字节竖着对应这一列的 8 个像素
 */

/* I2C 半周期延时（μs）。400 kHz 要求 ≥1.25 μs，这里取 2 留出 GPIO 操作开销 */
#define OLED_I2C_DELAY_US   2

/* 本地显存：8 页 × 128 列 */
static uint8_t OLED_GRam[8][128];

UI_State_t g_uiState = UI_HOME;
static uint8_t g_menuIndex = 0;


/* ======================= 底层：软件 I2C ======================= */

static void OLED_I2C_Delay(void)
{
    Delay_us_DWT(OLED_I2C_DELAY_US);
}


static void OLED_I2CInit(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_OUT, ENABLE);
    GPIO_SetBits(PORT_OUT, GPIO_OLED_SCL | GPIO_OLED_SDA);

    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_OD;
    GPIO_InitStructure.GPIO_Pin   = GPIO_OLED_SCL | GPIO_OLED_SDA;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(PORT_OUT, &GPIO_InitStructure);

    GPIO_SetBits(PORT_OUT, GPIO_OLED_SCL | GPIO_OLED_SDA);
}


static void OLED_I2CStart(void)
{
    OLED_I2C_SDA_OUT = 1;
    OLED_I2C_SCL_OUT = 1;
    OLED_I2C_Delay();
    OLED_I2C_SDA_OUT = 0;
    OLED_I2C_Delay();
    OLED_I2C_SCL_OUT = 0;
}


static void OLED_I2CStop(void)
{
    OLED_I2C_SCL_OUT = 0;
    OLED_I2C_SDA_OUT = 0;
    OLED_I2C_Delay();
    OLED_I2C_SCL_OUT = 1;
    OLED_I2C_Delay();
    OLED_I2C_SDA_OUT = 1;
    OLED_I2C_Delay();
}


/* 写 1 字节（高位先出），第 9 个时钟不做应答检查以节省时间 */
static void OLED_I2CWriteByte(uint8_t dat)
{
    uint8_t i;
    for (i = 0; i < 8; i++)
    {
        OLED_I2C_SDA_OUT = (dat & 0x80) ? 1 : 0;
        OLED_I2C_Delay();
        OLED_I2C_SCL_OUT = 1;
        OLED_I2C_Delay();
        OLED_I2C_SCL_OUT = 0;
        dat <<= 1;
    }
    /* 释放 SDA，给从机一个应答时钟 */
    OLED_I2C_SDA_OUT = 1;
    OLED_I2C_Delay();
    OLED_I2C_SCL_OUT = 1;
    OLED_I2C_Delay();
    OLED_I2C_SCL_OUT = 0;
}


/* 一个事务内连续发多条命令：0x00 控制字节之后的所有字节都按命令解释 */
static void OLED_WriteCommands(const uint8_t *cmds, uint8_t len)
{
    uint8_t i;
    OLED_I2CStart();
    OLED_I2CWriteByte(0x78);
    OLED_I2CWriteByte(0x00);
    for (i = 0; i < len; i++)
    {
        OLED_I2CWriteByte(cmds[i]);
    }
    OLED_I2CStop();
}


/* ======================= 显存 → 屏幕 ======================= */

/*
 * 把 1024 字节显存发到屏幕：
 * 每页 2 个 I2C 事务（取原驱动 1024 次「单字节事务」改为 16 次），
 *   事务1：0x00 + 0xB0|page + 列地址 0x00/0x10（一次发 3 条命令）
 *   事务2：0x40 + 该页 128 字节连续数据（页内列地址自动递增）
 */
void OLED_Refresh(void)
{
    uint8_t page, x;

    for (page = 0; page < 8; page++)
    {
        uint8_t pageCmd[3];
        pageCmd[0] = (uint8_t)(0xB0 | page);   // 页地址
        pageCmd[1] = 0x00;                     // 列低 4 位 = 0
        pageCmd[2] = 0x10;                     // 列高 4 位 = 0
        OLED_WriteCommands(pageCmd, 3);

        OLED_I2CStart();
        OLED_I2CWriteByte(0x78);
        OLED_I2CWriteByte(0x40);               // 后面全是显存数据
        for (x = 0; x < 128; x++)
        {
            OLED_I2CWriteByte(OLED_GRam[page][x]);
        }
        OLED_I2CStop();
    }
}


void OLED_Clear(void)
{
    memset(OLED_GRam, 0, sizeof(OLED_GRam));
}


/* ======================= 绘图（只写显存） ======================= */

/* 8×16 ASCII 字符：Line 1~4，Column 1~16 */
void OLED_ShowChar(uint8_t Line, uint8_t Column, char Char)
{
    uint8_t i;
    uint8_t page, x;
    const uint8_t *font;

    if (Line < 1 || Line > 4 || Column < 1 || Column > 16)
    {
        return;
    }
    if (Char < ' ' || Char > '~')
    {
        Char = ' ';
    }

    page = (uint8_t)((Line - 1) * 2);
    x    = (uint8_t)((Column - 1) * 8);
    font = &OLED_F8x16[Char - ' '][0];

    for (i = 0; i < 8; i++)
    {
        OLED_GRam[page][x + i]     = font[i];       // 上半字模
        OLED_GRam[page + 1][x + i] = font[i + 8];   // 下半字模
    }
}


void OLED_ShowString(uint8_t Line, uint8_t Column, char *String)
{
    uint8_t i;
    for (i = 0; String[i] != '\0'; i++)
    {
        if (Column + i > 16)
        {
            break;                                  // 超出一行就截断，防越界
        }
        OLED_ShowChar(Line, (uint8_t)(Column + i), String[i]);
    }
}


static uint32_t OLED_Pow(uint32_t X, uint32_t Y)
{
    uint32_t Result = 1;
    while (Y--)
    {
        Result *= X;
    }
    return Result;
}


void OLED_ShowNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
    uint8_t i;
    for (i = 0; i < Length; i++)
    {
        OLED_ShowChar(Line, (uint8_t)(Column + i),
                      (char)(Number / OLED_Pow(10, Length - i - 1) % 10 + '0'));
    }
}


void OLED_ShowSignedNum(uint8_t Line, uint8_t Column, int32_t Number, uint8_t Length)
{
    uint8_t i;
    uint32_t Number1;
    if (Number >= 0)
    {
        OLED_ShowChar(Line, Column, '+');
        Number1 = (uint32_t)Number;
    }
    else
    {
        OLED_ShowChar(Line, Column, '-');
        Number1 = (uint32_t)(-Number);
    }
    for (i = 0; i < Length; i++)
    {
        OLED_ShowChar(Line, (uint8_t)(Column + i + 1),
                      (char)(Number1 / OLED_Pow(10, Length - i - 1) % 10 + '0'));
    }
}


void OLED_ShowHexNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
    uint8_t i, SingleNumber;
    for (i = 0; i < Length; i++)
    {
        SingleNumber = (uint8_t)(Number / OLED_Pow(16, Length - i - 1) % 16);
        if (SingleNumber < 10)
        {
            OLED_ShowChar(Line, (uint8_t)(Column + i), (char)(SingleNumber + '0'));
        }
        else
        {
            OLED_ShowChar(Line, (uint8_t)(Column + i), (char)(SingleNumber - 10 + 'A'));
        }
    }
}


void OLED_ShowBinNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
    uint8_t i;
    for (i = 0; i < Length; i++)
    {
        OLED_ShowChar(Line, (uint8_t)(Column + i),
                      (char)(Number / OLED_Pow(2, Length - i - 1) % 2 + '0'));
    }
}


/* ======================= 初始化 ======================= */

/* 初始化序列（一次事务连续写入）：显式设置页寻址模式 + 128×64 参数 */
static const uint8_t OLED_InitCmds[] =
{
    0xAE,             // 关显示
    0xD5, 0x80,       // 时钟分频
    0xA8, 0x3F,       // 复用率 1/64（64 行）
    0xD3, 0x00,       // 显示偏移 0
    0x40,             // 显示起始行 0
    0xA1,             // 段重映射（列左右翻转）
    0xC8,             // COM 扫描方向反向
    0xDA, 0x12,       // COM 引脚硬件配置
    0x81, 0xCF,       // 对比度
    0xD9, 0xF1,       // 预充电周期
    0xDB, 0x30,       // VCOMH 电压
    0x20, 0x02,       // 显存寻址模式：页寻址
    0xA4,             // 按显存内容显示
    0xA6,             // 正常显示（非反相）
    0x8D, 0x14,       // 开启内部电荷泵
    0xAF              // 开显示
};


void OLED_Init(void)
{
    Delay_us_DWT(100000);       // 等屏幕上电稳定 100 ms（μs 延时忙等）
    OLED_I2CInit();
    OLED_WriteCommands(OLED_InitCmds, (uint8_t)sizeof(OLED_InitCmds));
    OLED_Clear();
    OLED_Refresh();
}


/* ======================= UI 状态机 ======================= */

void UI_Render(UI_State_t state)
{
    OLED_Clear();

    switch (state)
    {
        case UI_HOME:
            OLED_ShowString(1, 1, "AGV SYSTEM");

            /* 菜单只保留 2 个真实可进入的界面；第 4 行直接显示当前角度模式 */
            if (g_menuIndex == 0)
            {
                OLED_ShowString(2, 1, ">Attitude");
                OLED_ShowString(3, 1, " Temperature");
            }
            else
            {
                OLED_ShowString(2, 1, " Attitude");
                OLED_ShowString(3, 1, ">Temperature");
            }

            if (g_angleMode == ANGLE_MODE_ABSOLUTE)
            {
                OLED_ShowString(4, 1, "Mode: ABSOLUTE");
            }
            else
            {
                OLED_ShowString(4, 1, "Mode: RELATIVE");
            }
            break;

        case UI_ATTITUDE:
            OLED_ShowString(1, 1, "Pitch:");
            OLED_ShowString(2, 1, "Roll :");
            OLED_ShowString(3, 1, "Yaw  :");
            break;

        case UI_TEMPERATURE:
            OLED_ShowString(1, 1, "Temperature");
            OLED_ShowString(2, 1, "Temp:");
            break;

        default:
            break;
    }

    OLED_Refresh();     // 画完统一刷屏
}


void UI_HandleKey(UI_State_t *state, uint8_t key)
{
    switch (*state)
    {
        case UI_HOME:

            if (key == KEY_UP)
            {
                if (g_menuIndex > 0)
                {
                    g_menuIndex--;
                }
            }
            else if (key == KEY_DOWN)
            {
                if (g_menuIndex < 1)
                {
                    g_menuIndex++;
                }
            }
            else if (key == KEY_OK)
            {
                if (g_menuIndex == 0)
                {
                    *state = UI_ATTITUDE;
                }
                else
                {
                    *state = UI_TEMPERATURE;
                }
            }
            break;

        case UI_ATTITUDE:
        case UI_TEMPERATURE:

            if (key == KEY_BACK)
            {
                *state = UI_HOME;
            }
            break;

        default:
            break;
    }

    UI_Render(*state);
}
