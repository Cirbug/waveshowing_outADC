cmake_minimum_required(VERSION 3.22) # 本工程要求 CMake 3.22 或更高版本。

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# 配置 C 语言标准。
set(CMAKE_C_STANDARD 11)          # 使用 C11 语法。
set(CMAKE_C_STANDARD_REQUIRED ON) # 找不到 C11 时直接报错，不自动降级。
set(CMAKE_C_EXTENSIONS ON)        # 允许 GNU C 扩展，兼容 STM32 工具链代码。


# 没有通过预设指定构建类型时，默认使用 Debug。
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# 设置最终固件目标名称。
set(CMAKE_PROJECT_NAME waveshowing) # 生成 waveshowing.elf/.hex/.bin。

# 导出 compile_commands.json，供 VS Code/clangd 正确查找头文件和宏。
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# 正式声明工程并打印当前构建类型。
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# STM32 同时需要 C 源码和启动汇编。
enable_language(C ASM)

# 创建最终可链接为 MCU 固件的可执行目标。
add_executable(${CMAKE_PROJECT_NAME})

# 引入 CubeMX 生成的 Core、HAL、FreeRTOS 和链接脚本配置。
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# 加入本工程自己维护的源码，以及 256 点 RFFT 最少需要的 CMSIS-DSP 源码。
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    App/Algorithm/spectrum_analyzer.c # 本工程频谱算法。
    App/Business/waveshowing_app.c    # 本工程业务主流程。
    HARDWARE/LCD/lcd.c                # 板级 LCD 驱动。
    HARDWARE/TOUCH/touch.c            # 板级触摸驱动。
    Drivers/CMSIS/DSP/Source/CommonTables/arm_common_tables.c # FFT 查找表数据。
    Drivers/CMSIS/DSP/Source/CommonTables/arm_const_structs.c # 固定长度 FFT 实例。
    Drivers/CMSIS/DSP/Source/TransformFunctions/arm_bitreversal2.c # 位倒序排列。
    Drivers/CMSIS/DSP/Source/TransformFunctions/arm_cfft_f32.c # 浮点复数 FFT。
    Drivers/CMSIS/DSP/Source/TransformFunctions/arm_cfft_radix8_f32.c # 基 8 FFT 内核。
    Drivers/CMSIS/DSP/Source/TransformFunctions/arm_rfft_fast_f32.c # 浮点实数 FFT。
)

# 添加应用、板级驱动和 CMSIS-DSP 的头文件搜索目录。
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    App/Algorithm
    App/Business
    HARDWARE/LCD
    HARDWARE/TOUCH
    Drivers/CMSIS/DSP/Include
)

# 告诉 CMSIS-DSP 目标内核是 Cortex-M4，并只保留 256 点 RFFT 所需表格。
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    ARM_MATH_CM4                       # 启用 Cortex-M4 DSP 指令优化。
    ARM_DSP_CONFIG_TABLES              # 允许按宏选择查找表。
    ARM_FFT_ALLOW_TABLES               # 启用 FFT 表选择机制。
    ARM_TABLE_TWIDDLECOEF_F32_128      # 256 点 RFFT 内部需要 128 点 CFFT 旋转因子。
    ARM_TABLE_BITREVIDX_FLT_128        # 128 点浮点 CFFT 位倒序表。
    ARM_TABLE_TWIDDLECOEF_RFFT_F32_256 # 256 点实数 FFT 旋转因子。
)

# 避免某些工具链在存在 C++ 文件时错误链接 libob.a。
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# 将 CubeMX 目标中的 HAL、FreeRTOS、启动文件和链接选项并入最终固件。
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx # cmake/stm32cubemx 中定义的接口库。

    # Add user defined libraries
)
