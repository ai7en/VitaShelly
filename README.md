# VitaShelly

VitaShelly is a fork of VitaShell (unofficial 2.16 by theheroGAC, original by TheFloW) with a new glass interface.
It installs **next to the original VitaShell**: title ID `VITASHLY0`, data folder `ux0:VitaShelly/`.

## Glass UI
- Rounded translucent panels with a blurred, softly glowing background; no sharp corners
- Three built-in styles, switch in Settings -> Theme (applied immediately):
  - **Aurora** (default): dark cold glass
  - **Frost**: light frosted glass
  - **Ember**: warm dark glass
- The old Default/Electron themes and the external theme loader (`theme.txt`, `colors.txt`, wallpapers) were removed
- Focus color in Settings: the first option follows the style accent
- Updates come from this repository (branch `dist`, built by GitHub Actions as `VitaShelly-vX.YY.vpk`), never from the original VitaShell. Settings -> Check for updates

## Changelog
See [CHANGELOG.md](CHANGELOG.md)

## How to use an USB flash drive as Memory Card on a PS TV
- Format your USB flash drive as exFAT or FAT32.
- Launch VitaShell and press `▲` in the `home` section.
- Select `Mount uma0:` and attach your USB flash drive. You can now copy stuff from/to your USB stick.
- Once `uma0:` is listed under the partitions, press `▲` again and choose `Mount USB ux0:`. This will copy important apps like VitaShell, molecularShell, and other files.
- Your USB flash drive is now acting as a Memory Card.
- To sync all your apps on your USB flash drive, press `▲` and choose `Refresh livearea`. This will NOT refresh PSP games.
- If you wish to revert the patch, press `▲` and select `Umount USB ux0:`.
- Note that this patch is only temporary and you need to redo the procedure everytime you launch your PS TV.

## Multi-language
Put your language file at `ux0:VitaShelly/language/x.txt`, where the file must be UTF-8 encoded and `x` is one of the language listed below:

- japanese
- english_us
- french
- spanish
- german
- italian
- dutch
- portuguese
- russian
- korean
- chinese_t
- chinese_s
- finnish
- swedish
- danish
- norwegian
- polish
- portuguese_br
- turkish

VitaShell does automatically load the language that matches to the current system language.
If your system language is for example french, it will load from `ux0:VitaShelly/language/french.txt`.

Languages files are available in the `l10n` folder of this repository.

## Building

### Official VitaShell Repository
The official VitaShell can be found at: **https://github.com/TheOfficialFloW/VitaShell**

### This Unofficial Version
This modified version with touch support can be found at: **https://github.com/theheroGAC/VitaShell**

Install [Vita SDK](https://github.com/vitasdk) and build this modified version using:

```
git clone https://github.com/ai7en/VitaShelly
cd VitaShelly/
mkdir build && cd build && cmake .. && cd modules/kernel && make && cd ../patch && make && cd ../usbdevice && make && cd ../user && make && cd ../.. && make
```

## Credits

### Original VitaShell Credits
* **Original Author**: TheFloW - Creator of VitaShell
* Team Molecule for HENkaku
* xerpi for ftpvitalib and vita2dlib
* wololo for the Revitalize contest
* sakya for Lightmp3
* Everybody who contributed on vitasdk

### Version 2.16 Unofficial Credits (Modified by theheroGAC)
* **Mod Developer**: theheroGAC - Complete touch screen implementation and multilingual enhancements
* **Touch Screen Implementation**: Full front touch panel support with advanced features
* **Enhanced Features**:
  - Complete touch navigation system
  - Smooth touch scrolling with momentum
  - Double tap functionality for direct opening
  - Context menu accessible via touch
  - Touch settings toggle in main menu
  - Precise touch-to-element mapping
  - Performance optimized touch handling

### Special Thanks
* **Core Contributors**:
  - TheRealYoti - Major code contributions and improvements
  - isage - QR code scanner fix only
* **Language Contributors**:
  - chronoss09 - Complete French localization
  - yyoossk - Enhanced Japanese translation
  - theheroGAC - Complete Italian localization and touch features
* **Beta Testers**: Community members who helped test and improve the touch functionality
* **Open Source Community**: Thanks to all contributors and the VitaSDK team

### Version 2.16 Features Summary
This unofficial build focuses on modern touch interface implementation while maintaining full compatibility with existing VitaShell functionality. The touch system is designed to provide an intuitive and responsive experience for PS Vita users who prefer touch navigation.

**⚠️ Disclaimer**: This is an unofficial modification. Use at your own risk and always backup your data before installing custom homebrew applications.
