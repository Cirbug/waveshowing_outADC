# WaveShowing STM32F407 Firmware

STM32F407 firmware for dual-channel ADC sampling, DAC output, frequency
measurement, LCD waveform display, touch input, and VOFA telemetry.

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
