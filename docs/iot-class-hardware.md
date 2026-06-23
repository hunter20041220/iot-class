# IoT Class Hardware Pin Map

This file is the authoritative hardware record for this project. Check this
table before adding any new module so GPIO assignments are not reused by
mistake.

## Project Behavior

- Default boot mode: XiaoZhi normal voice conversation.
- RFID mode: after an authorized RC522 card is detected, local hardware control
  can be enabled later.
- DHT11: read temperature and humidity locally, then show the reading on the
  OLED. Voice TTS for local sensor answers can be improved later.

## Main Controller

| Item | Value |
| --- | --- |
| MCU board | ESP32-S3 development board, 22 pins per side |
| Firmware target | `bread-compact-wifi` custom build |
| Source config | `main/boards/bread-compact-wifi/config.h` |

Avoid using GPIO19/GPIO20 for ordinary modules because many ESP32-S3 boards
reserve them for native USB D-/D+.

## GPIO Allocation

| Function | Module | Module pin | ESP32-S3 pin | Status / note |
| --- | --- | --- | --- | --- |
| I2S microphone WS | INMP441 | WS / LRCL | GPIO4 | In use |
| I2S microphone SCK | INMP441 | SCK / BCLK | GPIO5 | In use |
| I2S microphone data | INMP441 | SD / DOUT | GPIO6 | In use |
| I2S speaker data | MAX98357 | DIN | GPIO7 | In use |
| I2S speaker BCLK | MAX98357 | BCLK | GPIO15 | In use |
| I2S speaker LRCK | MAX98357 | LRC / LRCLK | GPIO16 | In use |
| OLED I2C data | 0.96 inch OLED | SDA | GPIO41 | In use |
| OLED I2C clock | 0.96 inch OLED | SCL | GPIO42 | In use |
| DHT11 data | DHT11 4-pin module | DATA / OUT / S | GPIO10 | In use |
| Blue LED control | Blue LED | Signal / anode side | GPIO8 | Planned |
| Green LED control | Green LED | Signal / anode side | GPIO9 | Planned |
| Yellow LED control | Yellow LED | Signal / anode side | GPIO18 | Planned |
| RC522 SPI CS | RC522 RFID | SDA / SS / CS | GPIO11 | Planned |
| RC522 SPI SCK | RC522 RFID | SCK | GPIO12 | Planned |
| RC522 SPI MOSI | RC522 RFID | MOSI | GPIO13 | Planned |
| RC522 SPI MISO | RC522 RFID | MISO | GPIO14 | Planned |
| RC522 reset | RC522 RFID | RST | GPIO21 | Planned |
| RC522 interrupt | RC522 RFID | IRQ | Not connected | Optional |
| Boot button | On-board button | BOOT / FLASH | GPIO0 | Board button |
| Touch/PTT button | Optional external button | Button to GND | GPIO47 | Existing firmware function |
| Volume up button | Optional external button | Button to GND | GPIO40 | Existing firmware function |
| Volume down button | Optional external button | Button to GND | GPIO39 | Existing firmware function |
| Built-in RGB LED | Board built-in LED | Data | GPIO48 | Existing firmware status LED |

## RC522 RFID Wiring

RC522 must use 3.3 V power. Do not connect RC522 VCC to 5 V.

| RC522 pin | ESP32-S3 connection | Note |
| --- | --- | --- |
| VCC / 3.3V | 3V3 | Power |
| GND | GND | Common ground |
| RST | GPIO21 | Reset |
| SDA / SS / CS | GPIO11 | SPI chip select |
| SCK | GPIO12 | SPI clock |
| MOSI | GPIO13 | SPI MOSI |
| MISO | GPIO14 | SPI MISO |
| IRQ | Not connected | Optional |

## LED Wiring

For bare LEDs:

```text
ESP32-S3 GPIO ---- 220R to 1k resistor ---- LED long leg / anode
LED short leg / cathode ---- GND
```

Current LED pins:

```text
GPIO8  -> blue LED
GPIO9  -> green LED
GPIO18 -> yellow LED
```

If using an LED module instead of a bare LED:

```text
S / IN -> ESP32-S3 GPIO
VCC    -> 3V3
GND    -> GND
```

Some LED modules are active-low. If a module is active-low, GPIO output `0`
turns it on and GPIO output `1` turns it off. The current code assumes
active-high.

## DHT11 Wiring

| DHT11 pin | ESP32-S3 connection |
| --- | --- |
| VCC / + | 3V3 |
| DATA / OUT / S | GPIO10 |
| NC | Not connected |
| GND / - | GND |

Many DHT11 modules already include a pull-up resistor. If reads are unstable,
add 4.7k to 10k between DATA and 3V3.

## INMP441 Wiring

| INMP441 pin | ESP32-S3 connection |
| --- | --- |
| VCC | 3V3 |
| GND | GND |
| WS / LRCL | GPIO4 |
| SCK / BCLK | GPIO5 |
| SD / DOUT | GPIO6 |
| L/R | GND |

## MAX98357 Wiring

| MAX98357 pin | ESP32-S3 connection |
| --- | --- |
| VIN | 5V / VIN |
| GND | GND |
| DIN | GPIO7 |
| BCLK | GPIO15 |
| LRC / LRCLK | GPIO16 |
| SD | 3V3 or leave unconnected if module already enables output |
| GAIN | Leave unconnected first |

## OLED Wiring

| OLED pin | ESP32-S3 connection |
| --- | --- |
| VCC | 3V3 |
| GND | GND |
| SDA | GPIO41 |
| SCL | GPIO42 |

## Free / Reserved GPIO Notes

| GPIO | Status |
| --- | --- |
| GPIO0 | Boot button, avoid external modules |
| GPIO1, GPIO2, GPIO3 | Currently free, but avoid unless needed |
| GPIO19, GPIO20 | Avoid, often native USB |
| GPIO38 | Currently free |
| GPIO39, GPIO40, GPIO47 | Existing optional buttons |
| GPIO45, GPIO46 | Avoid if possible, strapping-related on many ESP32-S3 boards |
| GPIO48 | Built-in RGB LED |
