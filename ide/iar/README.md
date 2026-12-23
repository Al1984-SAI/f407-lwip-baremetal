# IAR Embedded Workbench project

The IAR workspace lives in this folder and uses the **same sources** as the
CMake/GCC build. Only the startup file and the linker configuration differ:

| | GCC | IAR |
|---|---|---|
| Startup | `platform/startup/gcc/startup_stm32f407xx.s` | `platform/startup/iar/startup_stm32f407xx.s` |
| Linker | `platform/linker/gcc/stm32f407vetx_flash.ld` | `platform/linker/iar/stm32f407xx_flash.icf` |
| Syscalls | `platform/newlib_stubs.c` | not needed (DLIB) |

## Creating the project (one time)

1. **Project → Create New Project → Empty project**, save as
   `ide/iar/f407-lwip-baremetal.ewp`, workspace `ide/iar/f407-lwip-baremetal.eww`.
2. **Options → General Options**
   - Target → Device: `ST STM32F407VE`
   - Target → FPU: `VFPv4 single precision`
   - Library Configuration → Library: `Normal` (needed for `vsnprintf`)
3. **Options → C/C++ Compiler → Preprocessor**
   - Defined symbols:
     ```
     STM32F407xx
     HSE_VALUE=25000000U
     ```
   - Additional include directories:
     ```
     $PROJ_DIR$\..\..\app
     $PROJ_DIR$\..\..\drivers
     $PROJ_DIR$\..\..\net
     $PROJ_DIR$\..\..\ext\lwip\src\include
     $PROJ_DIR$\..\..\board\jz_f407vet6
     $PROJ_DIR$\..\..\platform\cmsis\core
     $PROJ_DIR$\..\..\platform\cmsis\device
     ```
   - Language 1: C11 (Standard C), allow IAR extensions
4. **Options → Linker → Config**: override default,
   `$PROJ_DIR$\..\..\platform\linker\iar\stm32f407xx_flash.icf`
5. **Options → Output Converter**: generate `Intel extended` hex.
6. **Options → Debugger**: J-Link/J-Trace or ST-LINK, interface SWD,
   *Download → Verify download*.
7. Add groups and files (use *Add Files*, paths are stored relative to `$PROJ_DIR$`):

   | Group | Files |
   |---|---|
   | app | `app/main.c`, `app/console.c` |
   | board | `board/jz_f407vet6/board.c` |
   | drivers | `drivers/systick.c`, `drivers/uart.c`, `drivers/servo.c`, `drivers/camera.c`, `drivers/cam_parser.c`, `drivers/eth_mac.c`, `drivers/phy_dp83848.c` |
   | net | `net/ethernetif.c`, `net/net_app.c`, `net/tcp_echo.c` |
   | lwip/core | all `ext/lwip/src/core/*.c` (not the `ipv6` folder) |
   | lwip/ipv4 | all `ext/lwip/src/core/ipv4/*.c` |
   | lwip/netif | `ext/lwip/src/netif/ethernet.c` only |
   | lwip/apps | `ext/lwip/src/apps/lwiperf/lwiperf.c` |
   | platform | `platform/cmsis/system_stm32f4xx.c`, `platform/startup/iar/startup_stm32f407xx.s` |

   Do **not** add `platform/newlib_stubs.c` or the GCC startup file.
   Unused lwIP modules (dhcp, dns, igmp, altcp...) can stay in the groups:
   each file is empty unless its `LWIP_xxx` option is enabled in `net/lwipopts.h`.
   Optional: right-click the lwip groups → Options → C/C++ Compiler →
   Diagnostics, suppress warnings for third-party code.

Commit `*.eww`, `*.ewp`, `*.ewd`. Everything else IAR creates
(`Debug/`, `settings/`, `*.dep`) is ignored by `.gitignore`.

When new source files are added to `CMakeLists.txt`, add them to the
matching IAR group too.
