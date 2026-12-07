/*
  VitaShell
  Copyright (C) 2015-2018, TheFloW

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#ifndef __VITASHELL_CONFIGURATION_H__
#define __VITASHELL_CONFIGURATION_H__

enum UsbDeviceModes {
  USBDEVICE_MODE_MEMORY_CARD,
  USBDEVICE_MODE_GAME_CARD,
  USBDEVICE_MODE_SD2VITA,
  USBDEVICE_MODE_PSVSD,
};

enum SelectButtonModes {
  SELECT_BUTTON_MODE_USB,
  SELECT_BUTTON_MODE_FTP,
  SELECT_BUTTON_MODE_QR,
};

typedef struct {
  int usbdevice;
  int select_button;
  int disable_autoupdate;
  int disable_warning;
  int focus_color; // New for selection bar color
  int disable_low_battery_warning; // New for low battery warning toggle
  int audio_repeat; // New for audio repeat mode
  int font_size; // New for font size setting
  int enable_touch; // New for touch input toggle
  int show_preview;
  int glass_opacity;    // 0 clear, 1 transparent, 2 normal, 3 dense, 4 solid
  int dual_pane;        // second pane (another tab) shown beside the active one
  int glass_blur;       // 0 sharp, 1 soft, 2 very soft
  int glass_acrylic;    // 0 off, 1 light grain, 2 strong grain
  int flat_background;
  int compression_level; // 0 = fast (1), 1 = normal (6), 2 = maximum (9)
  int accent_palette; // 0 = style default, see glass.c
  int ui_style; // UI style: see enum UiStyles in glass.h
} VitaShellConfig;

// QR functionality always available - no usage restrictions

#endif
