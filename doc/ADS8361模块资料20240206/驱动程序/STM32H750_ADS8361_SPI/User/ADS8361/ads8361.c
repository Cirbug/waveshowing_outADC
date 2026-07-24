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
// 调试工具: 凌智STM32H750核心板、LZE_ST_LINK2、ADS8361模块
// 说    明: 
//    
//-----------------------------------------------------------------

//-----------------------------------------------------------------
// 头文件包含
//-----------------------------------------------------------------
#include "ads8361.h"
#include "delay.h"
#include "spi.h"	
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
	
	GPIO_InitStructure.Pin = GPIO_PIN_8  | GPIO_PIN_9  | 
													 GPIO_PIN_10 | GPIO_PIN_11;
	GPIO_InitStructure.Speed = GPIO_SPEED_FREQ_LOW;
	GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
	GPIO_InitStructure.Pull = GPIO_PULLUP;
	HAL_GPIO_Init(GPIOB, &GPIO_InitStructure);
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
	SPI2_Init();
	
	M0_H;
	M1_H;
	A0_L;
	CS_H;
}

//-----------------------------------------------------------------
// void ADS8361_Read_Data(uint16_t *Data_A, uint16_t *Data_B)
//-----------------------------------------------------------------
// 
// 函数功能: 读取通道数据
// 入口参数: Data_A：通道A读取的数据
//					 Data_B：通道B读取的数据
// 返 回 值: 无
// 注意事项: 无
//
//-----------------------------------------------------------------
void ADS8361_Read_Data(uint16_t *Data_A, uint16_t *Data_B)
{
	uint8_t  i, CH, AB;
	uint32_t Rxdata[4];
	uint32_t TxData[4] = {0x00080000, 0x00080000, 0x00080000, 0x00080000};
	
	CS_L;
	HAL_SPI_TransmitReceive(&SPI_Handler,(uint8_t *)&TxData,(uint8_t *)&Rxdata,4, 1000);  
	CS_H;	
	
	for(i=0; i<4; i++)
	{
		CH = (Rxdata[i]>>18)&0x00000001;
		AB = (Rxdata[i]>>17)&0x00000001;
		if((CH == 0) && (AB == 0))
			Data_A[0] = (Rxdata[i] >> 1) & 0x0000FFFF;
		else if((CH == 0) && (AB == 1))
			Data_B[0] = (Rxdata[i] >> 1) & 0x0000FFFF;
		else if((CH == 1) && (AB == 0))
			Data_A[1] = (Rxdata[i] >> 1) & 0x0000FFFF;
		else if((CH == 1) && (AB == 1))
			Data_B[1] = (Rxdata[i] >> 1) & 0x0000FFFF;
	}
}
