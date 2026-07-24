# WaveShowing STM32F407 Firmware

STM32F407 firmware for dual-channel ADC sampling, DAC output, frequency
measurement, LCD waveform display, touch input, and VOFA telemetry.

中文入门说明见 [工程学习指南.md](工程学习指南.md)，内容包括启动流程、
外设数据流、LCD 绘图、三种测频方法、CMSIS-DSP FFT 和动手实验。

## Directory layout

```text
App/                    Application modules
  Algorithm/             Signal processing, DSP, and future AI algorithms
  Business/              Product workflow and application behavior
HARDWARE/               Board-specific device drivers
  LCD/                   LCD driver and font data
  TOUCH/                 Touch panel driver
Core/                   STM32CubeMX-generated startup and peripheral code
Drivers/                STM32 HAL and CMSIS packages
Middlewares/            FreeRTOS and other third-party middleware
cmake/stm32cubemx/      STM32CubeMX-generated CMake target
CMakeLists.txt          User-owned top-level build configuration
waveshowing.ioc         STM32CubeMX hardware configuration
```

Keep application, DSP, and model code out of `Core`. This prevents CubeMX code
generation from overwriting hand-written modules. New signal-processing modules
should be added below `App/Algorithm` and listed in the root `CMakeLists.txt`,
following the organization used by the 2025g project. Product workflow code
belongs in `App/Business`; board drivers belong in the matching `HARDWARE`
subdirectory.

## Build

Requirements: Ninja, CMake 3.22 or newer, and the GNU Arm Embedded toolchain.
Make sure the directory containing `arm-none-eabi-gcc` is on `PATH` before a
fresh configure; the existing build cache may otherwise hide a missing toolchain.

```powershell
cmake --preset Debug --fresh
cmake --build --preset Debug
```

Release build:

```powershell
cmake --preset Release --fresh
cmake --build --preset Release
```

Build artifacts are written to `build/Debug` or `build/Release`.

## Adding signal AI

A practical pipeline is ADC/DMA acquisition, preprocessing with CMSIS-DSP,
then an INT8 model using CMSIS-NN or TensorFlow Lite Micro. Keep acquisition
buffers in normal SRAM because DMA cannot access the STM32F407 CCM RAM. Model
working buffers that are not used by DMA can be placed in CCM RAM.

## LCD FFT display

The lower LCD graph displays a 256-point CMSIS-DSP real FFT of ADC1. The input
window has its mean removed and is multiplied by a Hann window before calling
`arm_rfft_fast_f32`. Samples are collected by the current FreeRTOS application
loop at a nominal 500 Hz; the peak-frequency calculation uses the measured
256-sample time span to compensate for average task delays. For a precise and
jitter-free frequency axis, acquisition should later be changed to a
timer-triggered ADC DMA pipeline.
