# f407-lwip-baremetal

[![build](../../actions/workflows/build.yml/badge.svg)](../../actions/workflows/build.yml)

Bare-metal Ethernet for STM32F407 + DP83848 (RMII) with lwIP 2.1 in `NO_SYS=1` mode.
There is no RTOS and no HAL: CMSIS register access, a cooperative superloop
and interrupt handlers that only set flags.

Target hardware: **JZ-F407VET6** industrial development board
(STM32F407VET6, DP83848IVV, RS-485, 2× CAN, RS-232). See [docs/hardware.md](docs/hardware.md).

## Status / roadmap

| Step | Content | State |
|---|---|---|
| 1 | Clock 168 MHz, SysTick 1 ms, USART1 console, RMII bring-up, PHY scan/init over MDIO, link monitor | ✅ builds, needs a hardware test |
| 2 | ETH DMA descriptors, `ethernetif` port, lwIP 2.1.3 `NO_SYS=1`, static IP, ping | ⏳ |
| 3 | UDP echo, TCP echo (raw API) | ⏳ |
| 4 | DHCP, link-change handling, statistics in the console | ⏳ |
| 5 | Modbus TCP ↔ RS-485 gateway, CAN ↔ UDP bridge | 💡 |

## Repository layout

```
app/                 application: main superloop, console
board/jz_f407vet6/   board pin map, clock tree, LEDs, keys
drivers/             register-level drivers: gpio, systick, uart, eth_mac, phy_dp83848
net/                 lwIP port: lwipopts.h, arch/cc.h, ethernetif.c (step 2)
platform/
  cmsis/core/        Arm CMSIS-Core headers (vendored)
  cmsis/device/      ST STM32F4 device headers (vendored)
  startup/{gcc,iar}/ startup code per toolchain
  linker/{gcc,iar}/  linker script / ICF per toolchain
ext/lwip/            lwIP, git submodule pinned to STABLE-2_1_3_RELEASE
cmake/               arm-none-eabi toolchain file
ide/iar/             IAR Embedded Workbench workspace
docs/                hardware notes
.github/workflows/   CI: GCC build on every push
```

## Getting the code

```sh
git clone --recursive https://github.com/<user>/f407-lwip-baremetal.git
# or, after a plain clone:
git submodule update --init --recursive
```

## Build with GCC + CMake

Requirements: `arm-none-eabi-gcc` 10+, CMake 3.20+, Ninja or Make.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
# output: build/f407-lwip-baremetal.elf / .hex / .bin / .map
```

## Build with IAR

Open `ide/iar/f407-lwip-baremetal.eww` (EWARM 9.x). Setup notes are in [ide/iar/README.md](ide/iar/README.md).

## Running step 1

1. Connect a USB-RS232 adapter to the DB9 (USART1), 115200 8N1.
2. Flash, reset. Expected console output:

```
=== f407-lwip-baremetal v0.1.0 ===
SYSCLK: 168000000 Hz (HSE 25 MHz + PLL)
ETH MAC: reset OK, RMII REF_CLK present
PHY: found at addr 1, ID 0x2000:0x5C90 (DP83848)
PHY: init OK
  reg 0x00 = 0x3100
  ...
[1834 ms] LINK UP: 100 Mbit/s full-duplex, autoneg done
```

3. Plug and unplug the cable: link changes are printed and LED2 follows the link.
   LED1 blinks at 1 Hz while the superloop runs. Press `r` in the terminal to dump the PHY registers.

## License

MIT, see [LICENSE](LICENSE). Vendored CMSIS (Apache-2.0) and lwIP (BSD-3-Clause) keep their own licenses.
