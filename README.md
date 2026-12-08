<p align="center">
  <img src="OpenRGBAsusLcdPlugin.png" width="128" alt="OpenRGB ASUS LCD Plugin Icon" />
</p>

# OpenRGB ASUS LCD Plugin

[![Build OpenRGB ASUS LCD Plugin](https://github.com/ImaEternal/OpenRGB-ASUS-LCD-Plugin/actions/workflows/build.yml/badge.svg)](https://github.com/ImaEternal/OpenRGB-ASUS-LCD-Plugin/actions/workflows/build.yml)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)

A lightweight **C++ / Qt** plugin for [OpenRGB](https://openrgb.org/) that lets you upload custom images, switch display modes, and adjust backlight brightness on onboard ASUS ROG motherboard LCD panels — without installing ASUS Armoury Crate.

## Features

- **Custom Image Upload:** Load `PNG`, `JPG`, `BMP`, or `WEBP` files, preview in 9:16 (`720x1280`), choose scaling (`Cover`, `Fit`, or `Stretch`), and flash directly to any SPI flash slot (`0–255`).
- **STM32H7 Hardware JPEG Compatibility:** Automatically encodes baseline YUV 4:2:0 JPEG and patches JFIF component IDs (`1=Y, 2=Cb, 3=Cr`).
- **Display Mode Control:** Switch between `Custom Slot`, `Default Wallpaper`, `Built-in Animation`, `Hardware Monitor`, or `Screen Off`.
- **Brightness & Standby Control:** Adjust panel backlight (`0–100%`) and toggle standby wallpaper persistence.
- **Manual VID/PID Override:** Test or use additional ASUS ROG LCD USB IDs directly from the UI without recompiling.

## Supported Motherboards

| Motherboard | USB VID:PID | Resolution | Status |
| :--- | :--- | :--- | :--- |
| **ASUS ROG Crosshair X870E Glacial** | `0B05:1D93` | `720x1280` | Supported (USB protocol from X870E-LCD-Tool) |
| **ASUS ROG Crosshair X870E Extreme** | `0B05:1C83` | `720x1280` | Supported (USB protocol from X870E-LCD-Tool) |
| **Other ASUS ROG LCD Boards** | Manual Hex VID:PID | `720x1280` | Experimental — compatible only if using the `0xEC` HID + Bulk `0x02` protocol |

> **Note on other ROG / ROG Strix motherboards:** ASUS uses different display controllers and USB protocols across product generations (e.g., LiveDash OLED vs. 5-inch TouchGFX LCDs). If your board uses a different VID:PID with the same `0xEC` HID + Bulk `0x02` protocol, enter its hex IDs in **Manual Hex** and open an issue with your USB IDs so it can be added to the table.

## Installation

1. Download the latest build from the **Actions** tab (or **Releases**):
   - **Windows:** `OpenRGBAsusLcdPlugin.dll`, `hidapi.dll`, and `libusb-1.0.dll`
   - **Linux:** `libOpenRGBAsusLcdPlugin.so`
2. Copy the plugin file(s) into your OpenRGB plugins directory:
   - **Windows:** `%APPDATA%\OpenRGB\plugins\`
   - **Linux:** `~/.config/OpenRGB/plugins/`
3. *(Windows only, if Bulk USB open fails)* Ensure `libusb` / WinUSB can access interface `0` of the LCD composite device (`MI_00`).
4. Restart OpenRGB and open the **ASUS LCD** tab.

## Screenshots

> *Screenshots pending — capture a screenshot of the **ASUS LCD** tab inside OpenRGB once loaded on your system and add it to `docs/screenshots/`.*

## Building from Source

```bash
git clone --recursive https://github.com/ImaEternal/OpenRGB-ASUS-LCD-Plugin.git
cd OpenRGB-ASUS-LCD-Plugin
qmake OpenRGBAsusLcdPlugin.pro
make -j$(nproc)   # or `nmake release` on Windows MSVC
```

## Credits & License

- USB/HID protocol reverse-engineering and JPEG decoder compatibility ported from [FireRat666/X870E-LCD-Tool](https://github.com/FireRat666/X870E-LCD-Tool).
- Built against the [OpenRGB](https://gitlab.com/CalcProgrammer1/OpenRGB) plugin interface.
- Licensed under the **GNU General Public License v3.0** — see [LICENSE](LICENSE).
