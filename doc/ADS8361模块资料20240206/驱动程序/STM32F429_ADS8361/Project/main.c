//-----------------------------------------------------------------
// 程序描述:
//     ADS8361实验
// 作    者: 凌智电子
// 开始日期: 2022-06-27
// 完成日期: 2022-06-27
// 修改日期: 
// 当前版本: V1.0
// 历史版本:
//  - V1.0: (2022-06-27)	ADS8361实验
// 调试工具: 凌智STM32F429+CycloneIV电子系统设计开发板、LZE_ST_LINK2、4.3寸/2.8寸 TFT液晶屏、ADS8361模块
// 说    明: 硬件连接
//						   开发板								ADS8361模块
//								+5V		<----------->		+5V
//								GND		<----------->		GND
//								PB13	<----------->		SE_A
//								PB11	<----------->		SE_B
//								NC		<----------->		BUSY
//								PB5 	<----------->		CLK
//								PB12	<----------->		CS
//								PB10	<----------->		RD/CO
//								PB1	  <----------->		A0
//								PC5	  <----------->		M0
//								PC4		<----------->		M1
//    
//-----------------------------------------------------------------

//-----------------------------------------------------------------
// 头文件包含
//-----------------------------------------------------------------
#include "stm32f429_winner.h"
#include "delay.h"
#include "lcd.h"
#include "led.h"
#include "sdram.h"
#include "usart.h"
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
  HAL_Init();          							// 初始化HAL库
	SystemClock_Config(360,25,2,8); 	// 设置系统时钟,180Mhz  
	LED_Init();                  			// 初始化LED 
	uart_init(115200);								// 初始化串口
	SDRAM_Init();                			// SDRAM初始化
	LCD_Init();                  			// LCD初始化
	ADS8361_Init();					// ADS8361初始化
	POINT_COLOR=RED; 				// 笔画颜色
	LCD_ShowString(30,10,200,16,16,"STM32H750 Core Board");	
	LCD_ShowString(30,30,200,16,16,"ADS8361 TEST");	
	LCD_ShowString(30,50,200,16,16,"LZ Electronic");
	LCD_ShowString(30,70,200,16,16,"2022-06-27"); 
	POINT_COLOR=BLUE;// 设置字体为蓝色   
	LCD_ShowString(30,110,200,16,16,"CH_A0:    0.0000V");
	LCD_ShowString(30,130,200,16,16,"CH_A1:    0.0000V"); 
	LCD_ShowString(30,150,200,16,16,"CH_B0:    0.0000V"); 
	LCD_ShowString(30,170,200,16,16,"CH_B1:    0.0000V");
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
		
		sprintf ((char *)dis_buf,"CH_A0: %8.4lfmV    D: %d     ", Analog_A[0], (uint16_t)DA_data[0]);
		LCD_ShowString(30,110,300,16,16,(char *)dis_buf);	//先在固定位置显示小数点 
		printf("%s\r\n", (char *)dis_buf);
		sprintf ((char *)dis_buf,"CH_A1: %8.4lfmV    D: %d     ", Analog_A[1], (uint16_t)DA_data[1]);
		LCD_ShowString(30,130,300,16,16,(char *)dis_buf);	//先在固定位置显示小数点
		printf("%s\r\n", (char *)dis_buf);
		sprintf ((char *)dis_buf,"CH_B0: %8.4lfmV    D: %d     ", Analog_B[0], (uint16_t)DB_data[0]);
		LCD_ShowString(30,150,300,16,16,(char *)dis_buf);	//先在固定位置显示小数点 	
		printf("%s\r\n", (char *)dis_buf);
		sprintf ((char *)dis_buf,"CH_B1: %8.4lfmV    D: %d     ", Analog_B[1], (uint16_t)DB_data[1]);
		LCD_ShowString(30,170,300,16,16,(char *)dis_buf);	//先在固定位置显示小数点 	
		printf("%s\r\n\r\n", (char *)dis_buf);
		delay_ms(500);
	}
}

//-----------------------------------------------------------------
// End Of File
//----------------------------------------------------------------- 
