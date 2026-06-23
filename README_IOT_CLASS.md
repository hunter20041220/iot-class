# IoT Class XiaoZhi ESP32-S3 Project

This repository is the course project source tree for a XiaoZhi-based ESP32-S3
voice interaction device.

## Current Hardware

- Main controller: ESP32-S3 development board, 22 pins per side
- Microphone: INMP441 I2S microphone module, 6 pins
- Speaker amplifier: MAX98357 I2S amplifier module, 7 pins
- Display: 0.96 inch OLED, 4 pins, I2C
- Sensor: DHT11 temperature and humidity module, 4 pins
- RFID: RC522 RFID module, 8 pins
- LEDs: blue, green, yellow external LEDs

The authoritative GPIO record is in
[`docs/iot-class-hardware.md`](docs/iot-class-hardware.md).

## Current Firmware Target

- Board config: `main/boards/bread-compact-wifi`
- ESP-IDF target: ESP32-S3
- Base XiaoZhi release: v2.2.6 bread compact Wi-Fi

## Build Locally

The local ESP-IDF environment is kept outside this repository under the project
workspace directory.

```powershell
$env:IDF_PATH='D:\progress\xiaozhi\esp-idf'
$env:IDF_TOOLS_PATH='D:\progress\xiaozhi\.espressif'
& 'D:\progress\xiaozhi\esp-idf\export.ps1'
python 'D:\progress\xiaozhi\esp-idf\tools\idf.py' build
```

## Flash Locally

Replace `COM4` with the actual serial port shown in Windows Device Manager.

```powershell
$env:IDF_PATH='D:\progress\xiaozhi\esp-idf'
$env:IDF_TOOLS_PATH='D:\progress\xiaozhi\.espressif'
& 'D:\progress\xiaozhi\esp-idf\export.ps1'
python 'D:\progress\xiaozhi\esp-idf\tools\idf.py' -p COM4 -b 115200 flash
```

Use low baud rate flashing when the serial connection is unstable.
