# Z10Clock · 六款黑白墨水屏表盘

一台用 ESP8266 和 2.9 英寸 T5 墨水屏制作的时钟。联网校时后，每分钟刷新时间，每到整点自动换一款表盘。六小时内，每款表盘都会出现一次。

![六款表盘的像素预览，依次是山水轻舟、海岸灯塔、翻页钟、双显指针、窗边猫和城市列车](docs/images/themes.png)

[表盘设计](#表盘设计) · [接线](#接线) · [编译和刷写](#编译和刷写) · [首次配网](#首次配网) · [自定义表盘](#自定义表盘)

想先看效果？下载仓库并解压，用浏览器打开 [extras/DialDesigner.html](extras/DialDesigner.html)。选中任意表盘，点「切换昼夜」或「下一个整点」查看变化。预览页可以离线使用，无需连接开发板。

## 表盘设计

「山水轻舟」的概念图把时间放在左侧，右侧留给山、松和帆船。日期、星期和联网状态共用底部一行。

![山水轻舟概念设计，左侧显示大号时间，右侧是松树、山峰和帆船](docs/images/concept.png)

落到 **296 × 128** 的黑白屏上，山体用疏密不同的像素表现明暗。下面是同一款表盘的两种场景，点击图片可以放大查看。

| 日景 · 06:00 至 17:59 | 夜景 · 18:00 至次日 05:59 |
| :---: | :---: |
| ![山水轻舟日景，远山上方有太阳和飞鸟](docs/images/landscape-day.png) | ![山水轻舟夜景，远山上方有弯月和星星](docs/images/landscape-night.png) |

| 串口编号 | 表盘 | 画面 |
| --- | --- | --- |
| `theme=0` | 山水轻舟 | 松石、帆船与山峦，随昼夜更换天空 |
| `theme=1` | 海岸灯塔 | 夜里灯塔点亮，海面上方出现星月 |
| `theme=2` | 翻页钟 | 四块黑底白字的数字牌，中间保留翻页分缝 |
| `theme=3` | 双显指针 | 左边是指针钟，右边是数字时间，时针每分钟移动一次 |
| `theme=4` | 窗边猫 | 圆笔画数字配拱窗、猫和盆栽，窗外有昼夜变化 |
| `theme=5` | 城市列车 | 电子数字下方是列车、高架桥和城市天际线 |

### 整点轮换与刷新

- 每天按本地时间从 0 点、6 点、12 点、18 点开始新一轮。每轮打乱六款表盘的顺序，两轮交界也不会连续显示同一款。
- 顺序由设备编号和本地时间决定。比如 08:26 开机，首次校时后显示 8 点的表盘，09:00 再切换。同一小时重启并重新校时后，仍显示原来的表盘。
- 首次显示、退出设置和切换表盘时全刷。平时每分钟局刷，连续局刷 29 次后再全刷一次。ESP8266 保持运行，未启用深度休眠。
- 校时成功后断网也能走时和换表盘，Wi-Fi 图标会在下次刷新时出现斜线。重新上电后需要联网校时。

## 接线

适配 **4 MB Flash 的 ESP8266** 和 **GDEW029T5** 黑白墨水屏，驱动为 `GxEPD2_290_T5`。引脚编号使用 ESP8266 的 GPIO 编号，见 [Board.h](Z10Clock/Board.h)。

| 信号 | GPIO |
| --- | ---: |
| 屏幕 CS | 15 |
| 屏幕 DC | 0 |
| 屏幕 RST | 2 |
| 屏幕 BUSY | 4 |
| SPI SCK | 14 |
| SPI MOSI | 13 |
| OK 配网键，按下为低电平 | 3 |

GPIO3 与串口 RX 共用，固件只使用 TX 输出日志。串口波特率为 `115200`，每次绘制会输出日期、时间和表盘编号。

## 编译和刷写

在 Arduino IDE 的开发板管理器中安装 ESP8266 Arduino Core 3.1.2，在库管理器中安装 GxEPD2 1.6.3、Adafruit GFX Library 1.12.0 和 Adafruit BusIO 1.17.0。打开 [Z10Clock/Z10Clock.ino](Z10Clock/Z10Clock.ino)，按下表设置后选择串口并上传。

| Arduino IDE 选项 | 设置 |
| --- | --- |
| Board | Generic ESP8266 Module |
| CPU Frequency | 80 MHz |
| Flash Frequency | 40 MHz |
| Flash Mode | DIO |
| Flash Size | 4MB (FS:2MB OTA:~1019KB) |
| Erase Flash | Only Sketch |

<details>
<summary>使用 Arduino CLI 编译</summary>

在仓库根目录运行以下命令。

```sh
arduino-cli core update-index --additional-urls https://arduino.esp8266.com/stable/package_esp8266com_index.json
arduino-cli core install esp8266:esp8266@3.1.2 --additional-urls https://arduino.esp8266.com/stable/package_esp8266com_index.json
arduino-cli lib install "GxEPD2@1.6.3" "Adafruit GFX Library@1.12.0" "Adafruit BusIO@1.17.0"
arduino-cli compile --fqbn "esp8266:esp8266:generic:xtal=80,FlashFreq=40,FlashMode=dio,eesz=4M2M" --output-dir build Z10Clock
```

生成的 `build/Z10Clock.ino.bin` 从地址 `0x000000` 刷写。所有表盘图形都已编入固件，无需额外上传文件系统镜像。

</details>

## 首次配网

1. 首次开机且没有已保存的网络时，屏幕会显示 `Z10-Clock-…` 热点名称和临时密码。用手机连接这个热点。
2. 在浏览器打开 `http://192.168.4.1`，填入 2.4 GHz Wi-Fi 名称和密码。北京时间的 UTC 偏移为 `480` 分钟。
3. 点「应用设置并返回时钟」。设备联网并完成 NTP 校时后就会显示当前时间。

长按 **OK 约 1.5 秒** 或开机时按住 OK，可以再次打开设置，修改 NTP 服务器、UTC 偏移、12/24 小时制和屏幕方向。时区使用固定偏移量。

设置保存在 LittleFS 的 `/z10-clock.cfg`。固件只会在文件系统区域完全擦空时初始化 LittleFS。若无法挂载，设置仅在本次开机期间有效。请妥善保管包含配网信息的 Flash 备份。

### 可选的固定 Wi-Fi

在 Windows 上双击 [Z10Clock/Set-WiFi.cmd](Z10Clock/Set-WiFi.cmd)，填写网络信息并保存。也可以在 `Z10Clock.ino` 旁手动创建 `WifiLocal.h`，把示例值换成自己的网络信息。

```cpp
#pragma once
#define Z10_FIXED_SSID "your-network"
#define Z10_FIXED_PASSWORD "your-password"
```

网络名称为 1 至 32 个 UTF-8 字节。密码为 8 至 63 个可打印 ASCII 字符或 64 位十六进制密钥。开放网络使用空字符串。

重新编译刷写后，时钟会直接连接指定网络，连续 25 秒未连接会重试。长按 OK 仍可调整时间和显示选项。要恢复网页配网，移走 `WifiLocal.h` 后重新编译并刷写。

**请勿提交或分享 `WifiLocal.h`、含密码的固件和编译缓存。** 仓库已在 [.gitignore](.gitignore) 中排除本地配网文件和常见编译产物。

## 自定义表盘

1. 在 [离线设计器](extras/DialDesigner.html) 中调整日期、时间、网络状态和表盘，点击「导出原尺寸 PNG」查看 296 × 128 的预览图。
2. 若要修改图形，可编辑设计器源码里的 `layouts`、`plate`、`fonts` 和 `compose`。重新打开页面，点击「导出固件字模」，替换 [Z10Clock/DialArt.h](Z10Clock/DialArt.h) 后重新编译。
3. [ClockFace.cpp](Z10Clock/ClockFace.cpp) 负责绘制表盘，[ThemeSchedule.h](Z10Clock/ThemeSchedule.h) 负责决定每小时显示哪一款。添加新主题时，需要同步更新设计器与固件中的轮换逻辑。

预览页会独立生成演示顺序。操作预览页不会更改设备设置。

### 参考资料

[GxEPD2 T5 驱动](https://github.com/ZinggJM/GxEPD2/blob/1.6.3/src/epd/GxEPD2_290_T5.h) · [ESP8266 LittleFS](https://arduino-esp8266.readthedocs.io/en/3.1.2/filesystem.html) · [ESP8266 SNTP 示例](https://github.com/esp8266/Arduino/blob/3.1.2/libraries/esp8266/examples/NTP-TZ-DST/NTP-TZ-DST.ino)
