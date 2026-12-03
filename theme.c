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

#include "main.h"
#include "init.h"
#include "file.h"
#include "config.h"
#include "theme.h"
#include "glass.h"
#include "utils.h"
#include "vitashell_config.h"

INCLUDE_EXTERN_RESOURCE(glass_archive_icon_png);
INCLUDE_EXTERN_RESOURCE(glass_audio_icon_png);
INCLUDE_EXTERN_RESOURCE(glass_cover_png);
INCLUDE_EXTERN_RESOURCE(glass_fastforward_png);
INCLUDE_EXTERN_RESOURCE(glass_fastrewind_png);
INCLUDE_EXTERN_RESOURCE(glass_file_icon_png);
INCLUDE_EXTERN_RESOURCE(glass_file_symlink_icon_png);
INCLUDE_EXTERN_RESOURCE(glass_folder_icon_png);
INCLUDE_EXTERN_RESOURCE(glass_folder_symlink_icon_png);
INCLUDE_EXTERN_RESOURCE(glass_ftp_png);
INCLUDE_EXTERN_RESOURCE(glass_image_icon_png);
INCLUDE_EXTERN_RESOURCE(glass_pause_png);
INCLUDE_EXTERN_RESOURCE(glass_play_png);
INCLUDE_EXTERN_RESOURCE(glass_sfo_icon_png);
INCLUDE_EXTERN_RESOURCE(glass_text_icon_png);

// Shell colors
int BACKGROUND_COLOR;
int TITLE_COLOR;
int PATH_COLOR;
int DATE_TIME_COLOR;

// Settings color
int SETTINGS_MENU_COLOR;
int SETTINGS_MENU_FOCUS_COLOR;
int SETTINGS_MENU_TITLE_COLOR;
int SETTINGS_MENU_ITEM_COLOR;
int SETTINGS_MENU_OPTION_COLOR;

// File browser colors
int FOCUS_COLOR;
int FILE_COLOR;
int FILE_SYMLINK_COLOR;
int FOLDER_SYMLINK_COLOR;
int SFO_COLOR;
int TXT_COLOR;
int FOLDER_COLOR;
int IMAGE_COLOR;
int ARCHIVE_COLOR;
int SCROLL_BAR_COLOR;
int SCROLL_BAR_BG_COLOR;
int MARKED_COLOR;

// Context menu colors
int CONTEXT_MENU_TEXT_COLOR;
int CONTEXT_MENU_FOCUS_COLOR;
int CONTEXT_MENU_COLOR;
int CONTEXT_MENU_MORE_COLOR;
int INVISIBLE_COLOR;

// Dialog colors
int DIALOG_COLOR;
int DIALOG_BG_COLOR;
int PROGRESS_BAR_COLOR;
int PROGRESS_BAR_BG_COLOR;

// Hex editor colors
int HEX_COLOR;
int HEX_OFFSET_COLOR;
int HEX_NIBBLE_COLOR;

// Text editor colors
int TEXT_COLOR;
int TEXT_FOCUS_COLOR;
int TEXT_LINE_NUMBER_COLOR;
int TEXT_LINE_NUMBER_COLOR_FOCUS;
int TEXT_HIGHLIGHT_COLOR;

// Photo viewer colors
int PHOTO_ZOOM_COLOR;

// Audio player colors
int AUDIO_INFO_ASSIGN;
int AUDIO_INFO;
int AUDIO_SPEED;
int AUDIO_TIME_CURRENT;
int AUDIO_TIME_SLASH;
int AUDIO_TIME_TOTAL;
int AUDIO_TIME_BAR;
int AUDIO_TIME_BAR_BG;

// QR Scanner colors are defined directly in qr.c for compatibility

vita2d_texture *folder_icon = NULL, *folder_symlink_icon = NULL, *file_icon = NULL, *file_symlink_icon = NULL,
               *archive_icon = NULL, *image_icon = NULL, *audio_icon = NULL, *sfo_icon = NULL, *text_icon = NULL,
               *ftp_image = NULL, *cover_image = NULL, *play_image = NULL, *pause_image = NULL,
               *fastforward_image = NULL, *fastrewind_image = NULL;

vita2d_pgf *font = NULL;
char font_size_cache[256];

// Index 0 means "style accent", see glassFocusColor()
int focus_color_options[8] = {
  0xFF00FF00, // Style accent (placeholder, not used directly)
  0xFFD3D3D3, // Light Grey
  0xFFFF0000, // Red
  0xFF0000FF, // Blue
  0xFFFFC0CB, // Pink
  0xFF00FFFF, // Yellow (brighter)
  0xFFFFFFFF, // White
  0xFF9400D3  // Rainbow (Purple/Violet)
};

typedef struct {
  void *buf;
  vita2d_texture **texture;
} ThemeImage;

static ThemeImage theme_images[] = {
  { &_binary_resources_glass_archive_icon_png_start, &archive_icon },
  { &_binary_resources_glass_audio_icon_png_start, &audio_icon },
  { &_binary_resources_glass_cover_png_start, &cover_image },
  { &_binary_resources_glass_fastforward_png_start, &fastforward_image },
  { &_binary_resources_glass_fastrewind_png_start, &fastrewind_image },
  { &_binary_resources_glass_file_icon_png_start, &file_icon },
  { &_binary_resources_glass_file_symlink_icon_png_start, &file_symlink_icon },
  { &_binary_resources_glass_folder_icon_png_start, &folder_icon },
  { &_binary_resources_glass_folder_symlink_icon_png_start, &folder_symlink_icon },
  { &_binary_resources_glass_ftp_png_start, &ftp_image },
  { &_binary_resources_glass_image_icon_png_start, &image_icon },
  { &_binary_resources_glass_pause_png_start, &pause_image },
  { &_binary_resources_glass_play_png_start, &play_image },
  { &_binary_resources_glass_sfo_icon_png_start, &sfo_icon },
  { &_binary_resources_glass_text_icon_png_start, &text_icon },
};

#define N_THEME_IMAGES (sizeof(theme_images) / sizeof(ThemeImage))

void loadTheme() {
  int i;

  // Glass textures and the selected style (also sets all colors)
  glassInit(vitashell_config.ui_style);

  // Icons
  for (i = 0; i < N_THEME_IMAGES; i++) {
    if (theme_images[i].texture && *(theme_images[i].texture) == NULL)
      *(theme_images[i].texture) = vita2d_load_PNG_buffer(theme_images[i].buf);
  }

  // Load system fonts
  if (!font)
    font = loadSystemFonts();

  // Font size cache
  for (i = 0; i < 256; i++) {
    char character[2];
    character[0] = i;
    character[1] = '\0';

    font_size_cache[i] = pgf_text_width(character);
  }
}
