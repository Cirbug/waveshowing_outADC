#include "app.h"               /* 本业务模块对 FreeRTOS 任务公开的接口。 */

#include "adc.h"               /* ADC1、ADC2 句柄。 */
#include "dac.h"               /* 双通道 DAC 句柄。 */
#include "lcd.h"               /* LCD 初始化和基础绘图 API。 */
#include "main.h"              /* HAL 类型、引脚定义和 Error_Handler。 */
#include "tim.h"               /* TIM5 输入捕获句柄。 */
#include "touch.h"             /* 电阻触摸屏扫描接口。 */
#include "usart.h"             /* USART1 句柄，用于发送 VOFA 数据。 */

#include "spectrum_analyzer.h" /* 256 点 CMSIS-DSP FFT 分析模块。 */

#include <stdio.h>              /* snprintf 用于拼接串口文本。 */

#define VOFA_SEND_PERIOD_MS 2U     /* 每 2 ms 保存样本并发送一次 VOFA 数据。 */
#define LCD_REFRESH_PERIOD_MS 100U /* 每 100 ms 重画 LCD，避免刷新过于频繁。 */
#define LCD_WAVE_POINTS 304U       /* 时域波形缓冲点数，也对应横向像素数。 */
#define LCD_WAVE_LEFT 8U           /* 两个图框左边界的 x 坐标。 */
#define LCD_WAVE_WIDTH LCD_WAVE_POINTS /* 图框宽度和样本点数保持一致。 */
#define LCD_ADC1_TOP 80U           /* ADC1 时域图框顶部 y 坐标。 */
#define LCD_WAVE_HEIGHT 56U        /* 时域图框高度。 */
#define LCD_FFT_TOP 168U           /* FFT 图框顶部 y 坐标。 */
#define LCD_FFT_HEIGHT 56U         /* FFT 图框高度。 */
#define FFT_SAMPLE_RATE_HZ (1000U / VOFA_SEND_PERIOD_MS) /* 2 ms 对应标称 500 Hz。 */
#define ADC_MAX_CODE 4095U         /* 12 位 ADC 的最大数字量。 */
#define TIM5_COUNTER_HZ 1000000U   /* TIM5 输入捕获计数器每秒计数一百万次。 */
#define FREQ_TIMEOUT_MS 1000U      /* 一秒没有边沿便认为信号已经停止。 */
#define ADC_FREQ_LOW_THRESHOLD 1900U  /* 低阈值用于重新允许下一次过零检测。 */
#define ADC_FREQ_HIGH_THRESHOLD 2200U /* 高阈值用于确认一次有效上升沿。 */

/* 保存一路 ADC 软件测频所需的状态。 */
typedef struct
{
  uint8_t armed;                  /* 为 1 表示已经低于低阈值，允许检测上升沿。 */
  uint32_t last_cross_tick;       /* 上一次有效上升沿的毫秒时间。 */
  uint32_t frequency_hz;          /* 最近一次周期换算得到的频率。 */
} AdcFreqMeter;

static uint16_t adc1_value;                         /* 最近一次有效的 ADC1 值。 */
static uint16_t adc2_value;                         /* 最近一次有效的 ADC2 值。 */
static uint16_t lcd_adc1_wave[LCD_WAVE_POINTS];     /* LCD 时域曲线环形缓冲区。 */
static uint16_t lcd_wave_index;                     /* 下一次写入时域缓冲的位置。 */
static uint16_t lcd_wave_count;                     /* 当前有效时域点数。 */
static uint16_t lcd_wave_previous_y[LCD_WAVE_POINTS]; /* 上一帧曲线的纵坐标，用于无闪烁擦除。 */
static uint16_t lcd_wave_previous_count;            /* 上一帧实际画出的时域点数。 */
static uint16_t fft_previous_y[SPECTRUM_BIN_COUNT]; /* 上一帧各频谱柱顶的纵坐标。 */
static uint8_t fft_previous_valid;                  /* 是否存在一帧需要擦除的频谱。 */
static volatile uint32_t frequency_hz;              /* TIM5 中断计算的 PA1 频率。 */
static volatile uint32_t frequency_last_capture_tick; /* 最近捕获边沿的系统时间。 */
static uint32_t tim5_last_capture;                  /* TIM5 上一次捕获寄存器值。 */
static uint8_t tim5_capture_ready;                  /* 是否已经获得首个捕获值。 */
static AdcFreqMeter adc1_freq_meter = {1U, 0U, 0U}; /* ADC1 软件测频初始状态。 */
static AdcFreqMeter adc2_freq_meter = {1U, 0U, 0U}; /* ADC2 软件测频初始状态。 */
static TouchState touch_state;                      /* 最近一次触摸位置和按下状态。 */

static void AdcDacVofa_Start(void);
static uint16_t ReadAdcValue(ADC_HandleTypeDef *hadc, uint16_t previous_value);
static uint32_t AdcFreq_Update(AdcFreqMeter *meter, uint16_t sample, uint32_t now);
static void UpdateDacOutputs(uint16_t value1, uint16_t value2);
static void Vofa_SendSamples(uint16_t value1, uint16_t value2, uint32_t pa1_freq,
                            uint32_t adc1_freq, uint32_t adc2_freq);
static void LcdDisplay_Init(void);
static void LcdDisplay_Update(uint32_t now, uint16_t value1, uint16_t value2,
                             uint32_t pa1_freq, uint32_t adc1_freq, uint32_t adc2_freq);
static void LcdPushSamples(uint16_t value1, uint32_t now);
static void LcdDrawStatic(void);
static void LcdDrawValues(uint16_t value1, uint16_t value2, uint32_t pa1_freq,
                          uint32_t adc1_freq, uint32_t adc2_freq);
static void LcdDrawFrequency(uint16_t x, uint16_t y, uint32_t freq);
static void LcdDrawSignedValue(uint16_t x, uint16_t y, int32_t value);
static void LcdDrawWaveFrame(uint16_t top, const char *label, uint16_t color);
static void LcdDrawWaveform(uint16_t top, const uint16_t *samples, uint16_t color);
static uint16_t LcdAdcToY(uint16_t value, uint16_t top);
static void LcdDrawFft(uint16_t top);

void App_Init(void)
{
  SpectrumAnalyzer_Init(FFT_SAMPLE_RATE_HZ); /* 生成汉宁窗并清空 FFT 状态。 */
  LcdDisplay_Init();                        /* 初始化 LCD 并画出静态界面。 */
  Touch_Init();                             /* 配置触摸屏的软件 SPI 引脚。 */
  AdcDacVofa_Start();                       /* 启动两个 DAC 通道。 */

  if (HAL_TIM_IC_Start_IT(&htim5, TIM_CHANNEL_2) != HAL_OK) /* 开启 PA1 输入捕获中断。 */
  {
    Error_Handler(); /* 外设启动失败时停机，便于调试发现问题。 */
  }
}

void App_TaskStep(void)
{
  static uint32_t last_vofa_tick;  /* 上一次保存/发送样本的时间。 */
  static uint32_t last_touch_tick; /* 上一次扫描触摸屏的时间。 */
  uint32_t now = HAL_GetTick();    /* 读取从启动开始累计的毫秒数。 */
  uint32_t pa1_freq = frequency_hz; /* 快照中断更新的共享频率值。 */

  if ((now - frequency_last_capture_tick) > FREQ_TIMEOUT_MS) /* 判断 PA1 是否停止跳变。 */
  {
    pa1_freq = 0U;    /* 本轮显示和发送值归零。 */
    frequency_hz = 0U; /* 同时清除中断共享状态。 */
  }

  adc1_value = ReadAdcValue(&hadc1, adc1_value); /* 读取 PA2，失败时保留旧值。 */
  adc2_value = ReadAdcValue(&hadc2, adc2_value); /* 读取 PA3，失败时保留旧值。 */

  uint32_t adc1_freq = AdcFreq_Update(&adc1_freq_meter, adc1_value, now); /* 阈值法测 ADC1。 */
  uint32_t adc2_freq = AdcFreq_Update(&adc2_freq_meter, adc2_value, now); /* 阈值法测 ADC2。 */

  if ((now - last_touch_tick) >= 20U) /* 触摸屏采用 50 Hz 扫描率。 */
  {
    last_touch_tick = now;             /* 记录本次扫描时刻。 */
    (void)Touch_Scan(&touch_state);    /* 更新触摸坐标，忽略重复的返回状态。 */
  }

  UpdateDacOutputs(adc1_value, adc2_value); /* ADC1/2 原样回送到 DAC1/2。 */
  /* 函数内部自己判断是否到达 100 ms，因此每轮调用不会每轮重画。 */
  LcdDisplay_Update(now, adc1_value, adc2_value, pa1_freq, adc1_freq, adc2_freq);

  if ((now - last_vofa_tick) >= VOFA_SEND_PERIOD_MS) /* 到达 2 ms 采样/发送周期。 */
  {
    last_vofa_tick = now; /* 用当前时刻作为下一周期的基准。 */
    LcdPushSamples(adc1_value, now); /* 保存 ADC1 时域点并送入 FFT 模块。 */
    Vofa_SendSamples(adc1_value, adc2_value, pa1_freq, adc1_freq, adc2_freq);
  }
}

static void AdcDacVofa_Start(void)
{
  if (HAL_DAC_Start(&hdac, DAC_CHANNEL_1) != HAL_OK) /* 使能 PA4 的 DAC 通道 1。 */
  {
    Error_Handler(); /* DAC1 启动失败后进入统一错误处理。 */
  }

  if (HAL_DAC_Start(&hdac, DAC_CHANNEL_2) != HAL_OK) /* 使能 PA5 的 DAC 通道 2。 */
  {
    Error_Handler(); /* DAC2 启动失败后进入统一错误处理。 */
  }
}

static uint16_t ReadAdcValue(ADC_HandleTypeDef *hadc, uint16_t previous_value)
{
  (void)HAL_ADC_Stop(hadc);                 /* 保证本次转换从干净的停止状态开始。 */
  __HAL_ADC_CLEAR_FLAG(hadc, ADC_FLAG_OVR); /* 清除可能残留的 ADC 溢出标志。 */

  if (HAL_ADC_Start(hadc) != HAL_OK) /* 启动一次软件触发 ADC 转换。 */
  {
    return previous_value;          /* 启动失败时保留上次有效值，避免界面突变。 */
  }

  if (HAL_ADC_PollForConversion(hadc, 10U) != HAL_OK) /* 最多等待转换完成 10 ms。 */
  {
    (void)HAL_ADC_Stop(hadc); /* 超时后停止当前 ADC。 */
    return previous_value;    /* 仍返回上次有效值。 */
  }

  uint16_t value = (uint16_t)HAL_ADC_GetValue(hadc); /* 读取 12 位转换结果。 */
  (void)HAL_ADC_Stop(hadc);                          /* 本次单次转换完成后停止 ADC。 */
  return value;                                      /* 把新采样值交给调用者。 */
}

static uint32_t AdcFreq_Update(AdcFreqMeter *meter, uint16_t sample, uint32_t now)
{
  if (sample <= ADC_FREQ_LOW_THRESHOLD) /* 信号已经回落到低阈值以下。 */
  {
    meter->armed = 1U; /* 允许后续高阈值穿越被识别为新的上升沿。 */
  }

  /* 必须先到过低阈值，再到高阈值，迟滞可抑制阈值附近噪声。 */
  if ((meter->armed != 0U) && (sample >= ADC_FREQ_HIGH_THRESHOLD))
  {
    if (meter->last_cross_tick != 0U) /* 首个上升沿只能建立起始时间，不能算周期。 */
    {
      uint32_t period_ms = now - meter->last_cross_tick; /* 两个上升沿之间的毫秒数。 */
      if (period_ms != 0U) /* 避免同一毫秒内两次触发导致除零。 */
      {
        /* 频率等于 1000/周期，加半个除数实现最接近整数的四舍五入。 */
        meter->frequency_hz = (1000U + (period_ms / 2U)) / period_ms;
      }
    }

    meter->last_cross_tick = now; /* 本次上升沿成为下一周期的起点。 */
    meter->armed = 0U;            /* 必须再次低于低阈值后才能重新触发。 */
  }

  /* 尚未捕获过边沿或边沿超时，均按没有有效频率处理。 */
  if ((meter->last_cross_tick == 0U) || ((now - meter->last_cross_tick) > FREQ_TIMEOUT_MS))
  {
    meter->frequency_hz = 0U; /* 清除旧频率，避免信号停止后仍显示历史值。 */
  }

  return meter->frequency_hz; /* 返回当前软件测频结果。 */
}

static void UpdateDacOutputs(uint16_t value1, uint16_t value2)
{
  /* 12 位右对齐，把 ADC1 数字量直接输出到 PA4。 */
  if (HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, value1) != HAL_OK)
  {
    Error_Handler(); /* 写 DAC1 失败时停机。 */
  }

  /* 12 位右对齐，把 ADC2 数字量直接输出到 PA5。 */
  if (HAL_DAC_SetValue(&hdac, DAC_CHANNEL_2, DAC_ALIGN_12B_R, value2) != HAL_OK)
  {
    Error_Handler(); /* 写 DAC2 失败时停机。 */
  }
}

static void Vofa_SendSamples(uint16_t value1, uint16_t value2, uint32_t pa1_freq,
                            uint32_t adc1_freq, uint32_t adc2_freq)
{
  char tx_buf[64]; /* 在栈上准备一行 VOFA FireWater 文本。 */
  /* 依次输出两个 ADC 值和三种频率，字段之间用逗号分隔。 */
  int len = snprintf(tx_buf, sizeof(tx_buf), "%u,%u,%lu,%lu,%lu\r\n",
                     value1, value2, (unsigned long)pa1_freq,
                     (unsigned long)adc1_freq, (unsigned long)adc2_freq);

  if (len > 0) /* 格式化成功后才发送。 */
  {
    /* 采用阻塞发送，最长等待 10 ms；后续可改 UART DMA 以减少任务阻塞。 */
    (void)HAL_UART_Transmit(&huart1, (uint8_t *)tx_buf, (uint16_t)len, 10U);
  }
}

static void LcdDisplay_Init(void)
{
  LCD_Init();                              /* 初始化 FSMC LCD 控制器和显示方向。 */
  LcdDrawStatic();                         /* 清屏并画标题和两个图框。 */
  LcdDrawValues(0U, 0U, 0U, 0U, 0U);     /* 首次显示全部为 0 的数值区。 */
}

static void LcdDisplay_Update(uint32_t now, uint16_t value1, uint16_t value2,
                             uint32_t pa1_freq, uint32_t adc1_freq, uint32_t adc2_freq)
{
  static uint32_t last_lcd_tick; /* 保存上一次真正重画 LCD 的时间。 */

  if ((now - last_lcd_tick) < LCD_REFRESH_PERIOD_MS) /* 未到 100 ms 刷新周期。 */
  {
    return; /* 直接返回，减少慢速 LCD 绘图对采样的影响。 */
  }

  last_lcd_tick = now; /* 记录本次刷新时刻。 */
  LcdDrawValues(value1, value2, pa1_freq, adc1_freq, adc2_freq); /* 更新顶部文本。 */
  LcdDrawWaveform(LCD_ADC1_TOP, lcd_adc1_wave, BLUE);            /* 更新中部时域图。 */
  LcdDrawFft(LCD_FFT_TOP);                                      /* 更新底部频谱图。 */
}

static void LcdPushSamples(uint16_t value1, uint32_t now)
{
  lcd_adc1_wave[lcd_wave_index] = value1; /* 把新 ADC1 点写入时域环形缓冲区。 */

  lcd_wave_index++;                       /* 下次写入后一个数组位置。 */
  if (lcd_wave_index >= LCD_WAVE_POINTS) /* 写到末尾后回绕到数组开头。 */
  {
    lcd_wave_index = 0U;                 /* 继续覆盖最老的时域点。 */
  }

  if (lcd_wave_count < LCD_WAVE_POINTS) /* 启动阶段缓冲区还没有装满。 */
  {
    lcd_wave_count++;                    /* 记录当前实际可以绘制的点数。 */
  }

  SpectrumAnalyzer_PushSample(value1, now); /* 同一个采样点也送入 256 点 FFT 缓冲。 */
}

static void LcdDrawStatic(void)
{
  POINT_COLOR = BLACK; /* 后续文字和默认线条使用黑色前景。 */
  BACK_COLOR = WHITE;  /* 字符背景使用白色。 */
  LCD_Clear(WHITE);    /* 整屏清成白色。 */
  LCD_ShowString(8, 4, 220, 16, 16, (uint8_t *)"ADC DAC VOFA LCD"); /* 画页面标题。 */
  LcdDrawWaveFrame(LCD_ADC1_TOP, "ADC1 PA2 -> DAC1 PA4", BLUE);     /* 画时域图框。 */
  LcdDrawWaveFrame(LCD_FFT_TOP, "ADC1 FFT", GREEN);                /* 画频谱图框。 */
}

static void LcdDrawValues(uint16_t value1, uint16_t value2, uint32_t pa1_freq,
                          uint32_t adc1_freq, uint32_t adc2_freq)
{
  int32_t adc_diff = (int32_t)value1 - (int32_t)value2; /* 用有符号数保存两路差值。 */
  char touch_text[8]; /* 固定七字符的触摸状态，覆盖旧文字时不需要整块清屏。 */

  POINT_COLOR = BLACK;               /* 数值区使用黑色文字。 */
  BACK_COLOR = WHITE;                /* 数值区使用白色背景。 */

  LCD_ShowString(8, 22, 18, 12, 12, (uint8_t *)"A1"); /* ADC1 标签。 */
  LCD_ShowNum(30, 22, value1, 4, 12);                  /* 显示 ADC1 原始码。 */
  LCD_ShowString(76, 22, 18, 12, 12, (uint8_t *)"F1"); /* ADC1 软件频率标签。 */
  LcdDrawFrequency(96, 22, adc1_freq);                  /* 显示 ADC1 软件测频。 */

  LCD_ShowString(8, 36, 18, 12, 12, (uint8_t *)"A2"); /* ADC2 标签。 */
  LCD_ShowNum(30, 36, value2, 4, 12);                  /* 显示 ADC2 原始码。 */
  LCD_ShowString(76, 36, 18, 12, 12, (uint8_t *)"F2"); /* ADC2 软件频率标签。 */
  LcdDrawFrequency(96, 36, adc2_freq);                  /* 显示 ADC2 软件测频。 */

  LCD_ShowString(8, 50, 18, 12, 12, (uint8_t *)"P1"); /* PA1 硬件测频标签。 */
  LcdDrawFrequency(30, 50, pa1_freq);                   /* 显示 TIM5 输入捕获频率。 */
  LCD_ShowString(120, 50, 12, 12, 12, (uint8_t *)"D"); /* 两路 ADC 差值标签。 */
  LcdDrawSignedValue(138, 50, adc_diff);                 /* 显示带正负号的差值。 */
  LCD_ShowString(196, 50, 12, 12, 12, (uint8_t *)"T"); /* 触摸坐标标签。 */

  if (touch_state.pressed != 0U) /* 当前检测到触摸按下。 */
  {
    /* 使用固定宽度字符串，使新坐标直接覆盖旧坐标而不闪白。 */
    (void)snprintf(touch_text, sizeof(touch_text), "%3u,%3u",
                   (unsigned int)(touch_state.x % 1000U),
                   (unsigned int)(touch_state.y % 1000U));
  }
  else
  {
    (void)snprintf(touch_text, sizeof(touch_text), "-------"); /* 七个字符覆盖完整坐标区域。 */
  }

  LCD_ShowString(214, 50, 42, 12, 12, (uint8_t *)touch_text); /* 一次重画固定大小触摸字段。 */
}

static void LcdDrawFrequency(uint16_t x, uint16_t y, uint32_t freq)
{
  if (freq < 100000U) /* 五位数以内直接用 Hz 显示。 */
  {
    LCD_ShowNum(x, y, freq, 5, 12);                              /* 显示整数频率值。 */
    LCD_ShowString(x + 34U, y, 24, 12, 12, (uint8_t *)"Hz  "); /* 固定四字符宽度并覆盖旧单位。 */
  }
  else
  {
    LCD_ShowNum(x, y, freq / 1000U, 5, 12);                      /* 大频率换算成整数 kHz。 */
    LCD_ShowString(x + 34U, y, 24, 12, 12, (uint8_t *)"kHz "); /* 固定四字符宽度并覆盖旧单位。 */
  }
}

static void LcdDrawSignedValue(uint16_t x, uint16_t y, int32_t value)
{
  uint32_t abs_value; /* LCD_ShowNum 只显示无符号数字，所以先求绝对值。 */

  if (value < 0) /* 负数单独画减号。 */
  {
    LCD_ShowString(x, y, 6, 12, 12, (uint8_t *)"-"); /* 显示负号。 */
    abs_value = (uint32_t)(-value);                    /* 取负得到正的绝对值。 */
  }
  else
  {
    LCD_ShowString(x, y, 6, 12, 12, (uint8_t *)"+"); /* 显示正号，0 也按正数显示。 */
    abs_value = (uint32_t)value;                       /* 非负值可直接转换。 */
  }

  LCD_ShowNum(x + 8U, y, abs_value, 4, 12); /* 在符号右侧显示四位绝对值。 */
}

static void LcdDrawWaveFrame(uint16_t top, const char *label, uint16_t color)
{
  uint16_t bottom = top + LCD_WAVE_HEIGHT - 1U;       /* 由顶部和高度求图框底边。 */
  uint16_t right = LCD_WAVE_LEFT + LCD_WAVE_WIDTH - 1U; /* 由左边和宽度求右边。 */
  uint16_t mid = top + LCD_WAVE_HEIGHT / 2U;          /* 图框垂直中线位置。 */

  POINT_COLOR = BLACK; /* 标签使用黑色。 */
  BACK_COLOR = WHITE;  /* 标签背景使用白色。 */
  LCD_ShowString(LCD_WAVE_LEFT, top - 14U, 180, 12, 12, (uint8_t *)label); /* 图框上方标题。 */

  POINT_COLOR = GRAY;                                      /* 边框和中线使用灰色。 */
  LCD_DrawRectangle(LCD_WAVE_LEFT, top, right, bottom);    /* 画矩形外框。 */
  LCD_DrawLine(LCD_WAVE_LEFT, mid, right, mid);            /* 画水平参考中线。 */
  POINT_COLOR = color;                                     /* 恢复调用者指定的曲线颜色。 */
}

static void LcdDrawWaveform(uint16_t top, const uint16_t *samples, uint16_t color)
{
  uint16_t start = 0U;                                   /* 逻辑上的最老样本索引。 */
  uint16_t last_x = LCD_WAVE_LEFT;                       /* 上一个点的横坐标。 */
  uint16_t last_y;                                       /* 上一个点的纵坐标。 */

  /* 用白线沿原路径擦除上一帧，避免整块填白造成明显闪烁。 */
  if (lcd_wave_previous_count >= 2U)
  {
    POINT_COLOR = WHITE;
    for (uint16_t i = 1U; i < lcd_wave_previous_count; ++i)
    {
      LCD_DrawLine((uint16_t)(LCD_WAVE_LEFT + i - 1U), lcd_wave_previous_y[i - 1U],
                   (uint16_t)(LCD_WAVE_LEFT + i), lcd_wave_previous_y[i]);
    }
  }

  /* 擦线可能经过边框和中线，因此在画新曲线前恢复图框。 */
  LcdDrawWaveFrame(top,
                   top == LCD_ADC1_TOP ? "ADC1 PA2 -> DAC1 PA4" : "ADC2 PA3 -> DAC2 PA5",
                   color);

  if (lcd_wave_count < 2U) /* 至少两个点才能连成一条线。 */
  {
    lcd_wave_previous_count = 0U; /* 当前没有可供下一帧擦除的曲线。 */
    return; /* 数据不足时只保留空图框。 */
  }

  if (lcd_wave_count >= LCD_WAVE_POINTS) /* 环形缓冲区已经装满。 */
  {
    start = lcd_wave_index; /* 下一写入位置正是当前最老样本的位置。 */
  }

  last_y = LcdAdcToY(samples[start], top); /* 把第一个 ADC 值换成 LCD y 坐标。 */
  lcd_wave_previous_y[0] = last_y;         /* 保存第一点供下一帧擦除。 */
  POINT_COLOR = color;                     /* 设置实际波形颜色。 */

  for (uint16_t i = 1U; i < lcd_wave_count; ++i) /* 从第二个点开始逐段连线。 */
  {
    uint16_t sample_index = (uint16_t)((start + i) % LCD_WAVE_POINTS); /* 环形取样。 */
    uint16_t x = (uint16_t)(LCD_WAVE_LEFT + i);                        /* 每点向右一像素。 */
    uint16_t y = LcdAdcToY(samples[sample_index], top);                /* ADC 值映射到高度。 */

    LCD_DrawLine(last_x, last_y, x, y); /* 连接前一个点与当前点。 */
    lcd_wave_previous_y[i] = y;         /* 保存当前纵坐标供下一帧擦除。 */
    last_x = x;                         /* 当前点成为下一段的起点。 */
    last_y = y;                         /* 保存当前纵坐标。 */
  }

  lcd_wave_previous_count = lcd_wave_count; /* 记录本帧实际画出的点数。 */
}

static uint16_t LcdAdcToY(uint16_t value, uint16_t top)
{
  uint32_t y_span = LCD_WAVE_HEIGHT - 3U; /* 扣除上下边框后的有效绘图高度。 */
  /* LCD y 坐标向下增大，所以 ADC 越大，最终 y 坐标反而越小。 */
  uint32_t y = top + 1U + y_span - ((uint32_t)value * y_span) / ADC_MAX_CODE;
  return (uint16_t)y; /* 结果始终位于图框内部，可安全缩回 16 位。 */
}

static void LcdDrawFft(uint16_t top)
{
  uint16_t bottom = top + LCD_FFT_HEIGHT - 1U;          /* 频谱图底边。 */
  float max_magnitude = 0.0f;                           /* 用于动态归一化柱高。 */
  const float *magnitudes = SpectrumAnalyzer_GetMagnitudes(); /* 获取只读频谱数组地址。 */

  /* 只擦除上一帧存在的频谱柱，避免将整个图框瞬间刷成白色。 */
  if (fft_previous_valid != 0U)
  {
    POINT_COLOR = WHITE;
    for (uint32_t bin = 1U; bin < SPECTRUM_BIN_COUNT; ++bin)
    {
      uint16_t x = (uint16_t)(LCD_WAVE_LEFT + 1U
                   + ((bin - 1U) * (LCD_WAVE_WIDTH - 3U)) / (SPECTRUM_BIN_COUNT - 2U));
      LCD_DrawLine(x, bottom - 1U, x, fft_previous_y[bin]);
    }
  }

  LcdDrawWaveFrame(top, "ADC1 FFT", GREEN);         /* 重画频谱框和标题。 */

  POINT_COLOR = BLACK; /* 峰值标签使用黑色。 */
  BACK_COLOR = WHITE;  /* 峰值标签使用白色背景。 */
  LCD_ShowString(190U, top - 14U, 20U, 12U, 12U, (uint8_t *)"PK"); /* Peak 缩写。 */

  if (SpectrumAnalyzer_Process() == 0U) /* 样本不足 256 点时 FFT 不会执行。 */
  {
    LCD_ShowString(214U, top - 14U, 80U, 12U, 12U, (uint8_t *)"WAIT"); /* 提示等待。 */
    fft_previous_valid = 0U; /* 当前没有频谱柱需要在下一帧擦除。 */
    return; /* 没有有效频谱时不画柱子。 */
  }

  /* 在图框标题右侧显示频谱最大峰值对应的频率。 */
  LcdDrawFrequency(212U, top - 14U, SpectrumAnalyzer_GetPeakFrequencyHz());

  for (uint32_t bin = 1U; bin < SPECTRUM_BIN_COUNT; ++bin) /* 第一遍寻找最大幅值。 */
  {
    if (magnitudes[bin] > max_magnitude) /* 找到比当前记录更高的频点。 */
    {
      max_magnitude = magnitudes[bin];   /* 更新归一化基准。 */
    }
  }

  if (max_magnitude <= 0.0f) /* 全部频点都是 0 时不能作为除数。 */
  {
    fft_previous_valid = 0U; /* 空频谱不记录为有效上一帧。 */
    return; /* 保持空白频谱框。 */
  }

  POINT_COLOR = GREEN; /* 频谱柱使用绿色。 */
  for (uint32_t bin = 1U; bin < SPECTRUM_BIN_COUNT; ++bin) /* 第二遍逐个画频点。 */
  {
    /* 把 1..127 号频点均匀铺到图框横向可用区域。 */
    uint16_t x = (uint16_t)(LCD_WAVE_LEFT + 1U
                 + ((bin - 1U) * (LCD_WAVE_WIDTH - 3U)) / (SPECTRUM_BIN_COUNT - 2U));
    /* 当前最大幅值占满图框高度，其他幅值按比例缩放。 */
    uint32_t height = (uint32_t)((magnitudes[bin] * (float)(LCD_FFT_HEIGHT - 3U))
                                / max_magnitude);
    uint16_t y = (uint16_t)(bottom - 1U - height); /* 从底边向上计算柱顶坐标。 */
    LCD_DrawLine(x, bottom - 1U, x, y);            /* 画一根竖直频谱柱。 */
    fft_previous_y[bin] = y;                       /* 保存柱顶供下一帧精确擦除。 */
  }

  fft_previous_valid = 1U; /* 标记当前频谱可在下一帧增量擦除。 */
}

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
  /* HAL 对所有定时器共用此回调，所以先确认是 TIM5 通道 2。 */
  if ((htim->Instance == TIM5) && (htim->Channel == HAL_TIM_ACTIVE_CHANNEL_2))
  {
    uint32_t capture = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_2); /* 读取锁存计数值。 */

    if (tim5_capture_ready != 0U) /* 从第二个边沿开始才有完整周期。 */
    {
      uint32_t delta = capture - tim5_last_capture; /* 无符号减法兼容计数器回绕。 */
      if (delta != 0U) /* 防止异常重复捕获导致除零。 */
      {
        frequency_hz = TIM5_COUNTER_HZ / delta;         /* 计数频率除以周期计数。 */
        frequency_last_capture_tick = HAL_GetTick();    /* 记录信号仍然存在的时间。 */
      }
    }
    else
    {
      tim5_capture_ready = 1U;                       /* 首个边沿只建立基准。 */
      frequency_last_capture_tick = HAL_GetTick();  /* 防止启动时立刻触发超时。 */
    }

    tim5_last_capture = capture; /* 保存本次捕获值供下一个边沿相减。 */
  }
}
