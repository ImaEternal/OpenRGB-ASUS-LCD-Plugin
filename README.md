<div align="center">
  <img src="docs/OpenRGBAsusLcdPlugin.png" width="220" alt="OpenRGB ASUS LCD Plugin Icon" />
  <p><strong><big><big>OpenRGB ASUS LCD Plugin</big></big></strong></p>
  <p>
    <a href="https://github.com/ImaEternal/OpenRGB-ASUS-LCD-Plugin/actions/workflows/build.yml"><img src="https://github.com/ImaEternal/OpenRGB-ASUS-LCD-Plugin/actions/workflows/build.yml/badge.svg" alt="Build OpenRGB ASUS LCD Plugin" /></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/License-GPLv3-blue.svg" alt="License: GPL v3" /></a>
  </p>
</div>

---

A lightweight **C++ / Qt** plugin for [OpenRGB](https://openrgb.org/) (`v1.1+` / Plugin API v5) that lets you upload custom images, switch built-in display modes/animations, and control backlight brightness on onboard ASUS ROG motherboard LCD panels — without installing ASUS Armoury Crate.

## Features

- **Custom Image Upload (`PNG`, `JPG`, `BMP`, `WEBP`):**
  - Live preview with EXIF auto-rotation and alpha-to-black compositing.
  - Flash directly to any onboard SPI flash slot (`0–255`), erase individual slots, or **Reset Default** back to factory `Built-in Animation 0`.
  - Automatic baseline YUV 4:2:0 JPEG encoding + JFIF component ID patching (`1=Y, 2=Cb, 3=Cr`) for the STM32H7 hardware JPEG decoder.
- **Resolution Autoscaling:**
  - Automatically detects panel resolution (`720x1280` for `0B05:1D93` / `0B05:1C83`) or accepts custom `Panel Res` dimensions.
  - Supports **Cover (Auto-Crop)**, **Fit (Letterbox)**, and **Stretch** scaling modes.
- **Display Mode & Backlight Control:**
  - Switch between `Custom Slot`, `Default Wallpaper` (`0–5`), `Built-in Animation` (`0–1`), `Hardware Monitor`, or `Screen Off`.
  - Adjust backlight brightness (`0–100%`) and standby wallpaper persistence.
- **Manual VID/PID Override:**
  - Test or use additional ASUS ROG LCD USB IDs directly from the **Manual Hex** fields without recompiling.

## Supported Motherboards

| Motherboard | USB VID:PID | Resolution | Status |
| :--- | :--- | :--- | :--- |
| **ASUS ROG Crosshair X870E Glacial** | `0B05:1D93` | `720x1280` | Supported (USB protocol from X870E-LCD-Tool) |
| **ASUS ROG Crosshair X870E Extreme** | `0B05:1C83` | `720x1280` | Supported (USB protocol from X870E-LCD-Tool) |
| **Other ASUS ROG LCD Boards** | Manual Hex VID:PID | Custom `Panel Res` | Experimental — compatible only if using the `0xEC` HID + Bulk `0x02` protocol |

> **Note on other ROG / ROG Strix motherboards:** ASUS uses different display controllers and USB protocols across product generations (e.g., LiveDash OLED vs. 5-inch TouchGFX LCDs). If your board uses a different VID:PID with the same `0xEC` HID + Bulk `0x02` protocol, enter its hex IDs in **Manual Hex** and open an issue with your USB IDs so it can be added to the table.

## Screenshots

![OpenRGB ASUS LCD Tab](docs/screenshots/openrgb-asus-lcd.png)

## Installation

1. Download the latest build from the **Actions** tab (or **Releases**):
   - **Windows:** `OpenRGBAsusLcdPlugin.dll` (single self-contained DLL with `hidapi` and `libusb-1.0` statically linked)
   - **Linux:** `libOpenRGBAsusLcdPlugin.so`
2. Copy the plugin file into your OpenRGB plugins directory (or use **Settings → Plugins → Install Plugin**):
   - **Windows:** `%APPDATA%\OpenRGB\plugins\`
   - **Linux:** `~/.config/OpenRGB/plugins/`
3. *(Windows only, if Bulk USB open fails)* Ensure `libusb` / WinUSB can access interface `0` of the LCD composite device (`MI_00`).
4. Restart OpenRGB and open the **ASUS LCD** tab.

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
