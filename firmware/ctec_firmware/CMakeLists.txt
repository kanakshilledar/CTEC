# CTEC chamber firmware (Pico 2)

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico2 CACHE STRING "Board type")

# ------------------------------------------------------------------
# 1 = simulated chamber (test at home), 0 = real sensors on the CTEC board.
# After changing this, delete the build folder and compile again.
set(CTEC_SIMULATION 1)
# ------------------------------------------------------------------

include(pico_sdk_import.cmake)

project(ctec_firmware C CXX ASM)

pico_sdk_init()

add_executable(ctec_firmware
    src/main.c
    src/control.c
    src/protocol.c
    src/pid.c
    src/tec.c
    src/tec_logic.c
    src/sim_plant.c
    src/hw_sim.c
    src/hw_real.c
    src/max31865.c
    src/bme280.c
    src/ds18b20.c
)

if (CTEC_SIMULATION)
    target_compile_definitions(ctec_firmware PRIVATE CTEC_SIMULATION=1)
endif()

target_compile_options(ctec_firmware PRIVATE -Wall -Wextra)

target_link_libraries(ctec_firmware
    pico_stdlib
    hardware_pwm
    hardware_spi
    hardware_i2c
    hardware_watchdog
)

# printf / commands over USB, not UART
pico_enable_stdio_usb(ctec_firmware 1)
pico_enable_stdio_uart(ctec_firmware 0)

pico_add_extra_outputs(ctec_firmware)
