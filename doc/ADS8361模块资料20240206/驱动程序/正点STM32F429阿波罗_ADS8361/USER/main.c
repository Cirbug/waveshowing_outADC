//-----------------------------------------------------------------
// 程序描述:
//     ADS8361驱动程序头文件
// 作    者: 凌智电子
// 开始日期: 2022-06-27
// 完成日期: 2022-06-27
// 修改日期: 
// 当前版本: V1.0
// 历史版本:
//  - V1.0: (2022-06-27)ADS8361初始化及应用
// 调试工具: 正点原子STM32F429阿波罗、LZE_ST_LINK2、ADS8361模块
// 说    明: 硬件连接
//						  STM32F429						  ADS8361模块
//								+5V		<----------->		+5V
//								GND		<----------->		GND
//								PB6		<----------->		SE_A
//								PB7		<----------->		SE_B
//								NC		<----------->		BUSY
//								PB8		<----------->		CLK
//								PB9		<----------->		CS
//								PE6		<----------->		RD/CO
//								PE5	  <----------->		A0
//								PE4	  <----------->		M0
//								PE3		<----------->		M1
//    
//-----------------------------------------------------------------
#include "sys.h"
#include "delay.h"
#include "usart.h"
#include "led.h"
#include "key.h"
#include "lcd.h"
#include "sdram.h"
#include "ads8361.h"
//-----------------------------------------------------------------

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
	Stm32_Clock_Init(360,25,2,8);   //设置时钟,180Mhz
	delay_init(180);                //初始化延时函数
	uart_init(115200);              //初始化USART
	LED_Init();                     //初始化LED 
	KEY_Init();                     //初始化按键
	SDRAM_Init();                   //SDRAM初始化
	LCD_Init();                     //LCD初始化
	ADS8361_Init();
	LCD_Clear(WHITE);
	POINT_COLOR=RED;
	LCD_ShowString(30,0,240,24,24,(uint8_t *)"Elite STM32F4 ^_^"); 
	LCD_ShowString(30,30,240,24,24,(uint8_t *)"ADS8361 TEST"); 
	LCD_ShowString(30,60,240,24,24,(uint8_t *)"LZ Electronic"); 
	POINT_COLOR=BLUE;
	LCD_ShowString(30,100,240,16,16,(uint8_t *)"CH_A0:    0.0000mV"); 
	LCD_ShowString(30,120,240,16,16,(uint8_t *)"CH_A1:    0.0000mV");
	LCD_ShowString(30,140,240,16,16,(uint8_t *)"CH_B0:    0.0000mV"); 
	LCD_ShowString(30,160,240,16,16,(uint8_t *)"CH_B1:    0.0000mV"); 
  while(1)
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
		
		sprintf ((char *)dis_buf,"CH_A0: %8.4lfmV    ", Analog_A[0]);
		LCD_ShowString(30,100,240,16,16, (uint8_t *)dis_buf);
		printf("%s\r\n", (char *)dis_buf);
		sprintf ((char *)dis_buf,"CH_A1: %8.4lfmV    ", Analog_A[1]);
		LCD_ShowString(30,120,240,16,16, (uint8_t *)dis_buf);
		printf("%s\r\n", (char *)dis_buf);
		sprintf ((char *)dis_buf,"CH_B0: %8.4lfmV    ", Analog_B[0]);
		LCD_ShowString(30,140,240,16,16, (uint8_t *)dis_buf);
		printf("%s\r\n", (char *)dis_buf);
		sprintf ((char *)dis_buf,"CH_B1: %8.4lfmV    ", Analog_B[1]);
		LCD_ShowString(30,160,240,16,16, (uint8_t *)dis_buf);
		printf("%s\r\n\r\n", (char *)dis_buf);   		 
		delay_ms(500);		
	}
}
