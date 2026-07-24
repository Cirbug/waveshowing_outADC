#ifndef __TOUCH_H                  /* 防止触摸头文件重复包含。 */
#define __TOUCH_H                  /* 定义头文件保护宏。 */

#include "main.h"                 /* 使用 STM32 HAL 的 GPIO 和内核寄存器定义。 */
#include <stdint.h>                /* 使用固定宽度整数类型。 */

/* 一次触摸扫描得到的屏幕坐标、原始值和按下状态。 */
typedef struct
{
  uint8_t pressed;                 /* 1 表示按下，0 表示松开。 */
  uint16_t x;                      /* 校准并映射后的屏幕横坐标。 */
  uint16_t y;                      /* 校准并映射后的屏幕纵坐标。 */
  uint16_t raw_x;                  /* 触摸控制器输出的原始横向 ADC 值。 */
  uint16_t raw_y;                  /* 触摸控制器输出的原始纵向 ADC 值。 */
} TouchState;

void Touch_Init(void);             /* 初始化软件 SPI 所用 GPIO。 */
uint8_t Touch_Scan(TouchState *state); /* 扫描并更新状态，按下返回 1。 */

#endif /* __TOUCH_H：结束头文件保护。 */
