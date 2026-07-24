//-----------------------------------------------------------------
// 程序描述:
//    ADS8361实验
// 作    者: 凌智电子
// 开始日期: 2022-06-27
// 完成日期: 2022-06-27
//  - V1.0: (2022-06-27)	ADS8361实验
// 调试工具: 凌智STM32核心开发板、LZE_ST LINK2、2.8寸液晶、DAS8361模块
// 说    明: 硬件连接
//						  STM32F103						  ADS8361模块
//								+5V		<----------->		+5V
//								GND		<----------->		GND
//								PB14	<----------->		SE_A
//								PB12	<----------->		SE_B
//								NC		<----------->		BUSY
//								PB13	<----------->		CLK
//								PB11	<----------->		CS
//								PB15	<----------->		RD/CO
//								PB8	  <----------->		A0
//								PB9	  <----------->		M0
//								PB10	<----------->		M1
//
//-----------------------------------------------------------------

//-----------------------------------------------------------------
// 头文件包含
//-----------------------------------------------------------------
#include "stm32f10x.h"
#include "Delay.h"
#include "LED.h"
#include "lze_lcd.h"
#include "ads8361.h"
#include "PeripheralInit.h"

//-----------------------------------------------------------------
// 主程序
//-----------------------------------------------------------------
int main(void)
{
	uint8_t i;
	uint8_t dis_buf[40];
	float   Analog_A[2];
	float   Analog_B[2];
	uint16_t DA_data[2];
	uint16_t DB_data[2];
  PeripheralInit();
  LCD_Clear(LCD_COLOR_WHITE);

	LCD_WriteString(30, 10, LCD_COLOR_RED, LCD_COLOR_WHITE, (uint8_t *)"STM32F103 Core Board");
	LCD_WriteString(30, 30, LCD_COLOR_RED, LCD_COLOR_WHITE, (uint8_t *)"ADS8361 TEST");
	LCD_WriteString(30, 50, LCD_COLOR_RED, LCD_COLOR_WHITE, (uint8_t *)"LZ Electronic");
	LCD_WriteString(30, 70, LCD_COLOR_RED, LCD_COLOR_WHITE, (uint8_t *)"2022-06-27");
	LCD_WriteString(30,110, LCD_COLOR_BLUE, LCD_COLOR_WHITE, (uint8_t *)"CH_A0:    0.0000V");
	LCD_WriteString(30,130, LCD_COLOR_BLUE, LCD_COLOR_WHITE, (uint8_t *)"CH_A1:    0.0000V");
	LCD_WriteString(30,150, LCD_COLOR_BLUE, LCD_COLOR_WHITE, (uint8_t *)"CH_B0:    0.0000V");
	LCD_WriteString(30,170, LCD_COLOR_BLUE, LCD_COLOR_WHITE, (uint8_t *)"CH_B1:    0.0000V");
  while (1)
  {
		ADS8361_Read_Data_Mode3(DA_data, DB_data);
		
		for(i=0; i<2; i++)
		{
			if(DA_data[i] & 0x8000)
			{
				Analog_A[i] = ((DA_data[i] ^ 0x7FFF + 1)*5000.0/65535) - 2500;
			}
			else
			{
				Analog_A[i] = (DA_data[i]*5000.0/65535);
			}
			
			if(DB_data[i] & 0x8000)
			{
				Analog_B[i] = ((DB_data[i] ^ 0x7FFF + 1)*5000.0/65535) - 2500;
			}
			else
			{
				Analog_B[i] = (DB_data[i]*5000.0/65535);
			}
		}
		
		sprintf ((char *)dis_buf,"CH_A0: %8.4lfmV    D: %d     ", Analog_A[0], (uint16_t)DA_data[0]);
		LCD_WriteString(30,110, LCD_COLOR_BLUE, LCD_COLOR_WHITE, (uint8_t *)dis_buf);
		sprintf ((char *)dis_buf,"CH_A1: %8.4lfmV    D: %d     ", Analog_A[1], (uint16_t)DA_data[1]);
		LCD_WriteString(30,130, LCD_COLOR_BLUE, LCD_COLOR_WHITE, (uint8_t *)dis_buf);
		sprintf ((char *)dis_buf,"CH_B0: %8.4lfmV    D: %d     ", Analog_B[0], (uint16_t)DB_data[0]);
		LCD_WriteString(30,150, LCD_COLOR_BLUE, LCD_COLOR_WHITE, (uint8_t *)dis_buf);
		sprintf ((char *)dis_buf,"CH_B1: %8.4lfmV    D: %d     ", Analog_B[1], (uint16_t)DB_data[1]);
		LCD_WriteString(30,170, LCD_COLOR_BLUE, LCD_COLOR_WHITE, (uint8_t *)dis_buf);
		Delay_5ms(100);
  }
}

//-----------------------------------------------------------------
// End Of File
//-----------------------------------------------------------------
