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
// 调试工具: 凌智STM32F429+CycloneIV电子系统设计开发板、LZE_ST_LINK2、ADS8361模块
// 说    明: 
//    
//-----------------------------------------------------------------
#ifndef _ADS8361_H
#define _ADS8361_H
#include "stm32f429_winner.h"

//-----------------------------------------------------------------
// 引脚配置
//-----------------------------------------------------------------
#define CLK_L 	 		  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5,  GPIO_PIN_RESET)
#define CLK_H 	 		  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5,  GPIO_PIN_SET)
#define CS_L 	 		  	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_RESET)
#define CS_H 	 		  	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET)
#define RD_CONVST_L 	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET)
#define RD_CONVST_H 	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_SET)
#define A0_L 	 		  	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_RESET)
#define A0_H 	 		  	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_SET)
#define M0_L 	 		  	HAL_GPIO_WritePin(GPIOC, GPIO_PIN_5, GPIO_PIN_RESET)
#define M0_H 	 		  	HAL_GPIO_WritePin(GPIOC, GPIO_PIN_5, GPIO_PIN_SET)
#define M1_L 	 		  	HAL_GPIO_WritePin(GPIOC, GPIO_PIN_4, GPIO_PIN_RESET)
#define M1_H 	 		  	HAL_GPIO_WritePin(GPIOC, GPIO_PIN_4, GPIO_PIN_SET)

//-----------------------------------------------------------------
// 外部函数声明
//-----------------------------------------------------------------
extern void GPIO_ADS8361_Configuration(void);
extern void ADS8361_Init(void);
extern void ADS8361_Read_Data_Mode4(uint16_t *Data_A, uint16_t *Data_B);
extern void ADS8361_Read_Data_Mode3(uint16_t *Data_A, uint16_t *Data_B);

#endif
//-----------------------------------------------------------------
// End Of File
//-----------------------------------------------------------------
