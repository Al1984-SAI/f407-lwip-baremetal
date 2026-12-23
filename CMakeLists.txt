cmake_minimum_required(VERSION 3.20)

if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake)
endif()

project(f407-lwip-baremetal VERSION 0.7.0 LANGUAGES C ASM)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# Paths
# ---------------------------------------------------------------------------
set(BOARD_DIR    ${CMAKE_CURRENT_SOURCE_DIR}/board/jz_f407vet6)
set(PLATFORM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/platform)
set(LINKER_SCRIPT ${PLATFORM_DIR}/linker/gcc/stm32f407vetx_flash.ld)
set(LWIP_DIR     ${CMAKE_CURRENT_SOURCE_DIR}/ext/lwip)

if(NOT EXISTS ${LWIP_DIR}/src/core/init.c)
    message(FATAL_ERROR "lwIP not found. Run: git submodule update --init --recursive")
endif()

# lwIP: core + IPv4 + Ethernet (NO_SYS=1, raw API). Unused modules are
# compiled but empty: every file is guarded by its LWIP_xxx option.
file(GLOB LWIP_CORE_SRCS ${LWIP_DIR}/src/core/*.c)
file(GLOB LWIP_IPV4_SRCS ${LWIP_DIR}/src/core/ipv4/*.c)
set(LWIP_SRCS
    ${LWIP_CORE_SRCS}
    ${LWIP_IPV4_SRCS}
    ${LWIP_DIR}/src/netif/ethernet.c
    ${LWIP_DIR}/src/apps/lwiperf/lwiperf.c
)

# ---------------------------------------------------------------------------
# MCU flags
# ---------------------------------------------------------------------------
set(MCU_FLAGS -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard)

add_executable(${PROJECT_NAME}
    app/main.c
    app/console.c
    board/jz_f407vet6/board.c
    drivers/systick.c
    drivers/uart.c
    drivers/servo.c
    drivers/camera.c
    drivers/cam_parser.c
    drivers/eth_mac.c
    drivers/phy_dp83848.c
    net/ethernetif.c
    net/net_app.c
    net/tcp_echo.c
    platform/cmsis/system_stm32f4xx.c
    platform/newlib_stubs.c
    platform/startup/gcc/startup_stm32f407xx.s
    ${LWIP_SRCS}
)

# Third-party code: do not drown our warnings in lwIP's
set_source_files_properties(${LWIP_SRCS} PROPERTIES COMPILE_OPTIONS "-w")

set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX ".elf")

target_include_directories(${PROJECT_NAME} PRIVATE
    app
    drivers
    net
    ${LWIP_DIR}/src/include
    ${BOARD_DIR}
    ${PLATFORM_DIR}/cmsis/core
    ${PLATFORM_DIR}/cmsis/device
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    STM32F407xx
    HSE_VALUE=25000000U
    $<$<CONFIG:Debug>:DEBUG>
)

target_compile_options(${PROJECT_NAME} PRIVATE
    ${MCU_FLAGS}
    -ffunction-sections -fdata-sections
    -Wall -Wextra -Wshadow -Wundef -Wdouble-promotion
    $<$<COMPILE_LANGUAGE:ASM>:-x assembler-with-cpp>
    $<$<CONFIG:Debug>:-Og -g3>
    $<$<CONFIG:Release>:-O2 -g>
)

target_link_options(${PROJECT_NAME} PRIVATE
    ${MCU_FLAGS}
    -T${LINKER_SCRIPT}
    --specs=nano.specs
    -Wl,--gc-sections
    -Wl,-Map=${PROJECT_NAME}.map,--cref
    -Wl,--print-memory-usage
    -Wl,--no-warn-rwx-segments
)

# ---------------------------------------------------------------------------
# Post-build: .hex, .bin, size
# ---------------------------------------------------------------------------
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:${PROJECT_NAME}> ${PROJECT_NAME}.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${PROJECT_NAME}> ${PROJECT_NAME}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}>
    COMMENT "Generating ${PROJECT_NAME}.hex / .bin"
)
