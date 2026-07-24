#include "touch.h" /* 触摸状态结构、公开接口和 STM32 HAL 定义。 */
#include "lcd.h"   /* 使用 LCD 宽高和当前横竖屏方向。 */

#define TOUCH_PEN_PORT GPIOB      /* PEN 中断/按下检测信号所在端口。 */
#define TOUCH_PEN_PIN GPIO_PIN_1  /* PEN 低电平表示触摸按下。 */
#define TOUCH_CS_PORT GPIOC       /* 触摸控制器片选端口。 */
#define TOUCH_CS_PIN GPIO_PIN_13  /* CS 低电平时允许与控制器通信。 */
#define TOUCH_MISO_PORT GPIOB     /* 软件 SPI 数据输入端口。 */
#define TOUCH_MISO_PIN GPIO_PIN_2 /* 控制器向 MCU 返回 ADC 数据。 */
#define TOUCH_MOSI_PORT GPIOF     /* 软件 SPI 数据输出端口。 */
#define TOUCH_MOSI_PIN GPIO_PIN_11 /* MCU 向控制器发送命令。 */
#define TOUCH_CLK_PORT GPIOB      /* 软件 SPI 时钟端口。 */
#define TOUCH_CLK_PIN GPIO_PIN_0  /* MCU 手工翻转该引脚产生时钟。 */

#define TOUCH_READ_TIMES 5U /* 每个坐标连续读取 5 次，用于排序滤波。 */
#define TOUCH_LOST_VAL 1U   /* 排序后丢弃一个最小值和一个最大值。 */
#define TOUCH_ERR_RANGE 80U /* 两组滤波结果相差过大时判定本次无效。 */

/* 这里是默认粗略校准值。若坐标偏差大，后续按你的屏实测 raw 值再精调。 */
#define TOUCH_RAW_X_MIN 200U  /* 屏幕 x 最小端对应的原始 ADC 值。 */
#define TOUCH_RAW_X_MAX 3900U /* 屏幕 x 最大端对应的原始 ADC 值。 */
#define TOUCH_RAW_Y_MIN 200U  /* 屏幕 y 最小端对应的原始 ADC 值。 */
#define TOUCH_RAW_Y_MAX 3900U /* 屏幕 y 最大端对应的原始 ADC 值。 */
#define TOUCH_INVERT_X 0U     /* 设为 1 可反转横坐标方向。 */
#define TOUCH_INVERT_Y 0U     /* 设为 1 可反转纵坐标方向。 */

/* 以下宏把软件 SPI 操作封装成接近普通 SPI 信号名的形式。 */
#define TOUCH_MOSI_WRITE(x) HAL_GPIO_WritePin(TOUCH_MOSI_PORT, TOUCH_MOSI_PIN, (x) ? GPIO_PIN_SET : GPIO_PIN_RESET)
#define TOUCH_CLK_WRITE(x) HAL_GPIO_WritePin(TOUCH_CLK_PORT, TOUCH_CLK_PIN, (x) ? GPIO_PIN_SET : GPIO_PIN_RESET)
#define TOUCH_CS_WRITE(x) HAL_GPIO_WritePin(TOUCH_CS_PORT, TOUCH_CS_PIN, (x) ? GPIO_PIN_SET : GPIO_PIN_RESET)
#define TOUCH_PEN_READ() (HAL_GPIO_ReadPin(TOUCH_PEN_PORT, TOUCH_PEN_PIN) == GPIO_PIN_RESET)
#define TOUCH_MISO_READ() (HAL_GPIO_ReadPin(TOUCH_MISO_PORT, TOUCH_MISO_PIN) == GPIO_PIN_SET)

static void Touch_DelayUs(uint32_t us);
static void Touch_WriteByte(uint8_t data);
static uint16_t Touch_ReadAd(uint8_t cmd);
static uint16_t Touch_ReadFiltered(uint8_t cmd);
static uint8_t Touch_ReadRaw(uint16_t *raw_x, uint16_t *raw_y);
static uint16_t Touch_MapToScreen(uint16_t raw, uint16_t raw_min, uint16_t raw_max, uint16_t screen_max, uint8_t invert);

void Touch_Init(void)
{
  GPIO_InitTypeDef gpio = {0}; /* 先将 HAL GPIO 配置结构全部清零。 */

  __HAL_RCC_GPIOB_CLK_ENABLE(); /* PEN、MISO、CLK 位于 GPIOB。 */
  __HAL_RCC_GPIOC_CLK_ENABLE(); /* CS 位于 GPIOC。 */
  __HAL_RCC_GPIOF_CLK_ENABLE(); /* MOSI 位于 GPIOF。 */

  gpio.Pin = TOUCH_PEN_PIN;             /* 选择 PEN 引脚。 */
  gpio.Mode = GPIO_MODE_INPUT;          /* PEN 只由 MCU 读取。 */
  gpio.Pull = GPIO_PULLUP;              /* 未触摸时保持稳定高电平。 */
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;    /* 输入模式下速度字段影响不大。 */
  HAL_GPIO_Init(TOUCH_PEN_PORT, &gpio); /* 应用 PEN 配置。 */

  gpio.Pin = TOUCH_MISO_PIN;             /* 选择软件 SPI 输入引脚。 */
  gpio.Mode = GPIO_MODE_INPUT;           /* MISO 由触摸控制器驱动。 */
  gpio.Pull = GPIO_PULLUP;               /* 空闲时避免输入悬空。 */
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;     /* 保持配置结构字段完整。 */
  HAL_GPIO_Init(TOUCH_MISO_PORT, &gpio); /* 应用 MISO 配置。 */

  gpio.Pin = TOUCH_CS_PIN;               /* 选择控制器片选引脚。 */
  gpio.Mode = GPIO_MODE_OUTPUT_PP;       /* 使用推挽输出高低电平。 */
  gpio.Pull = GPIO_PULLUP;               /* 复位阶段倾向保持不选中。 */
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;     /* 支持快速软件 SPI 边沿。 */
  HAL_GPIO_Init(TOUCH_CS_PORT, &gpio);   /* 应用 CS 配置。 */

  gpio.Pin = TOUCH_MOSI_PIN;             /* 选择命令数据输出引脚。 */
  gpio.Mode = GPIO_MODE_OUTPUT_PP;       /* 使用推挽输出。 */
  gpio.Pull = GPIO_PULLUP;               /* 空闲时保持高电平倾向。 */
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;     /* 支持快速翻转。 */
  HAL_GPIO_Init(TOUCH_MOSI_PORT, &gpio); /* 应用 MOSI 配置。 */

  gpio.Pin = TOUCH_CLK_PIN;             /* 选择软件 SPI 时钟引脚。 */
  gpio.Mode = GPIO_MODE_OUTPUT_PP;      /* 时钟由 MCU 推挽输出。 */
  gpio.Pull = GPIO_PULLUP;              /* 空闲电平为高。 */
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;    /* 允许较快时钟边沿。 */
  HAL_GPIO_Init(TOUCH_CLK_PORT, &gpio); /* 应用 CLK 配置。 */

  TOUCH_CS_WRITE(1);   /* 拉高片选，结束/禁止通信。 */
  TOUCH_CLK_WRITE(1);  /* 设置 SPI 空闲时钟为高。 */
  TOUCH_MOSI_WRITE(1); /* 设置数据线空闲状态为高。 */
}

uint8_t Touch_Scan(TouchState *state)
{
  uint16_t raw_x; /* 暂存控制器返回的横向原始 ADC 值。 */
  uint16_t raw_y; /* 暂存控制器返回的纵向原始 ADC 值。 */

  if (state == NULL) /* 防止调用者传入空指针。 */
  {
    return 0U; /* 没有保存结果的位置，直接报告未按下。 */
  }

  if (!TOUCH_PEN_READ()) /* PEN 不是低电平，当前没有触摸。 */
  {
    state->pressed = 0U; /* 清除上一次按下状态。 */
    return 0U;           /* 通知调用者当前未按下。 */
  }

  if (Touch_ReadRaw(&raw_x, &raw_y) == 0U) /* 读取或一致性检查失败。 */
  {
    return state->pressed; /* 保留上次稳定状态，降低短时抖动影响。 */
  }

  state->raw_x = raw_x; /* 保存原始值，方便后续校准。 */
  state->raw_y = raw_y; /* 保存原始值，方便后续校准。 */
  /* 把原始 x 值线性映射到 0..屏幕宽度-1。 */
  state->x = Touch_MapToScreen(raw_x, TOUCH_RAW_X_MIN, TOUCH_RAW_X_MAX, lcddev.width - 1U, TOUCH_INVERT_X);
  /* 把原始 y 值线性映射到 0..屏幕高度-1。 */
  state->y = Touch_MapToScreen(raw_y, TOUCH_RAW_Y_MIN, TOUCH_RAW_Y_MAX, lcddev.height - 1U, TOUCH_INVERT_Y);
  state->pressed = 1U; /* 坐标有效，标记为按下。 */

  return 1U; /* 通知调用者本次获得了有效触摸。 */
}

static void Touch_DelayUs(uint32_t us)
{
  uint32_t cycles_per_us = SystemCoreClock / 1000000U; /* 一微秒包含的 CPU 周期数。 */
  uint32_t start;                                      /* 记录延时起点计数。 */
  uint32_t ticks = us * cycles_per_us;                 /* 目标微秒数换算成周期数。 */

  /* DWT 未开放时，先使能调试跟踪模块。 */
  if ((CoreDebug->DEMCR & CoreDebug_DEMCR_TRCENA_Msk) == 0U)
  {
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; /* 打开 DWT 所属跟踪单元。 */
  }

  /* 周期计数器未运行时，将它清零并启动。 */
  if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0U)
  {
    DWT->CYCCNT = 0U;                       /* 清除旧计数。 */
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;    /* 允许每个 CPU 周期自动加一。 */
  }

  start = DWT->CYCCNT; /* 保存开始时的周期计数。 */
  while ((DWT->CYCCNT - start) < ticks) /* 忙等待到目标周期数。 */
  {
    /* 空循环用于产生短微秒延时。 */
  }
}

static void Touch_WriteByte(uint8_t data)
{
  for (uint8_t i = 0U; i < 8U; ++i) /* 一个字节从最高位开始发送 8 位。 */
  {
    TOUCH_MOSI_WRITE((data & 0x80U) != 0U); /* 把当前最高位输出到 MOSI。 */
    data <<= 1U;                            /* 下一位移动到最高位。 */
    TOUCH_CLK_WRITE(0);                     /* 产生时钟低电平。 */
    Touch_DelayUs(1U);                      /* 保证数据建立时间。 */
    TOUCH_CLK_WRITE(1);                     /* 上升沿让控制器锁存该位。 */
  }
}

static uint16_t Touch_ReadAd(uint8_t cmd)
{
  uint16_t value = 0U; /* 用移位方式组装控制器返回的 16 位数据。 */

  TOUCH_CLK_WRITE(0);  /* 开始传输前拉低时钟。 */
  TOUCH_MOSI_WRITE(0); /* 先给数据线一个确定电平。 */
  TOUCH_CS_WRITE(0);   /* 拉低片选，选中触摸控制器。 */
  Touch_WriteByte(cmd); /* 发送选择 X 或 Y 通道的控制字。 */
  Touch_DelayUs(6U);   /* 等待内部 ADC 完成转换。 */

  TOUCH_CLK_WRITE(0);  /* 产生读取前的同步时钟。 */
  Touch_DelayUs(1U);   /* 保持半个时钟周期。 */
  TOUCH_CLK_WRITE(1);  /* 拉高时钟。 */
  Touch_DelayUs(1U);   /* 再保持半个时钟周期。 */
  TOUCH_CLK_WRITE(0);  /* 回到低电平准备逐位读取。 */

  for (uint8_t i = 0U; i < 16U; ++i) /* 控制器串行返回 16 个时钟位。 */
  {
    value <<= 1U;        /* 给即将读入的新位腾出最低位。 */
    TOUCH_CLK_WRITE(0);  /* 拉低时钟。 */
    Touch_DelayUs(1U);   /* 等待 MISO 数据稳定。 */
    TOUCH_CLK_WRITE(1);  /* 在高电平阶段采样。 */
    if (TOUCH_MISO_READ()) /* MISO 为高则最低位置 1。 */
    {
      value++; /* 前面已左移，直接加一等价于置最低位。 */
    }
  }

  TOUCH_CS_WRITE(1);   /* 拉高片选，结束本次传输。 */
  return value >> 4U;  /* 控制器有效结果是 12 位，丢弃末尾 4 个空位。 */
}

static uint16_t Touch_ReadFiltered(uint8_t cmd)
{
  uint16_t buf[TOUCH_READ_TIMES]; /* 保存同一坐标的 5 次原始读取。 */
  uint32_t sum = 0U;              /* 使用 32 位累加，避免加法溢出。 */

  for (uint8_t i = 0U; i < TOUCH_READ_TIMES; ++i) /* 连续采集指定次数。 */
  {
    buf[i] = Touch_ReadAd(cmd); /* 每次使用同一个 X/Y 通道命令。 */
  }

  for (uint8_t i = 0U; i < (TOUCH_READ_TIMES - 1U); ++i) /* 简单选择/冒泡排序外层。 */
  {
    for (uint8_t j = (uint8_t)(i + 1U); j < TOUCH_READ_TIMES; ++j) /* 比较剩余元素。 */
    {
      if (buf[i] > buf[j]) /* 小值放到数组前面。 */
      {
        uint16_t temp = buf[i]; /* 暂存前一个值。 */
        buf[i] = buf[j];        /* 较小值移到前面。 */
        buf[j] = temp;          /* 原值放到后面位置。 */
      }
    }
  }

  /* 丢掉排序后最小和最大的异常点，只累加中间三项。 */
  for (uint8_t i = TOUCH_LOST_VAL; i < (TOUCH_READ_TIMES - TOUCH_LOST_VAL); ++i)
  {
    sum += buf[i]; /* 累加保留下来的稳定样本。 */
  }

  /* 用保留样本数量求平均值，得到一次滤波坐标。 */
  return (uint16_t)(sum / (TOUCH_READ_TIMES - 2U * TOUCH_LOST_VAL));
}

static uint8_t Touch_ReadRaw(uint16_t *raw_x, uint16_t *raw_y)
{
  uint16_t x1; /* 第一组滤波后的横坐标。 */
  uint16_t y1; /* 第一组滤波后的纵坐标。 */
  uint16_t x2; /* 第二组滤波后的横坐标。 */
  uint16_t y2; /* 第二组滤波后的纵坐标。 */

  if (lcddev.dir != 0U) /* 横屏时控制器 X/Y 命令按当前接线对应读取。 */
  {
    x1 = Touch_ReadFiltered(0x90U); /* 第一次读取横向通道。 */
    y1 = Touch_ReadFiltered(0xD0U); /* 第一次读取纵向通道。 */
    x2 = Touch_ReadFiltered(0x90U); /* 第二次读取横向通道。 */
    y2 = Touch_ReadFiltered(0xD0U); /* 第二次读取纵向通道。 */
  }
  else
  {
    x1 = Touch_ReadFiltered(0xD0U); /* 竖屏时交换物理通道作为横坐标。 */
    y1 = Touch_ReadFiltered(0x90U); /* 竖屏时交换物理通道作为纵坐标。 */
    x2 = Touch_ReadFiltered(0xD0U); /* 再读一次横坐标用于一致性检查。 */
    y2 = Touch_ReadFiltered(0x90U); /* 再读一次纵坐标用于一致性检查。 */
  }

  /* 两次横坐标差值过大，说明触摸在抖动或已经松开。 */
  if (((x1 > x2) ? (x1 - x2) : (x2 - x1)) > TOUCH_ERR_RANGE)
  {
    return 0U; /* 丢弃本次不稳定数据。 */
  }

  /* 两次纵坐标也必须足够接近。 */
  if (((y1 > y2) ? (y1 - y2) : (y2 - y1)) > TOUCH_ERR_RANGE)
  {
    return 0U; /* 丢弃本次不稳定数据。 */
  }

  *raw_x = (uint16_t)((x1 + x2) / 2U); /* 两组稳定横坐标再次取平均。 */
  *raw_y = (uint16_t)((y1 + y2) / 2U); /* 两组稳定纵坐标再次取平均。 */
  return 1U;                            /* 通知上层原始坐标有效。 */
}

static uint16_t Touch_MapToScreen(uint16_t raw, uint16_t raw_min, uint16_t raw_max, uint16_t screen_max, uint8_t invert)
{
  uint32_t value; /* 用 32 位完成乘法，避免 16 位中间结果溢出。 */

  if (raw <= raw_min) /* 原始值落在校准下限之外。 */
  {
    value = 0U; /* 将坐标钳位到屏幕起点。 */
  }
  else if (raw >= raw_max) /* 原始值落在校准上限之外。 */
  {
    value = screen_max; /* 将坐标钳位到屏幕终点。 */
  }
  else
  {
    /* 在校准最小值和最大值之间做整数线性插值。 */
    value = ((uint32_t)(raw - raw_min) * screen_max) / (raw_max - raw_min);
  }

  if (invert != 0U) /* 某些屏幕贴合方向会导致坐标方向相反。 */
  {
    value = screen_max - value; /* 围绕屏幕中点翻转坐标。 */
  }

  return (uint16_t)value; /* 钳位后一定在 16 位屏幕坐标范围内。 */
}
