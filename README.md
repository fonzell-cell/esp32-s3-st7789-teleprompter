# ESP32-S3 ST7789 提词器固件

适用于 ESP32-S3 和 2.4 英寸 ST7789（横屏 320×240）的 Arduino 固件。仓库包含完整提词器固件和独立的屏幕连线检查程序；不包含手机 App、PCB 工程或二进制固件。

## 仓库内容

- `Teleprompter/`：提词器 Arduino 草图及其 `.cpp`、`.h` 文件。
- `ScreenCheck/`：ST7789 屏幕与 PCB SPI 链路检查草图。
- `tools/`：重新生成点阵字库的脚本和字符列表。
- `FONT_LICENSES/`：点阵字库的来源和许可说明。

## 接线

| ST7789 | ESP32-S3 |
| --- | --- |
| SCL / SCLK | GPIO12 |
| SDA / MOSI | GPIO11 |
| CS | GPIO10 |
| A0 / DC | GPIO9 |
| RESET | GPIO8 |
| BL | GPIO7 |
| VCC | 3.3 V |
| GND | GND |

开发板从 USB-C 口供电。屏幕 VCC 接 3.3 V；不要把 USB 的 D+、D− 数据脚当作电源脚。

## Arduino IDE 配置

1. 安装 ESP32 Arduino Core，以及 **Adafruit GFX Library** 和 **Adafruit ST7735 and ST7789 Library**。
2. 开发板选择 `ESP32S3 Dev Module`，并按下表设置：

   | Arduino IDE 选项 | 设置 |
   | --- | --- |
   | USB Mode | Hardware CDC and JTAG |
   | USB CDC On Boot | Enabled |
   | Flash Size | 16 MB |
   | Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
   | PSRAM | OPI PSRAM |
   | Upload Mode | UART0 / Hardware CDC |

3. 先打开 `ScreenCheck/ScreenCheck.ino` 并烧录。它会显示颜色和 `PCB SPI OK`，便于先确认屏幕链路。
4. 屏幕检查通过后，打开 `Teleprompter/Teleprompter.ino`，保持上述配置并烧录。

原开发环境使用 ESP32 Arduino Core `3.3.13-cn`、Adafruit GFX `2.0.0` 和 Adafruit ST7735/ST7789 `1.12.0`。完整固件使用 ESP32-S3 的 PSRAM 存放整帧缓冲区；不同 Arduino Core 版本的菜单名称可能略有不同。

## 使用

启动完整固件后，设备会建立 Wi-Fi 热点：

- SSID：`PROMPTER`
- 初始密码：`prompter123`
- 控制网页：`http://192.168.4.1`

网页支持输入文本、导入 TXT、手动翻页及设置自动翻页；自动翻页停留时间可设为 1–100 秒。手机 App 不在本仓库中。固件还提供 BLE GATT 接口，可用于传送全文和手动翻页；UUID 与数据协议见 `Teleprompter/board_config.h` 和 `Teleprompter/ble_link.cpp`。

这个固件建立的是本地热点，本身不提供互联网连接。Wi-Fi 密码是固件中的默认值，制作自己的设备时请在 `Teleprompter/board_config.h` 修改 `AP_PASSWORD` 并重新烧录。

## 许可

项目固件代码、工具和文档采用 MIT License。`Teleprompter/font24_data.h` 的点阵字库和 `tools/glyphs.txt` 使用 SIL Open Font License 1.1，来源和版权信息见 [`FONT_LICENSES/README.md`](FONT_LICENSES/README.md)。
