//-----------------------------------------------------------------
// 程序描述:
//    ADS8361实验
// 作    者: 凌智电子
// 开始日期: 2022-06-27
// 完成日期: 2022-06-27
//  - V1.0: (2022-06-27)	ADS8361实验
// 调试工具: 正点原子精英版STM32F103开发板、LZE_ST LINK2、2.8寸液晶、DAS8361模块
// 说    明: 硬件连接
//						  STM32F103						  ADS8361模块
//								+5V		<----------->		+5V
//								GND		<----------->		GND
//								PF7		<----------->		SE_A
//								PF6		<----------->		SE_B
//								NC		<----------->		BUSY
//								PF5		<----------->		CLK
//								PF4		<----------->		CS
//								PF3		<----------->		RD/CO
//								PF2	  <----------->		A0
//								PF1	  <----------->		M0
//								PF0		<----------->		M1
//
//-----------------------------------------------------------------

//-----------------------------------------------------------------
// 头文件包含
//-----------------------------------------------------------------
#include "led.h"
#include "delay.h"
#include "key.h"
#include "sys.h"
#include "lcd.h"
#include "usart.h"
#include "ads8361.h"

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
	delay_init();	    	 //延时函数初始化	  
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);	 //设置NVIC中断分组2:2位抢占优先级，2位响应优先级
	uart_init(115200);	 	//串口初始化为115200
 	LED_Init();			     //LED端口初始化
	LCD_Init();
	ADS8361_Init();
	LCD_Clear(WHITE);
	POINT_COLOR=RED;
	LCD_ShowString(30,0,240,24,24,(uint8_t *)"Elite STM32F1 ^_^"); 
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

