#include "spectrum_analyzer.h" /* 引入本模块公开的常量和函数声明。 */

#include "arm_const_structs.h" /* 引入 CMSIS-DSP 预定义 FFT 实例的类型。 */
#include "arm_math.h"          /* 引入 arm_rfft_fast_f32 等 DSP API。 */

#include <math.h>               /* 使用 cosf 生成窗函数，使用 sqrtf 计算幅值。 */

/* 当前 CMSIS-DSP 版本定义了固定长度实例，但头文件没有对这个实例作 extern 声明。 */
extern const arm_rfft_fast_instance_f32 arm_rfft_fast_sR_f32_len256; /* 256 点快速实数 FFT 配置。 */

static uint16_t samples[SPECTRUM_FFT_SIZE];      /* 保存最近 256 个 ADC 原始值的环形缓冲区。 */
static uint32_t sample_ticks[SPECTRUM_FFT_SIZE]; /* 保存每个样本对应的 HAL 毫秒时间戳。 */
static uint16_t write_index;                     /* 指向下一个将被新样本覆盖的位置。 */
static uint16_t sample_count;                    /* 启动后已经积累的有效样本数，上限为 256。 */
static float window[SPECTRUM_FFT_SIZE];          /* 预先计算好的 256 点汉宁窗系数。 */
static float fft_input[SPECTRUM_FFT_SIZE];       /* 去直流并加窗后的 FFT 输入工作区。 */
static float fft_output[SPECTRUM_FFT_SIZE];      /* CMSIS-DSP 输出的复数交错数据工作区。 */
static float magnitudes[SPECTRUM_BIN_COUNT];     /* 0 到奈奎斯特频率之间各频点的幅值。 */
static uint32_t nominal_sample_rate_hz;           /* 时间戳不可用时采用的标称采样率。 */
static uint32_t peak_frequency_hz;                /* 最近一次计算得到的主峰频率。 */

void SpectrumAnalyzer_Init(uint32_t sample_rate_hz)
{
  nominal_sample_rate_hz = sample_rate_hz; /* 记录调用者给出的标称采样率。 */
  write_index = 0U;                        /* 从环形缓冲区第 0 项开始写入。 */
  sample_count = 0U;                       /* 初始化后还没有任何有效样本。 */
  peak_frequency_hz = 0U;                  /* 第一次 FFT 前主峰频率显示为 0。 */

  for (uint32_t i = 0U; i < SPECTRUM_FFT_SIZE; ++i) /* 逐点生成汉宁窗。 */
  {
    /* phase 从 0 均匀变化到 2*pi。 */
    float phase = (2.0f * 3.14159265358979323846f * (float)i)
                  / (float)(SPECTRUM_FFT_SIZE - 1U);
    window[i] = 0.5f - 0.5f * cosf(phase); /* 两端趋近 0，可减轻频谱泄漏。 */
  }
}

void SpectrumAnalyzer_PushSample(uint16_t sample, uint32_t tick_ms)
{
  samples[write_index] = sample;         /* 把 ADC 值写到当前环形位置。 */
  sample_ticks[write_index] = tick_ms;   /* 同时保存采到该点的时刻。 */
  write_index++;                         /* 下次写入后一个位置。 */

  if (write_index >= SPECTRUM_FFT_SIZE) /* 到达数组末尾后绕回开头。 */
  {
    write_index = 0U;                   /* 形成固定长度的环形缓冲区。 */
  }

  if (sample_count < SPECTRUM_FFT_SIZE) /* 缓冲区装满后计数不再增加。 */
  {
    sample_count++;                     /* 记录目前可以用于 FFT 的点数。 */
  }
}

uint8_t SpectrumAnalyzer_Process(void)
{
  float mean = 0.0f;                              /* 256 点的平均值，即信号直流分量。 */
  float peak_magnitude = 0.0f;                    /* 搜索主峰时保存当前最大幅值。 */
  uint32_t peak_bin = 0U;                         /* 保存最大幅值所在的频率索引。 */
  uint32_t sample_rate_hz = nominal_sample_rate_hz; /* 先使用标称采样率作为默认值。 */

  if (sample_count < SPECTRUM_FFT_SIZE) /* 不足 256 点时不能进行完整 FFT。 */
  {
    return 0U;                          /* 通知界面继续显示 WAIT。 */
  }

  /* write_index 指向最老样本，新样本位于它的前一个环形位置。 */
  uint32_t newest_index = (write_index + SPECTRUM_FFT_SIZE - 1U)
                          % SPECTRUM_FFT_SIZE;
  /* 无符号减法也能正确处理 HAL_GetTick 的自然回绕。 */
  uint32_t elapsed_ms = sample_ticks[newest_index] - sample_ticks[write_index];
  if (elapsed_ms != 0U) /* 时间跨度有效时，用实测值校正平均采样率。 */
  {
    /* 256 个点之间有 255 个采样间隔，加 elapsed_ms/2 用于整数四舍五入。 */
    sample_rate_hz = ((SPECTRUM_FFT_SIZE - 1U) * 1000U + elapsed_ms / 2U)
                     / elapsed_ms;
  }

  for (uint32_t i = 0U; i < SPECTRUM_FFT_SIZE; ++i) /* 第一遍扫描求平均值。 */
  {
    uint32_t index = (write_index + i) % SPECTRUM_FFT_SIZE; /* 按时间从旧到新取样。 */
    mean += (float)samples[index];                          /* 累加 ADC 原始值。 */
  }
  mean /= (float)SPECTRUM_FFT_SIZE; /* 总和除以点数得到平均值。 */

  for (uint32_t i = 0U; i < SPECTRUM_FFT_SIZE; ++i) /* 第二遍准备 FFT 输入。 */
  {
    uint32_t index = (write_index + i) % SPECTRUM_FFT_SIZE; /* 再次按时间顺序读取。 */
    fft_input[i] = ((float)samples[index] - mean) * window[i]; /* 去直流后乘汉宁窗。 */
  }

  /* 参数 0U 表示执行正向 RFFT，将时域数据变换到频域。 */
  arm_rfft_fast_f32(&arm_rfft_fast_sR_f32_len256, fft_input, fft_output, 0U);
  magnitudes[0] = 0.0f; /* 忽略 0 Hz 直流点，避免它被判断成信号主峰。 */

  for (uint32_t bin = 1U; bin < SPECTRUM_BIN_COUNT; ++bin) /* 遍历所有正频率点。 */
  {
    float real = fft_output[2U * bin];             /* 交错数组偶数位置是实部。 */
    float imag = fft_output[2U * bin + 1U];        /* 交错数组奇数位置是虚部。 */
    float magnitude = sqrtf(real * real + imag * imag); /* 由实部和虚部求复数模长。 */

    magnitudes[bin] = magnitude;                   /* 保存该频率点的幅值供 LCD 使用。 */
    if (magnitude > peak_magnitude)                /* 判断是否找到更高的频谱峰。 */
    {
      peak_magnitude = magnitude;                  /* 更新当前最大幅值。 */
      peak_bin = bin;                              /* 同时记住它的频率索引。 */
    }
  }

  /* 频率 = bin * 采样率 / FFT 点数；加一半除数实现整数四舍五入。 */
  peak_frequency_hz = (peak_bin * sample_rate_hz + SPECTRUM_FFT_SIZE / 2U)
                      / SPECTRUM_FFT_SIZE;
  return 1U; /* 返回成功，表示频谱数组和主峰频率已经更新。 */
}

const float *SpectrumAnalyzer_GetMagnitudes(void)
{
  return magnitudes; /* const 限制调用者只能读取，不能改写模块内部数组。 */
}

uint32_t SpectrumAnalyzer_GetPeakFrequencyHz(void)
{
  return peak_frequency_hz; /* 返回最近一次 Process 得到的主峰频率。 */
}
