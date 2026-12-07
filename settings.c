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
#include "config.h"
#include "init.h"
#include "theme.h"
#include "language.h"
#include "network_update.h"
#include "settings.h"
#include "message_dialog.h"
#include "ime_dialog.h"
#include "utils.h"

static void restartShell();
static void rebootDevice();
static void shutdownDevice();
static void suspendDevice();
static void showBatteryInfo();

static int changed = 0;
int qr_used = 0; // QR functionality always available - no usage restrictions

static volatile int auto_close_timer = 0;

static void showAbout() {
  char version[16];
  snprintf(version, sizeof(version), "%d.%02d", VITASHELL_VERSION_MAJOR, VITASHELL_VERSION_MINOR);
  closeSettingsMenu();
  infoDialog("VitaShelly v%s\nBuilt %s %s\nTitle ID: %s\nData folder: ux0:VitaShelly/ (log.txt)\nBased on VitaShell by TheOfficialFloW", version, __DATE__, __TIME__, VITASHELL_TITLEID);
}

static void checkUpdates() {
  // Close menu immediately
  closeSettingsMenu();

  // The update thread handles all dialogs itself
  static int manual = 1;
  SceUID thid = sceKernelCreateThread("network_update", (SceKernelThreadEntry)network_update_thread, 0x10000100, 0x10000, 0, 0, NULL);
  if (thid >= 0)
    sceKernelStartThread(thid, sizeof(manual), &manual);
}

static char spoofed_version[6];

static SettingsMenuEntry *settings_menu_entries = NULL;
static int n_settings_entries = 0;

static char *usbdevice_options[4];
static char *select_button_options[3];
static char *focus_color_options_texts[8];
static char *font_size_options[3];

static char *style_options[UI_STYLE_COUNT];
static char *palette_options[16];
static char *compression_options[3] = { "Fast (1)", "Normal (6)", "Maximum (9)" };

static int language_changed = 0; // Flag to track language changes
static char *language_options[19]; // Complete language options array
static char *repeat_options[4]; // audio repeat options

static ConfigEntry settings_entries[] = {
  { "LANGUAGE",            CONFIG_TYPE_DECIMAL, (int *)&language },
  { "USBDEVICE",          CONFIG_TYPE_DECIMAL, (int *)&vitashell_config.usbdevice },
  { "SELECT_BUTTON",      CONFIG_TYPE_DECIMAL, (int *)&vitashell_config.select_button },
  { "DISABLE_AUTOUPDATE", CONFIG_TYPE_BOOLEAN, (int *)&vitashell_config.disable_autoupdate },
  { "DISABLE_WARNING",    CONFIG_TYPE_BOOLEAN, (int *)&vitashell_config.disable_warning },
  { "DISABLE_LOW_BATTERY_WARNING", CONFIG_TYPE_BOOLEAN, (int *)&vitashell_config.disable_low_battery_warning },
  { "AUDIO_REPEAT",       CONFIG_TYPE_DECIMAL, (int *)&vitashell_config.audio_repeat },
  { "FOCUS_COLOR",        CONFIG_TYPE_DECIMAL, (int *)&vitashell_config.focus_color },
  { "FONT_SIZE",          CONFIG_TYPE_DECIMAL, (int *)&vitashell_config.font_size },
  { "ENABLE_TOUCH",       CONFIG_TYPE_BOOLEAN, (int *)&vitashell_config.enable_touch },
  { "UI_STYLE",           CONFIG_TYPE_DECIMAL, (int *)&vitashell_config.ui_style },
  { "ACCENT_PALETTE",     CONFIG_TYPE_DECIMAL, (int *)&vitashell_config.accent_palette },
  { "GLASS_LEVEL",        CONFIG_TYPE_DECIMAL, (int *)&vitashell_config.glass_opacity },
  { "DUAL_PANE",          CONFIG_TYPE_BOOLEAN, (int *)&vitashell_config.dual_pane },
  { "GLASS_BLUR",         CONFIG_TYPE_DECIMAL, (int *)&vitashell_config.glass_blur },
  { "GLASS_ACRYLIC",      CONFIG_TYPE_DECIMAL, (int *)&vitashell_config.glass_acrylic },
  { "FLAT_BACKGROUND",    CONFIG_TYPE_BOOLEAN, (int *)&vitashell_config.flat_background },
  { "SHOW_PREVIEW",       CONFIG_TYPE_BOOLEAN, (int *)&vitashell_config.show_preview },
  { "COMPRESSION_LEVEL",  CONFIG_TYPE_DECIMAL, (int *)&vitashell_config.compression_level },
};

static char *opacity_options[] = { "Clear", "Transparent", "Normal", "Dense", "Solid" };
static char *blur_options[] = { "Sharp", "Soft", "Very soft" };
static char *acrylic_options[] = { "Off", "Light grain", "Strong grain" };

SettingsMenuOption interface_settings[] = {
  { VITASHELL_SETTINGS_THEME,           SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    style_options, UI_STYLE_COUNT, &vitashell_config.ui_style },

  { VITASHELL_SETTINGS_ACCENT_PALETTE,  SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    palette_options, 13, &vitashell_config.accent_palette },
  { VITASHELL_SETTINGS_GLASS_OPACITY,   SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    opacity_options, 5, &vitashell_config.glass_opacity },
  { VITASHELL_SETTINGS_GLASS_BLUR,      SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    blur_options, 3, &vitashell_config.glass_blur },
  { VITASHELL_SETTINGS_ACRYLIC,         SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    acrylic_options, 3, &vitashell_config.glass_acrylic },
  { VITASHELL_SETTINGS_FLAT_BACKGROUND, SETTINGS_OPTION_TYPE_BOOLEAN, NULL, NULL, 0, NULL, 0, &vitashell_config.flat_background },
  { VITASHELL_SETTINGS_FONT_SIZE,       SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    font_size_options, 3, &vitashell_config.font_size },
  { VITASHELL_SETTINGS_FOCUS_COLOR,     SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    focus_color_options_texts, 8, &vitashell_config.focus_color }, // 8 colors
  { VITASHELL_SETTINGS_SHOW_PREVIEW,    SETTINGS_OPTION_TYPE_BOOLEAN, NULL, NULL, 0, NULL, 0, &vitashell_config.show_preview },
  { VITASHELL_SETTINGS_DUAL_PANE,       SETTINGS_OPTION_TYPE_BOOLEAN, NULL, NULL, 0, NULL, 0, &vitashell_config.dual_pane },
};

SettingsMenuOption main_settings[] = {
  // { VITASHELL_SETTINGS_LANGUAGE,     SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
  //   language_options, sizeof(language_options) / sizeof(char *), &language },
  { VITASHELL_SETTINGS_COMPRESSION_LEVEL, SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    compression_options, 3, &vitashell_config.compression_level },
  { VITASHELL_SETTINGS_USBDEVICE,       SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    usbdevice_options, sizeof(usbdevice_options) / sizeof(char **), &vitashell_config.usbdevice },
  { VITASHELL_SETTINGS_SELECT_BUTTON,   SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    select_button_options, sizeof(select_button_options) / sizeof(char **), &vitashell_config.select_button },
  { VITASHELL_SETTINGS_ENABLE_TOUCH,    SETTINGS_OPTION_TYPE_BOOLEAN, NULL, NULL, 0, NULL, 0, &vitashell_config.enable_touch },
  { VITASHELL_SETTINGS_WARNING_MESSAGE, SETTINGS_OPTION_TYPE_BOOLEAN, NULL, NULL, 0, NULL, 0, &vitashell_config.disable_warning },
  { VITASHELL_SETTINGS_LOW_BATTERY_WARNING, SETTINGS_OPTION_TYPE_BOOLEAN, NULL, NULL, 0, NULL, 0, &vitashell_config.disable_low_battery_warning },
  { VITASHELL_SETTINGS_AUDIO_REPEAT,    SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    repeat_options, 4, &vitashell_config.audio_repeat },
  { VITASHELL_SETTINGS_NO_AUTO_UPDATE,  SETTINGS_OPTION_TYPE_BOOLEAN, NULL, NULL, 0, NULL, 0, &vitashell_config.disable_autoupdate },
  { VITASHELL_SETTINGS_ABOUT,           SETTINGS_OPTION_TYPE_CALLBACK, (void *)showAbout, NULL, 0, NULL, 0, NULL },
  { VITASHELL_SETTINGS_CHECK_UPDATES,   SETTINGS_OPTION_TYPE_CALLBACK, (void *)checkUpdates, NULL, 0, NULL, 0, NULL },
  { VITASHELL_SETTINGS_BATTERY_INFO, SETTINGS_OPTION_TYPE_CALLBACK, (void *)showBatteryInfo, NULL, 0, NULL, 0, NULL },

  { VITASHELL_SETTINGS_RESTART_SHELL,   SETTINGS_OPTION_TYPE_CALLBACK, (void *)restartShell, NULL, 0, NULL, 0, NULL },
};

SettingsMenuOption power_settings[] = {
  { VITASHELL_SETTINGS_REBOOT,    SETTINGS_OPTION_TYPE_CALLBACK, (void *)rebootDevice, NULL, 0, NULL, 0, NULL },
  { VITASHELL_SETTINGS_POWEROFF,  SETTINGS_OPTION_TYPE_CALLBACK, (void *)shutdownDevice, NULL, 0, NULL, 0, NULL },
  { VITASHELL_SETTINGS_STANDBY,   SETTINGS_OPTION_TYPE_CALLBACK, (void *)suspendDevice, NULL, 0, NULL, 0, NULL },
};

SettingsMenuOption language_settings[] = {
  { VITASHELL_SETTINGS_LANGUAGE,  SETTINGS_OPTION_TYPE_OPTIONS, NULL, NULL, 0,
    language_options, 12, &language }, // Only 12 languages actually set
};

static SettingsMenu settings_menu;

// Three pages, switched with L / R
static SettingsMenuEntry page_interface[] = {
  { VITASHELL_SETTINGS_INTERFACE, interface_settings, sizeof(interface_settings) / sizeof(SettingsMenuOption) },
};
static SettingsMenuEntry page_general[] = {
  { VITASHELL_SETTINGS_MAIN,  main_settings,  sizeof(main_settings) / sizeof(SettingsMenuOption) },
};
static SettingsMenuEntry page_system[] = {
  { VITASHELL_SETTINGS_LANGUAGE, language_settings, sizeof(language_settings) / sizeof(SettingsMenuOption) },
  { VITASHELL_SETTINGS_POWER, power_settings, sizeof(power_settings) / sizeof(SettingsMenuOption) },
};

#define N_SETTINGS_PAGES 3
static const char *settings_page_names[N_SETTINGS_PAGES] = { "Interface", "General", "System" };
static int settings_page = 0;

static void setSettingsPage(int page) {
  static SettingsMenuEntry *pages[N_SETTINGS_PAGES] = { page_interface, page_general, page_system };
  static const int counts[N_SETTINGS_PAGES] = { 1, 1, 2 };
  if (page < 0) page = N_SETTINGS_PAGES - 1;
  if (page >= N_SETTINGS_PAGES) page = 0;
  settings_page = page;
  settings_menu_entries = pages[page];
  n_settings_entries = counts[page];
  settings_menu.entry_sel = 0;
  settings_menu.option_sel = 0;
}


// Scrolling support for settings menu
#define MAX_VISIBLE_OPTIONS 14  // Maximum options visible on screen
static int settings_scroll_pos = 0;  // Current scroll position

void loadSettingsConfig() {
  // Load settings config file
  memset(&vitashell_config, 0, sizeof(VitaShellConfig));

  // Disable automatic updates by default (disable_autoupdate = 1)
  vitashell_config.disable_autoupdate = 1;
  vitashell_config.compression_level = 1;
  vitashell_config.show_preview = 1;
  vitashell_config.glass_opacity = 2;
  vitashell_config.glass_blur = 1;
  // Set default font size to Normal (1)
  vitashell_config.font_size = 1;
  // Enable touch by default (enable_touch = 1)
  vitashell_config.enable_touch = 1;

  readConfig("ux0:VitaShelly/settings.txt", settings_entries, sizeof(settings_entries) / sizeof(ConfigEntry));

  if (vitashell_config.accent_palette < 0 || vitashell_config.accent_palette >= glassPaletteCount())
    vitashell_config.accent_palette = 0;

  if (vitashell_config.glass_opacity < 0 || vitashell_config.glass_opacity > 4)
    vitashell_config.glass_opacity = 2;
  if (vitashell_config.glass_blur < 0 || vitashell_config.glass_blur > 2)
    vitashell_config.glass_blur = 1;
  if (vitashell_config.glass_acrylic < 0 || vitashell_config.glass_acrylic > 2)
    vitashell_config.glass_acrylic = 0;
  if (vitashell_config.ui_style < 0 || vitashell_config.ui_style >= UI_STYLE_COUNT)
    vitashell_config.ui_style = 0;

  if (vitashell_config.compression_level < 0 || vitashell_config.compression_level > 2)
    vitashell_config.compression_level = 1;

  if (vitashell_config.ui_style < 0 || vitashell_config.ui_style >= UI_STYLE_COUNT)
    vitashell_config.ui_style = UI_STYLE_AURORA;

  // Set current font size based on config
  if (vitashell_config.font_size == 0) current_font_size = 0.75f;      // Small
  else if (vitashell_config.font_size == 1) current_font_size = 1.0f; // Normal
  else if (vitashell_config.font_size == 2) current_font_size = 1.25f; // Large
  else current_font_size = 1.0f; // Default to normal
}

void saveSettingsConfig() {
  // Save settings config file
  writeConfig("ux0:VitaShelly/settings.txt", settings_entries, sizeof(settings_entries) / sizeof(ConfigEntry));

  if (sceKernelGetModel() == SCE_KERNEL_MODEL_VITATV) {
    vitashell_config.select_button = SELECT_BUTTON_MODE_FTP;
  }
}

static void restartShell() {
  closeSettingsMenu();
  sceAppMgrLoadExec("app0:eboot.bin", NULL, NULL);
}

static void showBatteryInfo() {
  int percent = -1;
  int exists = 0;
  int charging = 0;
  percent = scePowerGetBatteryLifePercent();
  exists = 1; // Assume battery exists
  charging = scePowerIsBatteryCharging();

  char message[256];
  snprintf(message, sizeof(message), "Battery Information:\nExists: %s\nLevel: %d%%\nCharging: %s",
           exists ? "Yes" : "No", percent, charging ? "Yes" : "No");

  initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_OK, message);
  setDialogStep(DIALOG_STEP_INFO);  // Set step to handle dialog properly
}

static void rebootDevice() {
  closeSettingsMenu();
  scePowerRequestColdReset();
}

static void shutdownDevice() {
  closeSettingsMenu();
  scePowerRequestStandby();
}

static void suspendDevice() {
  closeSettingsMenu();
  scePowerRequestSuspend();
}

static uint64_t last_battery_check = 0;
static int battery_warning_shown = 0;

void checkLowBatteryWarning() {
  // Check every 30 seconds
  uint64_t now = sceKernelGetSystemTimeWide();
  if (now - last_battery_check < 30LL * 1000 * 1000) {
    return;
  }
  last_battery_check = now;

  // Skip if warning disabled
  if (vitashell_config.disable_low_battery_warning) {
    return;
  }

  int percent = scePowerGetBatteryLifePercent();
  int charging = scePowerIsBatteryCharging();

  if (!charging && percent >= 0 && percent <= 20 && !battery_warning_shown) {
    battery_warning_shown = 1;
    initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_OK, "Low Battery Warning:\nBattery level is below 20%.\nPlease connect charger.");
  } else if (charging || percent > 20) {
    battery_warning_shown = 0;
  }
}

void initSettingsMenu() {
  int i;

  memset(&settings_menu, 0, sizeof(SettingsMenu));
  settings_menu.status = SETTINGS_MENU_CLOSED;

  setSettingsPage(0);

  for (i = 0; i < n_settings_entries; i++)
    settings_menu.n_options += settings_menu_entries[i].n_options;

  // Additional safety: verify language container integrity for critical strings
  if (!language_container[VITASHELL_SETTINGS_MAIN] ||
      !language_container[VITASHELL_SETTINGS_USBDEVICE] ||
      !language_container[VITASHELL_SETTINGS_SELECT_BUTTON] ||
      !language_container[VITASHELL_SETTINGS_FOCUS_COLOR] ||
      !language_container[ON] || !language_container[OFF]) {
    // If critical language strings are missing, force reload of English language
    loadLanguage(1); // Force load English language (index 1)
  }

  // Verify essential language strings for settings menu are available
  int essential_strings_missing = 0;
  if (!language_container[VITASHELL_SETTINGS_USB_MEMORY_CARD] ||
      !language_container[VITASHELL_SETTINGS_USB_GAME_CARD] ||
      !language_container[VITASHELL_SETTINGS_USB_SD2VITA] ||
      !language_container[VITASHELL_SETTINGS_USB_PSVSD] ||
      !language_container[VITASHELL_SETTINGS_SELECT_BUTTON_USB] ||
      !language_container[VITASHELL_SETTINGS_SELECT_BUTTON_FTP] ||
      !language_container[VITASHELL_SETTINGS_SELECT_BUTTON_QR] ||
      !language_container[VITASHELL_SETTINGS_FOCUS_COLOR_DEFAULT] ||
      !language_container[VITASHELL_SETTINGS_FOCUS_COLOR_LIGHT_GREY] ||
      !language_container[VITASHELL_SETTINGS_FOCUS_COLOR_BLUE] ||
      !language_container[VITASHELL_SETTINGS_FOCUS_COLOR_RED] ||
      !language_container[VITASHELL_SETTINGS_FOCUS_COLOR_PINK] ||
      !language_container[VITASHELL_SETTINGS_FOCUS_COLOR_YELLOW]) {
    essential_strings_missing = 1;
  }

  if (essential_strings_missing) {
    // Force reload English language again to ensure all strings are available
    loadLanguage(1);
  }

  // Initialize options with safety checks for language container
  usbdevice_options[0] = language_container[VITASHELL_SETTINGS_USB_MEMORY_CARD] ?
    language_container[VITASHELL_SETTINGS_USB_MEMORY_CARD] : "Memory Card";
  usbdevice_options[1] = language_container[VITASHELL_SETTINGS_USB_GAME_CARD] ?
    language_container[VITASHELL_SETTINGS_USB_GAME_CARD] : "Game Card";
  usbdevice_options[2] = language_container[VITASHELL_SETTINGS_USB_SD2VITA] ?
    language_container[VITASHELL_SETTINGS_USB_SD2VITA] : "SD2Vita";
  usbdevice_options[3] = language_container[VITASHELL_SETTINGS_USB_PSVSD] ?
    language_container[VITASHELL_SETTINGS_USB_PSVSD] : "PSVSD";

  select_button_options[0] = language_container[VITASHELL_SETTINGS_SELECT_BUTTON_USB] ?
    language_container[VITASHELL_SETTINGS_SELECT_BUTTON_USB] : "USB";
  select_button_options[1] = language_container[VITASHELL_SETTINGS_SELECT_BUTTON_FTP] ?
    language_container[VITASHELL_SETTINGS_SELECT_BUTTON_FTP] : "FTP";
  select_button_options[2] = language_container[VITASHELL_SETTINGS_SELECT_BUTTON_QR] ?
    language_container[VITASHELL_SETTINGS_SELECT_BUTTON_QR] : "QR";

  focus_color_options_texts[0] = language_container[VITASHELL_SETTINGS_FOCUS_COLOR_DEFAULT] ?
    language_container[VITASHELL_SETTINGS_FOCUS_COLOR_DEFAULT] : "Default";
  focus_color_options_texts[1] = language_container[VITASHELL_SETTINGS_FOCUS_COLOR_LIGHT_GREY] ?
    language_container[VITASHELL_SETTINGS_FOCUS_COLOR_LIGHT_GREY] : "Light Grey";
  focus_color_options_texts[2] = language_container[VITASHELL_SETTINGS_FOCUS_COLOR_BLUE] ?
    language_container[VITASHELL_SETTINGS_FOCUS_COLOR_BLUE] : "Blue";
  focus_color_options_texts[3] = language_container[VITASHELL_SETTINGS_FOCUS_COLOR_RED] ?
    language_container[VITASHELL_SETTINGS_FOCUS_COLOR_RED] : "Red";
  focus_color_options_texts[4] = language_container[VITASHELL_SETTINGS_FOCUS_COLOR_PINK] ?
    language_container[VITASHELL_SETTINGS_FOCUS_COLOR_PINK] : "Pink";
  focus_color_options_texts[5] = language_container[VITASHELL_SETTINGS_FOCUS_COLOR_YELLOW] ?
    language_container[VITASHELL_SETTINGS_FOCUS_COLOR_YELLOW] : "Yellow";
  focus_color_options_texts[6] = language_container[VITASHELL_SETTINGS_FOCUS_COLOR_WHITE] ?
    language_container[VITASHELL_SETTINGS_FOCUS_COLOR_WHITE] : "White";
  focus_color_options_texts[7] = language_container[VITASHELL_SETTINGS_FOCUS_COLOR_RAINBOW] ?
    language_container[VITASHELL_SETTINGS_FOCUS_COLOR_RAINBOW] : "Rainbow";

  font_size_options[0] = language_container[VITASHELL_SETTINGS_FONT_SIZE_SMALL] ?
    language_container[VITASHELL_SETTINGS_FONT_SIZE_SMALL] : "Small";
  font_size_options[1] = language_container[VITASHELL_SETTINGS_FONT_SIZE_NORMAL] ?
    language_container[VITASHELL_SETTINGS_FONT_SIZE_NORMAL] : "Normal";
  font_size_options[2] = language_container[VITASHELL_SETTINGS_FONT_SIZE_LARGE] ?
    language_container[VITASHELL_SETTINGS_FONT_SIZE_LARGE] : "Large";

  // Language options - must match lang[] array in language.c order!
  language_options[0] = "Japanese";       // matches lang[0]
  language_options[1] = "English/US";     // matches lang[1]
  language_options[2] = "French";         // matches lang[2]
  language_options[3] = "Spanish";        // matches lang[3]
  language_options[4] = "German";         // matches lang[4]
  language_options[5] = "Italian";        // matches lang[5]
  language_options[6] = "Dutch";          // matches lang[6]
  language_options[7] = "Portuguese";     // matches lang[7]
  language_options[8] = "Russian";        // matches lang[8]
  language_options[9] = "Korean";         // matches lang[9]
  language_options[10] = "Chinese (Trad)";// matches lang[10]
  language_options[11] = "Chinese (Simp)";// matches lang[11]
  // Set only first 12 options, rest unused for now

  // Audio repeat options
  repeat_options[0] = "None";
  repeat_options[1] = "Repeat One";
  repeat_options[2] = "Repeat All";
  repeat_options[3] = language_container[VITASHELL_SETTINGS_AUDIO_REPEAT_SHUFFLE] ?
    language_container[VITASHELL_SETTINGS_AUDIO_REPEAT_SHUFFLE] : "Shuffle";

  // UI styles
  for (i = 0; i < UI_STYLE_COUNT; i++)
    style_options[i] = (char *)glassStyleName(i);
  for (i = 0; i < glassPaletteCount(); i++)
    palette_options[i] = (char *)glassPaletteName(i);
}

int getCompressionLevel() {
  static const int levels[3] = { 1, 6, 9 };
  int sel = vitashell_config.compression_level;
  return levels[(sel < 0 || sel > 2) ? 1 : sel];
}

void openSettingsMenu() {
  settings_menu.status = SETTINGS_MENU_OPENING;
  settings_menu.entry_sel = 0;
  settings_menu.option_sel = 0;
  settings_scroll_pos = 0; // Reset scroll position

  changed = 0;
}

void closeSettingsMenu() {
  settings_menu.status = SETTINGS_MENU_CLOSING;

  // Save settings
  if (changed) {
    saveSettingsConfig();

  }

  // If language changed, ask for restart
  if (language_changed) {
    // Reset flag
    language_changed = 0;

    // Show language restart message (translated) with fallback
    char *restart_msg = language_container[LANGUAGE_CHANGED_RESTART_MSG] ?
      language_container[LANGUAGE_CHANGED_RESTART_MSG] : "Language changed. Restart VitaShell to apply?";
    initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, restart_msg);
    setDialogStep(DIALOG_STEP_SETTINGS_AGREEMENT);
  }
}

int getSettingsMenuStatus() {
  return settings_menu.status;
}

void drawSettingsMenu() {
  // Apply the style selected in the menu right away
  if (glassGetStyle() != vitashell_config.ui_style)
    glassSetStyle(vitashell_config.ui_style);
  if (glassGetOpacity() != vitashell_config.glass_opacity)
    glassSetOpacity(vitashell_config.glass_opacity);
  if (glassGetPalette() != vitashell_config.accent_palette)
    glassSetPalette(vitashell_config.accent_palette);
  if (glassGetBlur() != vitashell_config.glass_blur)
    glassSetBlur(vitashell_config.glass_blur);
  if (glassGetAcrylic() != vitashell_config.glass_acrylic)
    glassSetAcrylic(vitashell_config.glass_acrylic);

  if (settings_menu.status == SETTINGS_MENU_CLOSED)
    return;

  // Closing settings menu
  if (settings_menu.status == SETTINGS_MENU_CLOSING) {
    if (settings_menu.cur_pos > 0.0f) {
      settings_menu.cur_pos -= easeOut(0.0f, settings_menu.cur_pos, 0.25f, 0.01f);
    } else {
      settings_menu.status = SETTINGS_MENU_CLOSED;
    }
  }

  // Opening settings menu
  if (settings_menu.status == SETTINGS_MENU_OPENING) {
    if (settings_menu.cur_pos < SCREEN_HEIGHT) {
      settings_menu.cur_pos += easeOut(settings_menu.cur_pos, SCREEN_HEIGHT, 0.25f, 0.01f);
    } else {
      settings_menu.status = SETTINGS_MENU_OPENED;
    }
  }

  // Dimmed background and glass panel sliding up from the bottom
  float menu_y = SCREEN_HEIGHT - settings_menu.cur_pos;
  int dim_alpha = (int)((GLASS_DIM_COLOR >> 24) * (settings_menu.cur_pos / (float)SCREEN_HEIGHT));
  vita2d_draw_rectangle(0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, (GLASS_DIM_COLOR & 0x00FFFFFF) | ((uint32_t)dim_alpha << 24));
  drawGlassModalPanel(SHELL_PANEL_X, menu_y + 8.0f, SHELL_PANEL_WIDTH, SCREEN_HEIGHT - 16.0f, 26.0f);

  float y = SCREEN_HEIGHT - settings_menu.cur_pos + START_Y;

  // Page tabs
  {
    const float tab_w = 150.0f, tab_h = 26.0f, gap = 10.0f;
    float tx = (SCREEN_WIDTH - (tab_w * N_SETTINGS_PAGES + gap * (N_SETTINGS_PAGES - 1))) / 2.0f;
    float ty = menu_y + 22.0f;
    int p;
    for (p = 0; p < N_SETTINGS_PAGES; p++) {
      if (p == settings_page)
        drawFocusCapsule(tx, ty, tab_w, tab_h);
      else
        drawRoundedRect(tx, ty, tab_w, tab_h, tab_h / 2.0f, (GLASS_TEXT_COLOR & 0x00FFFFFF) | (0x1Cu << 24));
      float tw = pgf_text_width(settings_page_names[p]);
      pgf_draw_text(tx + (tab_w - tw) / 2.0f, ty + 1.0f, p == settings_page ? GLASS_TEXT_COLOR : GLASS_TEXT_DIM_COLOR,
                    settings_page_names[p]);
      tx += tab_w + gap;
    }
    const char *hint = "L / R: page     Left / Right: change     Start: close";
    pgf_draw_text(ALIGN_CENTER(SCREEN_WIDTH, pgf_text_width(hint)), menu_y + SCREEN_HEIGHT - 48.0f, GLASS_TEXT_DIM_COLOR, hint);
  }

  // Calculate total menu height for scrolling
  float total_menu_height = 0;
  for (int i = 0; i < n_settings_entries; i++) {
    total_menu_height += FONT_Y_SPACE * 1.2f; // Title + bar space

    SettingsMenuOption *options = settings_menu_entries[i].options;
    int j;
    for (j = 0; j < settings_menu_entries[i].n_options; j++) {
      total_menu_height += FONT_Y_SPACE; // Each option
    }
    total_menu_height += FONT_Y_SPACE; // Space after section
  }

  // Enable scrolling if menu is too tall
  int needs_scrolling = (total_menu_height > (SCREEN_HEIGHT - START_Y - 50.0f));

  if (needs_scrolling) {
    // Calculate scrollable area
    float scrollable_height = total_menu_height - (SCREEN_HEIGHT - START_Y - 50.0f);
    int max_scroll = (int)ceil(scrollable_height / FONT_Y_SPACE);

    // Clamp scroll position
    if (settings_scroll_pos > max_scroll) {
      settings_scroll_pos = max_scroll;
    }
    if (settings_scroll_pos < 0) {
      settings_scroll_pos = 0;
    }

    // Adjust Y position based on scroll
    y -= settings_scroll_pos * FONT_Y_SPACE;
  }

  int i;
  for (i = 0; i < n_settings_entries; i++) {
    // Title - safety check for language container
    char *title_text = language_container[settings_menu_entries[i].name] ?
      language_container[settings_menu_entries[i].name] : "Settings";
    float x = pgf_text_width(title_text);
    pgf_draw_text(ALIGN_CENTER(SCREEN_WIDTH, x), y, SETTINGS_MENU_TITLE_COLOR, title_text);

    // Add colored decorative bar under each section title (positioned lower)
    float bar_width = pgf_text_width(title_text) + 20.0f; // Slightly wider than text
    float bar_x = ALIGN_CENTER(SCREEN_WIDTH, bar_width);

    // Different colors for each section
    uint32_t bar_color;
    if (settings_menu_entries[i].name == VITASHELL_SETTINGS_INTERFACE) {
      bar_color = ACCENT_COLOR;
    } else if (settings_menu_entries[i].name == VITASHELL_SETTINGS_MAIN) {
      bar_color = RGBA8(0xFF, 0xA5, 0x00, 0xFF); // Orange for Main Settings
    } else if (settings_menu_entries[i].name == VITASHELL_SETTINGS_LANGUAGE) {
      bar_color = RGBA8(0x4E, 0xC4, 0xE8, 0xFF); // Light blue for Language Settings
    } else if (settings_menu_entries[i].name == VITASHELL_SETTINGS_POWER) {
      bar_color = RGBA8(0xFF, 0x6B, 0x6B, 0xFF); // Light red for Power Settings
    } else {
      bar_color = SETTINGS_MENU_TITLE_COLOR; // Default color
    }

    // Draw decorative bar positioned lower under the title
    vita2d_draw_rectangle(bar_x, y + FONT_Y_SPACE * 1.1f, bar_width, 2.0f, bar_color);

    y += FONT_Y_SPACE * 1.2f; // Optimized space for the bar

    SettingsMenuOption *options = settings_menu_entries[i].options;

    int j;
    int visible_count = 0;
    for (j = 0; j < settings_menu_entries[i].n_options; j++) {
      // QR option always available - no longer skip after first use

      // Count visible options for proper selection index
      visible_count++;
      int current_visible_index = visible_count - 1;

      int is_selected = (settings_menu.entry_sel == i && settings_menu.option_sel == current_visible_index);

      // Focus for selected visible option
      if (is_selected)
        drawFocusCapsule(SHELL_MARGIN_X - 6.0f, y + 2.0f, MARK_WIDTH + 12.0f, FONT_Y_SPACE);

      if (options[j].type == SETTINGS_OPTION_TYPE_CALLBACK) {
        char *option_name = language_container[options[j].name] ?
          language_container[options[j].name] : "Option";
        float x = pgf_text_width(option_name);
        pgf_draw_text(ALIGN_CENTER(SCREEN_WIDTH, x), y, SETTINGS_MENU_ITEM_COLOR, option_name);
      } else {
        char *option_name = language_container[options[j].name] ?
          language_container[options[j].name] : "Option";
        float x = pgf_text_width(option_name);
        pgf_draw_text(ALIGN_RIGHT(SCREEN_HALF_WIDTH - 10.0f, x), y, SETTINGS_MENU_ITEM_COLOR, option_name);

        // Option
        switch (options[j].type) {
          case SETTINGS_OPTION_TYPE_BOOLEAN:
          {
            char *bool_text = (options[j].value && *(options[j].value)) ?
              (language_container[ON] ? language_container[ON] : "On") :
              (language_container[OFF] ? language_container[OFF] : "Off");
            pgf_draw_text(SCREEN_HALF_WIDTH + 10.0f, y, SETTINGS_MENU_OPTION_COLOR, bool_text);
            break;
          }

          case SETTINGS_OPTION_TYPE_STRING:
            pgf_draw_text(SCREEN_HALF_WIDTH + 10.0f, y, SETTINGS_MENU_OPTION_COLOR, options[j].string);
            break;

          case SETTINGS_OPTION_TYPE_OPTIONS:
          {
            int value = 0;
            if (options[j].value)
              value = *(options[j].value);
            char *option_text = (options[j].options && options[j].options[value]) ?
              options[j].options[value] : "";
            pgf_draw_text(SCREEN_HALF_WIDTH + 10.0f, y, SETTINGS_MENU_OPTION_COLOR, option_text);
            break;
          }
        }
      }

      y += FONT_Y_SPACE;
    }

    y += FONT_Y_SPACE;
  }
}

static int agreement = SETTINGS_AGREEMENT_NONE;

void settingsAgree() {
  agreement = SETTINGS_AGREEMENT_AGREE;
  // Actually restart VitaShell when user agrees to language change
  sceAppMgrLoadExec("app0:eboot.bin", NULL, NULL);
}

void settingsDisagree() {
  agreement = SETTINGS_AGREEMENT_DISAGREE;
}

void settingsMenuCtrl() {
  // Safety checks for menu bounds
  if (settings_menu.entry_sel < 0 || settings_menu.entry_sel >= n_settings_entries) {
    settings_menu.entry_sel = 0;
  }

  if (settings_menu.option_sel < 0) {
    settings_menu.option_sel = 0;
  }

  // Calculate visible options count for current entry (QR always available)
  int visible_option_count = settings_menu_entries[settings_menu.entry_sel].n_options;

  // Find the actual option index from visible selection
  int actual_option_index = settings_menu.option_sel;

  if (actual_option_index == -1) {
    // Safety: reset selection if something went wrong
    settings_menu.option_sel = 0;
    actual_option_index = 0;
  }

  // Additional safety check for option bounds
  if (actual_option_index >= visible_option_count) {
    settings_menu.option_sel = visible_option_count - 1;
    actual_option_index = settings_menu.option_sel;
  }

  SettingsMenuOption *option = &settings_menu_entries[settings_menu.entry_sel].options[actual_option_index];

  // Agreement
  if (agreement != SETTINGS_AGREEMENT_NONE) {
    agreement = SETTINGS_AGREEMENT_NONE;
  }

  // Change options - all visible options are interactable
  if (pressed_pad[PAD_ENTER] || pressed_pad[PAD_LEFT] || pressed_pad[PAD_RIGHT]) {
    changed = 1;

    switch (option->type) {
      case SETTINGS_OPTION_TYPE_BOOLEAN:
        if (option->value)
          *(option->value) = !*(option->value);
        break;

      case SETTINGS_OPTION_TYPE_STRING:
        initImeDialog(language_container[option->name], option->string, option->size_string, SCE_IME_TYPE_EXTENDED_NUMBER, 0, 0);
        setDialogStep(DIALOG_STEP_SETTINGS_STRING);
        break;

      case SETTINGS_OPTION_TYPE_CALLBACK:
        if (option->callback)
          option->callback(&option);
        break;

      case SETTINGS_OPTION_TYPE_OPTIONS:
      {
        if (option->value) {
          int old_value = *(option->value);

          if (option->name == VITASHELL_SETTINGS_SELECT_BUTTON) {
            // Normal cycling for SELECT_BUTTON: QR always available
            if (pressed_pad[PAD_LEFT]) {
              if (*(option->value) > 0)
                (*(option->value))--;
              else
                *(option->value) = 2; // 3 options: 0=USB, 1=FTP, 2=QR
            } else if (pressed_pad[PAD_ENTER] || pressed_pad[PAD_RIGHT]) {
              if (*(option->value) < 2)
                (*(option->value))++;
              else
                *(option->value) = 0;
            }
          } else {
            // Normal cycling for other options
            if (pressed_pad[PAD_LEFT]) {
              if (*(option->value) > 0)
                (*(option->value))--;
              else
                *(option->value) = option->n_options - 1;
            } else if (pressed_pad[PAD_ENTER] || pressed_pad[PAD_RIGHT]) {
              if (*(option->value) < option->n_options - 1)
                (*(option->value))++;
              else
                *(option->value) = 0;
            }
          }

          // Track if language changed
          if (option->name == VITASHELL_SETTINGS_LANGUAGE && old_value != *(option->value)) {
            language_changed = 1;
          }

          // Update font size immediately for UI feedback
          if (option->name == VITASHELL_SETTINGS_FONT_SIZE) {
            extern float current_font_size;
            if (vitashell_config.font_size == 0) current_font_size = 0.75f;
            else if (vitashell_config.font_size == 1) current_font_size = 1.0f;
            else if (vitashell_config.font_size == 2) current_font_size = 1.25f;
            else current_font_size = 1.0f;
          }
        }

        break;
      }
    }
  }

  // Enhanced navigation with automatic scrolling
  if (hold_pad[PAD_UP] || hold2_pad[PAD_LEFT_ANALOG_UP]) {
    if (settings_menu.option_sel > 0) {
      settings_menu.option_sel--;
      // Auto-scroll up if selection goes above visible area
      if (settings_menu.option_sel < 2) {
        settings_scroll_pos = MAX(0, settings_scroll_pos - 1);
      }
    } else if (settings_menu.entry_sel > 0) {
      settings_menu.entry_sel--;
      // Set to last option of previous entry - with bounds check
      int prev_entry_options = settings_menu_entries[settings_menu.entry_sel].n_options;
      settings_menu.option_sel = (prev_entry_options > 0) ? (prev_entry_options - 1) : 0;
      // Auto-scroll to show the new section
      settings_scroll_pos = MAX(0, settings_scroll_pos - 2);
    }
  } else if (hold_pad[PAD_DOWN] || hold2_pad[PAD_LEFT_ANALOG_DOWN]) {
    if (settings_menu.option_sel < visible_option_count - 1) {
      settings_menu.option_sel++;
      // Auto-scroll down if selection goes below visible area
      if (settings_menu.option_sel > MAX_VISIBLE_OPTIONS - 3) {
        settings_scroll_pos++;
      }
    } else if (settings_menu.entry_sel < n_settings_entries - 1) {
      settings_menu.entry_sel++;
      settings_menu.option_sel = 0;
      // Auto-scroll to show the new section
      settings_scroll_pos++;
    }
  }

  // L / R switch the settings page (Interface, General, System)
  if (pressed_pad[PAD_LTRIGGER]) {
    setSettingsPage(settings_page - 1);
    settings_scroll_pos = 0;
    return;
  } else if (pressed_pad[PAD_RTRIGGER]) {
    setSettingsPage(settings_page + 1);
    settings_scroll_pos = 0;
    return;
  }

  // Close
  if (pressed_pad[PAD_START] || pressed_pad[PAD_CANCEL]) {
    closeSettingsMenu();
  }
}
