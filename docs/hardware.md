# JZ-F407VET6 board: hardware notes

Notes taken from the vendor schematic (`STM32F407VET6.SchDoc`, 2017-10-18) and
checked against the vendor Ethernet examples.

## Clocks

| Source | Value | Use |
|---|---|---|
| X1 | 25 MHz crystal | HSE → PLL (M=25, N=336, P=2, Q=7) → 168 MHz SYSCLK, 48 MHz USB |
| Y2 | 50 MHz oscillator | RMII REF_CLK → PA1 and DP83848 X1 (pin 34) |
| Y1 | 32.768 kHz | LSE / RTC, CR battery on VBAT |

Bus clocks: HCLK 168 MHz, APB1 42 MHz, APB2 84 MHz.

## Ethernet: DP83848IVV, RMII

| Signal | MCU pin | AF | Note |
|---|---|---|---|
| REF_CLK | PA1 | 11 | from Y2 50 MHz |
| MDIO | PA2 | 11 | 1.5 kΩ pull-up (R42) |
| CRS_DV | PA7 | 11 | via 0 Ω R47/R48 to PHY pins 39/40 |
| MDC | PC1 | 11 | |
| RXD0 | PC4 | 11 | 33 Ω series |
| RXD1 | PC5 | 11 | 33 Ω series |
| TX_EN | PB11 | 11 | 33 Ω series |
| TXD0 | PB12 | 11 | 33 Ω series |
| TXD1 | PB13 | 11 | 33 Ω series |
| RESET_N | NRST | – | PHY reset together with MCU |
| PWRDN/INT | – | – | not connected → poll link over MDIO |

PHY straps:

- **RMII mode**: MII_MODE (pin 39) pulled up by R44 2.2 kΩ through R46. Check with RBR (0x17) bit 5 = 1.
- **PHY address 0x01**: PHYAD0 (COL) internal pull-up, PHYAD1..4 internal pull-down.
- **Auto-negotiation enabled**: AN_EN pulled up through the ACT LED.
- LINK/ACT LEDs are wired to the HR911105A jack, no firmware needed.

Expected MDIO values: PHYIDR1 = `0x2000`, PHYIDR2 = `0x5C9x`.

Gotchas:

1. `SYSCFG->PMC.MII_RMII_SEL` must be set **before** the ETH MAC clocks are enabled.
2. `ETH->DMABMR.SR` clears only when REF_CLK is running. Always wait with a timeout.
3. Ethernet DMA cannot access CCM RAM (0x1000_0000). Descriptors and buffers go in SRAM.

## Other peripherals

| Function | Pins | Part | Note |
|---|---|---|---|
| Console | USART1 PA9 TX / PA10 RX (AF7) | MAX232 → DB9 | 115200 8N1 |
| RS-485 | USART2 PD5 TX / PD6 RX, DE+/RE on PD7 | MAX3485 | 120 Ω via J1 |
| CAN1 | PD1 TX / PD0 RX (AF9) | TJA1050 (5 V) | 120 Ω via J3 |
| CAN2 | PB6 TX / PB5 RX (AF9) | TJA1050 (5 V) | 120 Ω via J4; needs CAN1 clock enabled |
| SPI flash | SPI2 PB10 SCK / PC2 MISO / PC3 MOSI, CS PE3 | W25Q128 | |
| EEPROM | I2C1 PB8 SCL / PB9 SDA | AT24C02 | |
| SD card | SDIO PC8..PC12, PD2 CMD, detect PD3 | | 4-bit |
| USB FS | PA11 / PA12 | | OTG_FS |
| USB (CN3) | PB14 / PB15 | | OTG_HS with internal FS PHY |
| LEDs | PE13 / PE14 / PE15 | | active low |
| Keys | PE10 / PE11 / PE12 | | active low, 3.3 kΩ pull-up |
| 1-Wire | PE2 | DS18B20 socket | |
| NRF24L01 | SPI2 + PE7 CE / PE8 CSN / PE9 IRQ | header P3 | |
| Debug | JTAG 20-pin | | SWD on PA13/PA14 |

The TJA1050 RXD outputs are 5 V. PD0 and PB5 are 5 V tolerant (FT), so this is fine.

## Servo, PIR and OV7670 camera (jumper wires, headers P4 and P5)

| Signal | Pin | Header | Note |
|---|---|---|---|
| Servo SG90 | PB1 | P5 "B1" | TIM3_CH4, separate 5 V supply, common GND |
| PIR SR505 OUT | PA0 | P4 "A0" | 5 V supply, 3.3 V output |
| Camera D0..D7 | PD8..PD15 | P5 "D8".."D15" | one port, read by DMA |
| Camera HS (HREF) | PD4 | P4 "D4" | must be on port D, sampled with the data |
| Camera PLK (PCLK) | PC6 | P5 "C6" | TIM8_CH1 capture -> DMA2 Stream2 channel 7 |
| Camera XLK (XCLK) | PA8 | P5 "A8" | MCO1, 12.5 MHz |
| Camera VS (VSYNC) | PB7 | P4 "B7" | EXTI7 |
| Camera SCL / SDA | PC0 / PA3 | P4 "C0" / "A3" | bit-banged SCCB, internal pull-ups |
| Camera RET / PWDN | PA5 / PA6 | P4 "A5" / "A6" | |
| Camera 3.3V / DGND | 3V3 / GND | P5 | **3.3 V only** |

DCMI is not used because DCMI_D5 (PB6) is not routed to the headers.
