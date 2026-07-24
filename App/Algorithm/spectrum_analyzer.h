#ifndef SPECTRUM_ANALYZER_H          /* 防止头文件被同一个 .c 文件重复包含。 */
#define SPECTRUM_ANALYZER_H          /* 定义与上面判断对应的头文件保护宏。 */

#include <stdint.h>                  /* 提供 uint8_t、uint16_t 和 uint32_t。 */

#define SPECTRUM_FFT_SIZE 256U       /* 每次 FFT 使用 256 个时域采样点。 */
#define SPECTRUM_BIN_COUNT (SPECTRUM_FFT_SIZE / 2U) /* 实数 FFT 的有效正频率区间。 */

void SpectrumAnalyzer_Init(uint32_t nominal_sample_rate_hz); /* 初始化窗函数和状态。 */
void SpectrumAnalyzer_PushSample(uint16_t sample, uint32_t tick_ms); /* 压入一个 ADC 点及时间戳。 */
uint8_t SpectrumAnalyzer_Process(void); /* 样本足够时计算频谱，成功返回 1。 */
const float *SpectrumAnalyzer_GetMagnitudes(void); /* 返回只读的频谱幅值数组。 */
uint32_t SpectrumAnalyzer_GetPeakFrequencyHz(void); /* 返回主峰对应的整数频率。 */

#endif                              /* 结束 SPECTRUM_ANALYZER_H 保护范围。 */
