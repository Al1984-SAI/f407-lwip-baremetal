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
| 1 | Clock 168 MHz, SysTick 1 ms, USART1 console, RMII bring-up, PHY scan/init over MDIO, link monitor | ✅ tested on hardware: 100 Mbit/s full duplex |
| 2 | ETH DMA descriptors, `ethernetif` port, lwIP 2.1.3 `NO_SYS=1`, static IP, ping, UDP echo (port 7) | ✅ tested: ping 1472 B 0% loss, UDP echo, 0 RX errors |
| 3 | TCP echo (port 7, raw API), iperf2 server (port 5001) | ✅ tested: TCP echo, iperf RX **94.4 Mbit/s** (wire speed) |
| 4 | DHCP, checksum offload (IPCO/CIC), ETH RX interrupt flag | ⏳ |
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

## Running

Default network setup (board cable plugged straight into the PC):

| | Address |
|---|---|
| PC Ethernet adapter | `192.168.10.1` / `255.255.255.0`, no gateway |
| Board | `192.168.10.10` (edit `net/net_config.h`) |

1. Connect a USB-RS232 adapter to the DB9 (USART1), 115200 8N1.
2. Flash, reset. Expected console output:

```
=== f407-lwip-baremetal v0.3.0 ===
SYSCLK: 168000000 Hz (HSE 25 MHz + PLL)
ETH: DP83848 ID 0x2000:0x5C90 at addr 1, RMII, autoneg started
lwIP 2.1.3: IP 192.168.10.10 mask 255.255.255.0 gw 192.168.10.1
MAC 02:80:xx:xx:xx:xx
UDP echo: listening on port 7
TCP echo: listening on port 7
iperf2 server: port 5001 (PC: iperf -c <board ip>)
Try: ping 192.168.10.10
[1834 ms] LINK UP: 100 Mbit/s full-duplex
```

3. `ping 192.168.10.10` from the PC.
4. UDP echo: send any datagram to `192.168.10.10:7`, it comes back unchanged.
5. TCP echo: PuTTY, connection type *Raw*, `192.168.10.10` port `7`.
6. Throughput: iperf **2** (not iperf3) on the PC: `iperf -c 192.168.10.10 -t 10`.
7. Console keys: `s` link state, MAC/DMA and service counters, `r` PHY register dump.

The MAC address is locally administered and derived from the STM32 unique ID,
so several boards can share one network.

## Measured results (JZ-F407VET6, direct cable to PC, 100 Mbit/s full duplex)

| Test | Result |
|---|---|
| `ping -l 1472 -n 20` | 20/20, < 1 ms |
| UDP echo, port 7 | OK |
| TCP echo, port 7 (PuTTY Raw) | OK |
| iperf 2.2.2 client on PC → board, 10 s | 118 358 040 bytes in 10 029 ms = **94.40 Mbit/s** |
| MAC/DMA counters after tests | 0 RX errors, 0 RBUS, 0 TX busy |

94.4 Mbit/s is the practical TCP goodput limit of 100BASE-TX: the copy-based
driver with software checksums is limited by the wire, not by the CPU.

## License

MIT, see [LICENSE](LICENSE). Vendored CMSIS (Apache-2.0) and lwIP (BSD-3-Clause) keep their own licenses.
