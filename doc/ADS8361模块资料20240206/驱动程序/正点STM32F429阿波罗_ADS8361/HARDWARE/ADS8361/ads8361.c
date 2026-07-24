//-----------------------------------------------------------------
// 程序描述:
//     ADS8361驱动程序
// 作    者: 凌智电子
// 开始日期: 2022-06-27
// 完成日期: 2022-06-27
// 修改日期: 
// 当前版本: V1.0
// 历史版本:
//  - V1.0: (2022-06-27)ADS8361初始化及应用
// 调试工具: 正点原子STM32F429阿波罗、LZE_ST_LINK2、ADS8361模块
// 说    明: 
//    
//-----------------------------------------------------------------

//-----------------------------------------------------------------
// 头文件包含
//-----------------------------------------------------------------
#include "ads8361.h"
#include "delay.h"
//-----------------------------------------------------------------

//-----------------------------------------------------------------
// void GPIO_ADS8361_Configuration(void)
//-----------------------------------------------------------------
// 
// 函数功能: ADS8361引脚配置函数
// 入口参数: 无 
// 返 回 值: 无
// 注意事项: 无
//
//-----------------------------------------------------------------
void GPIO_ADS8361_Configuration(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	
	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_GPIOE_CLK_ENABLE();
	  
	GPIO_InitStructure.Pin = GPIO_PIN_6 | GPIO_PIN_7;
	GPIO_InitStructure.Speed = GPIO_SPEED_FREQ_LOW;
	GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
	GPIO_InitStructure.Pull = GPIO_PULLUP;
	HAL_GPIO_Init(GPIOB, &GPIO_InitStructure);
	
	
	GPIO_InitStructure.Pin = GPIO_PIN_8  | GPIO_PIN_9;
	GPIO_InitStructure.Speed = GPIO_SPEED_FREQ_LOW;
	GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
	GPIO_InitStructure.Pull = GPIO_PULLUP;
	HAL_GPIO_Init(GPIOB, &GPIO_InitStructure);
	
	GPIO_InitStructure.Pin = GPIO_PIN_3  | GPIO_PIN_4 | GPIO_PIN_5  | GPIO_PIN_6;
	GPIO_InitStructure.Speed = GPIO_SPEED_FREQ_LOW;
	GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
	GPIO_InitStructure.Pull = GPIO_PULLUP;
	HAL_GPIO_Init(GPIOE, &GPIO_InitStructure);
}

//-----------------------------------------------------------------
// void ADS8361_Init(void)
//-----------------------------------------------------------------
// 
// 函数功能: ADS8361引脚配置函数
// 入口参数: 无 
// 返 回 值: 无
// 注意事项: 无
//
//-----------------------------------------------------------------
void ADS8361_Init(void)
{
	GPIO_ADS8361_Configuration();
	
	ADS8361_M0 = 1;
	ADS8361_M1 = 1;
	ADS8361_A0 = 0;
	ADS8361_CS = 1;	
}

//-----------------------------------------------------------------
// void ADS8361_Read_Data_Mode4(uint16_t *Data_A, uint16_t *Data_B)
//-----------------------------------------------------------------
// 
// 函数功能: 读取通道数据（模式：M0=1, M1=1, A=0）
// 入口参数: Data_A：通道A读取的数据
//					 Data_B：通道B读取的数据
// 返 回 值: 无
// 注意事项: 无
//
//-----------------------------------------------------------------
void ADS8361_Read_Data_Mode4(uint16_t *Data_A, uint16_t *Data_B)
{
	uint8_t i,j; 	
	uint16_t DAT = 0;
	uint16_t CH = 0;
	uint16_t AB = 0;

	ADS8361_CS = 0;
	for(j=0; j<4; j++)
	{
		DAT = 0;
		for(i=0; i<20; i++)
		{
			ADS8361_CLK = 1;
			if(i == 0)
			{
				ADS8361_RD_CONVST = 1;
				ADS8361_M0 = 1;
				ADS8361_M1 = 1;
				ADS8361_A0 = 0;
				ADS8361_CLK = 0;
				__NOP();
			}
			else if(i == 1)
			{
				ADS8361_RD_CONVST = 0;
				ADS8361_CLK = 0;
				CH = (uint16_t)(HAL_GPIO_ReadPin(GPIOB,GPIO_PIN_6));
			}
			else if(i == 2)
			{
				ADS8361_CLK = 0;
				AB = (uint16_t)(HAL_GPIO_ReadPin(GPIOB,GPIO_PIN_6));
			}
			else if(i < 19)
			{
				ADS8361_CLK = 0;
				DAT = DAT << 1;

				if(HAL_GPIO_ReadPin(GPIOB,GPIO_PIN_6) == GPIO_PIN_SET)
					DAT++;

			}
			else
			{
				ADS8361_CLK = 0;
				__NOP();
			}
		}
		if((CH == 0) && (AB == 0))
			Data_A[0] = (uint16_t)DAT;
		else if((CH == 0) && (AB == 1))
			Data_B[0] = (uint16_t)DAT;
		else if((CH == 1) && (AB == 0))
			Data_A[1] = (uint16_t)DAT;
		else if((CH == 1) && (AB == 1))
			Data_B[1] = (uint16_t)DAT;
	}
	ADS8361_CS = 1;	
}

//-----------------------------------------------------------------
// void ADS8361_Read_Data_Mode3(uint16_t *Data_A, uint16_t *Data_B)
//-----------------------------------------------------------------
// 
// 函数功能: 读取通道数据（模式：M0=1, M1=0, A=0）
// 入口参数: Data_A：通道A读取的数据
//					 Data_B：通道B读取的数据
// 返 回 值: 无
// 注意事项: 无
//
//-----------------------------------------------------------------
void ADS8361_Read_Data_Mode3(uint16_t *Data_A, uint16_t *Data_B)
{
	uint8_t i,j; 	
	uint16_t DAT_A = 0;
	uint16_t DAT_B = 0;
	uint16_t CH = 0;

	ADS8361_CS = 0;
	for(j=0; j<2; j++)
	{
		DAT_A = 0;
		DAT_B = 0;
		for(i=0; i<20; i++)
		{
			ADS8361_CLK = 1;
			if(i == 0)
			{
				ADS8361_RD_CONVST = 1;
				ADS8361_M0 = 1;
				ADS8361_M1 = 0;
				ADS8361_A0 = 0;
				ADS8361_CLK = 0;
				__NOP();
			}
			else if(i == 1)
			{
				ADS8361_RD_CONVST = 0;
				ADS8361_CLK = 0;
				CH = (uint16_t)(HAL_GPIO_ReadPin(GPIOB,GPIO_PIN_6));
			}
			else if(i == 2)
			{
				ADS8361_CLK = 0;
				__NOP();
			}
			else if(i < 19)
			{
				ADS8361_CLK = 0;
				DAT_A = DAT_A << 1;
				DAT_B = DAT_B << 1;

				if(HAL_GPIO_ReadPin(GPIOB,GPIO_PIN_6) == GPIO_PIN_SET)
					DAT_A++;
				if(HAL_GPIO_ReadPin(GPIOB,GPIO_PIN_7) == GPIO_PIN_SET)
					DAT_B++;
			}
			else
			{
				ADS8361_CLK = 0;
				__NOP();
			}
		}
		if(CH == 0)
		{
			Data_A[0] = (uint16_t)DAT_A;
			Data_B[0] = (uint16_t)DAT_B;
		}
		else
		{
			Data_A[1] = (uint16_t)DAT_A;
			Data_B[1] = (uint16_t)DAT_B;
		}
	}
	ADS8361_CS = 1;	
}
