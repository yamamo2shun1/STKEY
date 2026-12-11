# Toolchain: GNU Tools for STM32 bundled with STM32CubeIDE.
# Override the search by setting STM32_TOOLCHAIN_PATH (directory containing
# arm-none-eabi-gcc) and/or STM32_NINJA_PATH (directory containing ninja).

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(STM32CUBEIDE_PLUGIN_GLOB "C:/ST/STM32CubeIDE_*/STM32CubeIDE/plugins")

function(stkey_find_plugin_bin out_var pattern)
    file(GLOB candidates LIST_DIRECTORIES true "${STM32CUBEIDE_PLUGIN_GLOB}/${pattern}/tools/bin")
    if (candidates)
        list(SORT candidates COMPARE NATURAL ORDER DESCENDING)
        list(GET candidates 0 newest)
        set(${out_var} "${newest}" PARENT_SCOPE)
    endif ()
endfunction()

if (DEFINED ENV{STM32_TOOLCHAIN_PATH})
    set(STM32_TOOLCHAIN_BIN "$ENV{STM32_TOOLCHAIN_PATH}")
else ()
    stkey_find_plugin_bin(STM32_TOOLCHAIN_BIN "com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.*.win32_*")
endif ()

if (DEFINED ENV{STM32_NINJA_PATH})
    set(STM32_NINJA_BIN "$ENV{STM32_NINJA_PATH}")
else ()
    stkey_find_plugin_bin(STM32_NINJA_BIN "com.st.stm32cube.ide.mcu.externaltools.ninja.win32_*")
endif ()

find_program(CMAKE_C_COMPILER   arm-none-eabi-gcc     HINTS "${STM32_TOOLCHAIN_BIN}" REQUIRED)
find_program(CMAKE_ASM_COMPILER arm-none-eabi-gcc     HINTS "${STM32_TOOLCHAIN_BIN}" REQUIRED)
find_program(CMAKE_OBJCOPY      arm-none-eabi-objcopy HINTS "${STM32_TOOLCHAIN_BIN}" REQUIRED)
find_program(CMAKE_SIZE         arm-none-eabi-size    HINTS "${STM32_TOOLCHAIN_BIN}" REQUIRED)
find_program(CMAKE_MAKE_PROGRAM ninja                 HINTS "${STM32_NINJA_BIN}")

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_EXECUTABLE_SUFFIX_C   ".elf")
set(CMAKE_EXECUTABLE_SUFFIX_ASM ".elf")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
