#include "app.h"

#include "adc.h"
#include "dac.h"
#include "lcd.h"
#include "main.h"
#include "tim.h"
#include "touch.h"
#include "usart.h"

#include <stdio.h>

#define VOFA_SEND_PERIOD_MS 2U
#define LCD_REFRESH_PERIOD_MS 100U
#define LCD_WAVE_POINTS 304U
#define LCD_WAVE_LEFT 8U
#define LCD_WAVE_WIDTH LCD_WAVE_POINTS
#define LCD_ADC1_TOP 80U
#define LCD_ADC2_TOP 168U
#define LCD_WAVE_HEIGHT 56U
#define ADC_MAX_CODE 4095U
#define TIM5_COUNTER_HZ 1000000U
#define FREQ_TIMEOUT_MS 1000U
#define ADC_FREQ_LOW_THRESHOLD 1900U
#define ADC_FREQ_HIGH_THRESHOLD 2200U

typedef struct
{
  uint8_t armed;
  uint32_t last_cross_tick;
  uint32_t frequency_hz;
} AdcFreqMeter;

static uint16_t adc1_value;
static uint16_t adc2_value;
static uint16_t lcd_adc1_wave[LCD_WAVE_POINTS];
static uint16_t lcd_adc2_wave[LCD_WAVE_POINTS];
static uint16_t lcd_wave_index;
static uint16_t lcd_wave_count;
static volatile uint32_t frequency_hz;
static volatile uint32_t frequency_last_capture_tick;
static uint32_t tim5_last_capture;
static uint8_t tim5_capture_ready;
static AdcFreqMeter adc1_freq_meter = {1U, 0U, 0U};
static AdcFreqMeter adc2_freq_meter = {1U, 0U, 0U};
static TouchState touch_state;

static void AdcDacVofa_Start(void);
static uint16_t ReadAdcValue(ADC_HandleTypeDef *hadc, uint16_t previous_value);
static uint32_t AdcFreq_Update(AdcFreqMeter *meter, uint16_t sample, uint32_t now);
static void UpdateDacOutputs(uint16_t value1, uint16_t value2);
static void Vofa_SendSamples(uint16_t value1, uint16_t value2, uint32_t pa1_freq,
                            uint32_t adc1_freq, uint32_t adc2_freq);
static void LcdDisplay_Init(void);
static void LcdDisplay_Update(uint32_t now, uint16_t value1, uint16_t value2,
                             uint32_t pa1_freq, uint32_t adc1_freq, uint32_t adc2_freq);
static void LcdPushSamples(uint16_t value1, uint16_t value2);
static void LcdDrawStatic(void);
static void LcdDrawValues(uint16_t value1, uint16_t value2, uint32_t pa1_freq,
                          uint32_t adc1_freq, uint32_t adc2_freq);
static void LcdDrawFrequency(uint16_t x, uint16_t y, uint32_t freq);
static void LcdDrawSignedValue(uint16_t x, uint16_t y, int32_t value);
static void LcdDrawWaveFrame(uint16_t top, const char *label, uint16_t color);
static void LcdDrawWaveform(uint16_t top, const uint16_t *samples, uint16_t color);
static uint16_t LcdAdcToY(uint16_t value, uint16_t top);

void App_Init(void)
{
  LcdDisplay_Init();
  Touch_Init();
  AdcDacVofa_Start();

  if (HAL_TIM_IC_Start_IT(&htim5, TIM_CHANNEL_2) != HAL_OK)
  {
    Error_Handler();
  }
}

void App_TaskStep(void)
{
  static uint32_t last_vofa_tick;
  static uint32_t last_touch_tick;
  uint32_t now = HAL_GetTick();
  uint32_t pa1_freq = frequency_hz;

  if ((now - frequency_last_capture_tick) > FREQ_TIMEOUT_MS)
  {
    pa1_freq = 0U;
    frequency_hz = 0U;
  }

  adc1_value = ReadAdcValue(&hadc1, adc1_value);
  adc2_value = ReadAdcValue(&hadc2, adc2_value);

  uint32_t adc1_freq = AdcFreq_Update(&adc1_freq_meter, adc1_value, now);
  uint32_t adc2_freq = AdcFreq_Update(&adc2_freq_meter, adc2_value, now);

  if ((now - last_touch_tick) >= 20U)
  {
    last_touch_tick = now;
    (void)Touch_Scan(&touch_state);
  }

  UpdateDacOutputs(adc1_value, adc2_value);
  LcdDisplay_Update(now, adc1_value, adc2_value, pa1_freq, adc1_freq, adc2_freq);

  if ((now - last_vofa_tick) >= VOFA_SEND_PERIOD_MS)
  {
    last_vofa_tick = now;
    LcdPushSamples(adc1_value, adc2_value);
    Vofa_SendSamples(adc1_value, adc2_value, pa1_freq, adc1_freq, adc2_freq);
  }
}

static void AdcDacVofa_Start(void)
{
  if (HAL_DAC_Start(&hdac, DAC_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_DAC_Start(&hdac, DAC_CHANNEL_2) != HAL_OK)
  {
    Error_Handler();
  }
}

static uint16_t ReadAdcValue(ADC_HandleTypeDef *hadc, uint16_t previous_value)
{
  (void)HAL_ADC_Stop(hadc);
  __HAL_ADC_CLEAR_FLAG(hadc, ADC_FLAG_OVR);

  if (HAL_ADC_Start(hadc) != HAL_OK)
  {
    return previous_value;
  }

  if (HAL_ADC_PollForConversion(hadc, 10U) != HAL_OK)
  {
    (void)HAL_ADC_Stop(hadc);
    return previous_value;
  }

  uint16_t value = (uint16_t)HAL_ADC_GetValue(hadc);
  (void)HAL_ADC_Stop(hadc);
  return value;
}

static uint32_t AdcFreq_Update(AdcFreqMeter *meter, uint16_t sample, uint32_t now)
{
  if (sample <= ADC_FREQ_LOW_THRESHOLD)
  {
    meter->armed = 1U;
  }

  if ((meter->armed != 0U) && (sample >= ADC_FREQ_HIGH_THRESHOLD))
  {
    if (meter->last_cross_tick != 0U)
    {
      uint32_t period_ms = now - meter->last_cross_tick;
      if (period_ms != 0U)
      {
        meter->frequency_hz = (1000U + (period_ms / 2U)) / period_ms;
      }
    }

    meter->last_cross_tick = now;
    meter->armed = 0U;
  }

  if ((meter->last_cross_tick == 0U) || ((now - meter->last_cross_tick) > FREQ_TIMEOUT_MS))
  {
    meter->frequency_hz = 0U;
  }

  return meter->frequency_hz;
}

static void UpdateDacOutputs(uint16_t value1, uint16_t value2)
{
  if (HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, value1) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_DAC_SetValue(&hdac, DAC_CHANNEL_2, DAC_ALIGN_12B_R, value2) != HAL_OK)
  {
    Error_Handler();
  }
}

static void Vofa_SendSamples(uint16_t value1, uint16_t value2, uint32_t pa1_freq,
                            uint32_t adc1_freq, uint32_t adc2_freq)
{
  char tx_buf[64];
  int len = snprintf(tx_buf, sizeof(tx_buf), "%u,%u,%lu,%lu,%lu\r\n",
                     value1, value2, (unsigned long)pa1_freq,
                     (unsigned long)adc1_freq, (unsigned long)adc2_freq);

  if (len > 0)
  {
    (void)HAL_UART_Transmit(&huart1, (uint8_t *)tx_buf, (uint16_t)len, 10U);
  }
}

static void LcdDisplay_Init(void)
{
  LCD_Init();
  LcdDrawStatic();
  LcdDrawValues(0U, 0U, 0U, 0U, 0U);
}

static void LcdDisplay_Update(uint32_t now, uint16_t value1, uint16_t value2,
                             uint32_t pa1_freq, uint32_t adc1_freq, uint32_t adc2_freq)
{
  static uint32_t last_lcd_tick;

  if ((now - last_lcd_tick) < LCD_REFRESH_PERIOD_MS)
  {
    return;
  }

  last_lcd_tick = now;
  LcdDrawValues(value1, value2, pa1_freq, adc1_freq, adc2_freq);
  LcdDrawWaveform(LCD_ADC1_TOP, lcd_adc1_wave, BLUE);
  LcdDrawWaveform(LCD_ADC2_TOP, lcd_adc2_wave, RED);
}

static void LcdPushSamples(uint16_t value1, uint16_t value2)
{
  lcd_adc1_wave[lcd_wave_index] = value1;
  lcd_adc2_wave[lcd_wave_index] = value2;

  lcd_wave_index++;
  if (lcd_wave_index >= LCD_WAVE_POINTS)
  {
    lcd_wave_index = 0U;
  }

  if (lcd_wave_count < LCD_WAVE_POINTS)
  {
    lcd_wave_count++;
  }
}

static void LcdDrawStatic(void)
{
  POINT_COLOR = BLACK;
  BACK_COLOR = WHITE;
  LCD_Clear(WHITE);
  LCD_ShowString(8, 4, 220, 16, 16, (uint8_t *)"ADC DAC VOFA LCD");
  LcdDrawWaveFrame(LCD_ADC1_TOP, "ADC1 PA2 -> DAC1 PA4", BLUE);
  LcdDrawWaveFrame(LCD_ADC2_TOP, "ADC2 PA3 -> DAC2 PA5", RED);
}

static void LcdDrawValues(uint16_t value1, uint16_t value2, uint32_t pa1_freq,
                          uint32_t adc1_freq, uint32_t adc2_freq)
{
  int32_t adc_diff = (int32_t)value1 - (int32_t)value2;

  POINT_COLOR = BLACK;
  BACK_COLOR = WHITE;
  LCD_Fill(0, 22, 319, 63, WHITE);

  LCD_ShowString(8, 22, 18, 12, 12, (uint8_t *)"A1");
  LCD_ShowNum(30, 22, value1, 4, 12);
  LCD_ShowString(76, 22, 18, 12, 12, (uint8_t *)"F1");
  LcdDrawFrequency(96, 22, adc1_freq);

  LCD_ShowString(8, 36, 18, 12, 12, (uint8_t *)"A2");
  LCD_ShowNum(30, 36, value2, 4, 12);
  LCD_ShowString(76, 36, 18, 12, 12, (uint8_t *)"F2");
  LcdDrawFrequency(96, 36, adc2_freq);

  LCD_ShowString(8, 50, 18, 12, 12, (uint8_t *)"P1");
  LcdDrawFrequency(30, 50, pa1_freq);
  LCD_ShowString(120, 50, 12, 12, 12, (uint8_t *)"D");
  LcdDrawSignedValue(138, 50, adc_diff);
  LCD_ShowString(196, 50, 12, 12, 12, (uint8_t *)"T");

  if (touch_state.pressed != 0U)
  {
    LCD_ShowNum(214, 50, touch_state.x, 3, 12);
    LCD_ShowString(234, 50, 6, 12, 12, (uint8_t *)",");
    LCD_ShowNum(242, 50, touch_state.y, 3, 12);
  }
  else
  {
    LCD_ShowString(214, 50, 48, 12, 12, (uint8_t *)"----");
  }
}

static void LcdDrawFrequency(uint16_t x, uint16_t y, uint32_t freq)
{
  if (freq < 100000U)
  {
    LCD_ShowNum(x, y, freq, 5, 12);
    LCD_ShowString(x + 34U, y, 18, 12, 12, (uint8_t *)"Hz");
  }
  else
  {
    LCD_ShowNum(x, y, freq / 1000U, 5, 12);
    LCD_ShowString(x + 34U, y, 24, 12, 12, (uint8_t *)"kHz");
  }
}

static void LcdDrawSignedValue(uint16_t x, uint16_t y, int32_t value)
{
  uint32_t abs_value;

  if (value < 0)
  {
    LCD_ShowString(x, y, 6, 12, 12, (uint8_t *)"-");
    abs_value = (uint32_t)(-value);
  }
  else
  {
    LCD_ShowString(x, y, 6, 12, 12, (uint8_t *)"+");
    abs_value = (uint32_t)value;
  }

  LCD_ShowNum(x + 8U, y, abs_value, 4, 12);
}

static void LcdDrawWaveFrame(uint16_t top, const char *label, uint16_t color)
{
  uint16_t bottom = top + LCD_WAVE_HEIGHT - 1U;
  uint16_t right = LCD_WAVE_LEFT + LCD_WAVE_WIDTH - 1U;
  uint16_t mid = top + LCD_WAVE_HEIGHT / 2U;

  POINT_COLOR = BLACK;
  BACK_COLOR = WHITE;
  LCD_ShowString(LCD_WAVE_LEFT, top - 14U, 180, 12, 12, (uint8_t *)label);

  POINT_COLOR = GRAY;
  LCD_DrawRectangle(LCD_WAVE_LEFT, top, right, bottom);
  LCD_DrawLine(LCD_WAVE_LEFT, mid, right, mid);
  POINT_COLOR = color;
}

static void LcdDrawWaveform(uint16_t top, const uint16_t *samples, uint16_t color)
{
  uint16_t bottom = top + LCD_WAVE_HEIGHT - 1U;
  uint16_t right = LCD_WAVE_LEFT + LCD_WAVE_WIDTH - 1U;
  uint16_t start = 0U;
  uint16_t last_x = LCD_WAVE_LEFT;
  uint16_t last_y;

  LCD_Fill(LCD_WAVE_LEFT + 1U, top + 1U, right - 1U, bottom - 1U, WHITE);
  LcdDrawWaveFrame(top,
                   top == LCD_ADC1_TOP ? "ADC1 PA2 -> DAC1 PA4" : "ADC2 PA3 -> DAC2 PA5",
                   color);

  if (lcd_wave_count < 2U)
  {
    return;
  }

  if (lcd_wave_count >= LCD_WAVE_POINTS)
  {
    start = lcd_wave_index;
  }

  last_y = LcdAdcToY(samples[start], top);
  POINT_COLOR = color;

  for (uint16_t i = 1U; i < lcd_wave_count; ++i)
  {
    uint16_t sample_index = (uint16_t)((start + i) % LCD_WAVE_POINTS);
    uint16_t x = (uint16_t)(LCD_WAVE_LEFT + i);
    uint16_t y = LcdAdcToY(samples[sample_index], top);

    LCD_DrawLine(last_x, last_y, x, y);
    last_x = x;
    last_y = y;
  }
}

static uint16_t LcdAdcToY(uint16_t value, uint16_t top)
{
  uint32_t y_span = LCD_WAVE_HEIGHT - 3U;
  uint32_t y = top + 1U + y_span - ((uint32_t)value * y_span) / ADC_MAX_CODE;
  return (uint16_t)y;
}

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
  if ((htim->Instance == TIM5) && (htim->Channel == HAL_TIM_ACTIVE_CHANNEL_2))
  {
    uint32_t capture = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_2);

    if (tim5_capture_ready != 0U)
    {
      uint32_t delta = capture - tim5_last_capture;
      if (delta != 0U)
      {
        frequency_hz = TIM5_COUNTER_HZ / delta;
        frequency_last_capture_tick = HAL_GetTick();
      }
    }
    else
    {
      tim5_capture_ready = 1U;
      frequency_last_capture_tick = HAL_GetTick();
    }

    tim5_last_capture = capture;
  }
}
