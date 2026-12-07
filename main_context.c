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
#include "browser.h"
#include "init.h"
#include "io_process.h"
#include "context_menu.h"
#include "file.h"
#include "language.h"
#include "property_dialog.h"
#include "message_dialog.h"
#include "netcheck_dialog.h"
#include "ime_dialog.h"
#include "utils.h"
#include "usb.h"
#include "pfs.h"
#include "cso_process.h"
#include "bubble.h"
#include "extract_all.h"
#include "queue.h"
#include "reports.h"
#include "webshare.h"
#include "tai_editor.h"
#include "history.h"
#include "help.h"
#include "find.h"

// External variables from main.c
extern char last_installed_titleid[12];
extern volatile int is_direct_launch;


enum MenuHomeEntrys {
  MENU_HOME_ENTRY_REFRESH_LIVEAREA,
  MENU_HOME_ENTRY_REFRESH_LICENSE_DB,
  MENU_HOME_ENTRY_MOUNT_UMA0,
  MENU_HOME_ENTRY_MOUNT_IMC0,
  MENU_HOME_ENTRY_MOUNT_XMC0,
  MENU_HOME_ENTRY_UMOUNT_UMA0,
  MENU_HOME_ENTRY_UMOUNT_IMC0,
  MENU_HOME_ENTRY_UMOUNT_XMC0,
  MENU_HOME_ENTRY_MOUNT_USB_UX0,
  MENU_HOME_ENTRY_UMOUNT_USB_UX0,
  MENU_HOME_ENTRY_MOUNT_GAMECARD_UX0,
  MENU_HOME_ENTRY_UMOUNT_GAMECARD_UX0,
};

MenuEntry menu_home_entries[] = {
  { REFRESH_LIVEAREA,     0, 0, CTX_INVISIBLE },
  { REFRESH_LICENSE_DB,   1, 0, CTX_INVISIBLE },
  { MOUNT_UMA0,           3, 0, CTX_INVISIBLE },
  { MOUNT_IMC0,           4, 0, CTX_INVISIBLE },
  { MOUNT_XMC0,           5, 0, CTX_INVISIBLE },
  { UMOUNT_UMA0,          7, 0, CTX_INVISIBLE },
  { UMOUNT_IMC0,          8, 0, CTX_INVISIBLE },
  { UMOUNT_XMC0,          9, 0, CTX_INVISIBLE },
  { MOUNT_USB_UX0,       11, 0, CTX_INVISIBLE },
  { UMOUNT_USB_UX0,      12, 0, CTX_INVISIBLE },
  { MOUNT_GAMECARD_UX0,  14, 0, CTX_INVISIBLE },
  { UMOUNT_GAMECARD_UX0, 15, 0, CTX_INVISIBLE },
};

#define N_MENU_HOME_ENTRIES (sizeof(menu_home_entries) / sizeof(MenuEntry))

enum MenuMainEntrys {
  MENU_MAIN_ENTRY_OPEN_DECRYPTED,
  MENU_MAIN_ENTRY_MARK_UNMARK_ALL,
  MENU_MAIN_ENTRY_MOVE,
  MENU_MAIN_ENTRY_COPY,
  MENU_MAIN_ENTRY_PASTE,
  MENU_MAIN_ENTRY_DELETE,
  MENU_MAIN_ENTRY_RENAME,
  MENU_MAIN_ENTRY_PROPERTIES,
  MENU_MAIN_ENTRY_LAUNCH_APP,
  MENU_MAIN_ENTRY_NEW,
  MENU_MAIN_ENTRY_SORT_BY,
  MENU_MAIN_ENTRY_MORE,
  MENU_MAIN_ENTRY_ADHOC,
  MENU_MAIN_ENTRY_BOOKMARKS,
  MENU_MAIN_ENTRY_FIND,
};

MenuEntry menu_main_entries[] = {
  { OPEN_DECRYPTED, 0, 0, CTX_INVISIBLE },
  { MARK_ALL,       1, 0, CTX_INVISIBLE },
  { MOVE,           3, 0, CTX_INVISIBLE },
  { COPY,           4, 0, CTX_INVISIBLE },
  { PASTE,          5, 0, CTX_INVISIBLE },
  { DELETE,         7, 0, CTX_INVISIBLE },
  { RENAME,         8, 0, CTX_INVISIBLE },
  { PROPERTIES,     10, 0, CTX_INVISIBLE },
  { LAUNCH_APP_GAME, 11, 0, CTX_INVISIBLE },
  { NEW,            12, CTX_FLAG_MORE, CTX_VISIBLE },
  { SORT_BY,        13, CTX_FLAG_MORE, CTX_VISIBLE },
  { MORE,           14, CTX_FLAG_MORE, CTX_INVISIBLE },
  { ADHOC_TRANSFER, 16, CTX_FLAG_MORE, CTX_INVISIBLE },
  { BOOKMARKS,      17, CTX_FLAG_MORE, CTX_INVISIBLE },
  { FIND_BY_NAME,    2, 0, CTX_INVISIBLE },
};

#define N_MENU_MAIN_ENTRIES (sizeof(menu_main_entries) / sizeof(MenuEntry))

enum MenuSortEntrys {
  MENU_SORT_ENTRY_BY_NAME,
  MENU_SORT_ENTRY_BY_SIZE,
  MENU_SORT_ENTRY_BY_DATE,
};

MenuEntry menu_sort_entries[] = {
  { BY_NAME, 13, 0, CTX_INVISIBLE },
  { BY_SIZE, 14, 0, CTX_INVISIBLE },
  { BY_DATE, 15, 0, CTX_INVISIBLE },
};

#define N_MENU_SORT_ENTRIES (sizeof(menu_sort_entries) / sizeof(MenuEntry))

enum MenuBookmarksEntrys {
  MENU_BOOKMARKS_SHOW_BOOKMARKS,
  MENU_BOOKMARKS_RECENT_FILES
};

MenuEntry menu_bookmark_entries[] = {
  { BOOKMARKS_SHOW,    17, 0, CTX_INVISIBLE },
  { RECENT_FILES_SHOW, 18, 0, CTX_INVISIBLE },
};

#define N_MENU_BOOKMARK_ENTRIES (sizeof(menu_bookmark_entries) / sizeof(MenuEntry))

enum MenuAdhocEntrys {
  MENU_ADHOC_SEND,
  MENU_ADHOC_RECEIVE
};

MenuEntry menu_adhoc_entries[] = {
  { SEND,    16, 0, CTX_INVISIBLE },
  { RECEIVE, 17, 0, CTX_INVISIBLE },
};

#define N_MENU_ADHOC_ENTRIES (sizeof(menu_adhoc_entries) / sizeof(MenuEntry))

enum MenuMoreEntrys {
  MENU_MORE_ENTRY_CALCULATE_SHA1,
  MENU_MORE_ENTRY_CALCULATE_MD5,
  MENU_MORE_ENTRY_CALCULATE_SHA256,
  MENU_MORE_ENTRY_COMPRESS,
  MENU_MORE_ENTRY_INSTALL_ALL,
  MENU_MORE_ENTRY_INSTALL_FOLDER,
  MENU_MORE_ENTRY_EXPORT_MEDIA,
  MENU_MORE_ENTRY_TO_CSO,
  MENU_MORE_ENTRY_FROM_CSO,
  MENU_MORE_ENTRY_CHD_TO_BINCUE,
  MENU_MORE_ENTRY_PACK_CHD,
  MENU_MORE_ENTRY_CREATE_BUBBLE,
  MENU_MORE_ENTRY_EXTRACT_ALL,
  MENU_MORE_ENTRY_SPACE_USAGE,
  MENU_MORE_ENTRY_FIND_DUPLICATES,
  MENU_MORE_ENTRY_SMART_COLLECTIONS,
  MENU_MORE_ENTRY_WEB_TRANSFER,
  MENU_MORE_ENTRY_TAI_EDITOR,
  MENU_MORE_ENTRY_HISTORY,
  MENU_MORE_ENTRY_SHARE_QR,
  MENU_MORE_ENTRY_HELP,
};

MenuEntry menu_more_entries[] = {
  { CALCULATE_SHA1,   0, 0, CTX_INVISIBLE },
  { CALCULATE_MD5,    1, 0, CTX_INVISIBLE },
  { CALCULATE_SHA256, 2, 0, CTX_INVISIBLE },
  { COMPRESS,         4, 0, CTX_INVISIBLE },
  { INSTALL_ALL,      5, 0, CTX_INVISIBLE },
  { INSTALL_FOLDER,   6, 0, CTX_INVISIBLE },
  { EXPORT_MEDIA,     7, 0, CTX_INVISIBLE },
  { TO_CSO,           8, 0, CTX_INVISIBLE },
  { FROM_CSO,         9, 0, CTX_INVISIBLE },
  { CHD_TO_BINCUE,   10, 0, CTX_INVISIBLE },
  { PACK_CHD,        11, 0, CTX_INVISIBLE },
  { CREATE_BUBBLE,   12, 0, CTX_INVISIBLE },
  { EXTRACT_ALL,     13, 0, CTX_INVISIBLE },
  { SPACE_USAGE,     14, 0, CTX_INVISIBLE },
  { FIND_DUPLICATES, 15, 0, CTX_INVISIBLE },
  { SMART_COLLECTIONS, 16, 0, CTX_INVISIBLE },
  { WEB_TRANSFER,    17, 0, CTX_INVISIBLE },
  { TAI_EDITOR,      18, 0, CTX_INVISIBLE },
  { HISTORY_VIEW,    19, 0, CTX_INVISIBLE },
  { SHARE_QR,        20, 0, CTX_INVISIBLE },
  { HELP_HOTKEYS,    21, 0, CTX_INVISIBLE },
};

#define N_MENU_MORE_ENTRIES (sizeof(menu_more_entries) / sizeof(MenuEntry))

enum MenuNewEntrys {
  MENU_NEW_FILE,
  MENU_NEW_FOLDER,
  MENU_NEW_BOOKMARK
};

MenuEntry menu_new_entries[] = {
  { NEW_FILE,      12, 0, CTX_INVISIBLE },
  { NEW_FOLDER,    13, 0, CTX_INVISIBLE },
  { BOOKMARKS_NEW, 14, 0, CTX_INVISIBLE },
};

#define N_MENU_NEW_ENTRIES (sizeof(menu_new_entries) / sizeof(MenuEntry))

static int contextMenuHomeEnterCallback(int sel, void *context);
static int contextMenuMainEnterCallback(int sel, void *context);
static int contextMenuSortEnterCallback(int sel, void *context);
static int contextMenuMoreEnterCallback(int sel, void *context);
static int contextMenuBookmarksEnterCallback(int sel, void *context);
static int contextMenuAdhocEnterCallback(int sel, void *context);
static int contextMenuNewEnterCallback(int sel, void *context);

ContextMenu context_menu_home = {
  .parent = NULL,
  .entries = menu_home_entries,
  .n_entries = N_MENU_HOME_ENTRIES,
  .max_width = 0.0f,
  .callback = contextMenuHomeEnterCallback,
  .sel = -1,
};

ContextMenu context_menu_main = {
  .parent = NULL,
  .entries = menu_main_entries,
  .n_entries = N_MENU_MAIN_ENTRIES,
  .max_width = 0.0f,
  .callback = contextMenuMainEnterCallback,
  .sel = -1,
};

ContextMenu context_menu_sort = {
  .parent = &context_menu_main,
  .entries = menu_sort_entries,
  .n_entries = N_MENU_SORT_ENTRIES,
  .max_width = 0.0f,
  .callback = contextMenuSortEnterCallback,
  .sel = -1,
};

ContextMenu context_menu_more = {
  .parent = &context_menu_main,
  .entries = menu_more_entries,
  .n_entries = N_MENU_MORE_ENTRIES,
  .max_width = 0.0f,
  .callback = contextMenuMoreEnterCallback,
  .sel = -1,
};

ContextMenu context_menu_bookmarks = {
  .parent = &context_menu_main,
  .entries = menu_bookmark_entries,
  .n_entries = N_MENU_BOOKMARK_ENTRIES,
  .max_width = 0.0f,
  .callback = contextMenuBookmarksEnterCallback,
  .sel = -1,
};

ContextMenu context_menu_adhoc = {
  .parent = &context_menu_main,
  .entries = menu_adhoc_entries,
  .n_entries = N_MENU_ADHOC_ENTRIES,
  .max_width = 0.0f,
  .callback = contextMenuAdhocEnterCallback,
  .sel = -1,
};

ContextMenu context_menu_new = {
  .parent = &context_menu_main,
  .entries = menu_new_entries,
  .n_entries = N_MENU_NEW_ENTRIES,
  .max_width = 0.0f,
  .callback = contextMenuNewEnterCallback,
  .sel = -1,
};

void initContextMenuWidth() {
  int i;

  // Home
  for (i = 0; i < N_MENU_HOME_ENTRIES; i++) {
    context_menu_home.max_width = MAX(context_menu_home.max_width, pgf_text_width(language_container[menu_home_entries[i].name]));
  }

  context_menu_home.max_width += 2.0f * CONTEXT_MENU_MARGIN;
  context_menu_home.max_width = MAX(context_menu_home.max_width, CONTEXT_MENU_MIN_WIDTH);

  // Main
  for (i = 0; i < N_MENU_MAIN_ENTRIES; i++) {
    context_menu_main.max_width = MAX(context_menu_main.max_width,
        pgf_text_width(language_container[menu_main_entries[i].name]));

    if (menu_main_entries[i].name == MARK_ALL) {
      menu_main_entries[i].name = UNMARK_ALL;
      i--;
    }
  }

  context_menu_main.max_width += 2.0f * CONTEXT_MENU_MARGIN;
  context_menu_main.max_width = MAX(context_menu_main.max_width, CONTEXT_MENU_MIN_WIDTH);

  // Sort
  for (i = 0; i < N_MENU_SORT_ENTRIES; i++) {
    context_menu_sort.max_width = MAX(context_menu_sort.max_width, pgf_text_width(language_container[menu_sort_entries[i].name]));
  }

  context_menu_sort.max_width += 2.0f * CONTEXT_MENU_MARGIN;
  context_menu_sort.max_width = MAX(context_menu_sort.max_width, CONTEXT_MENU_MIN_WIDTH);

  // More
  for (i = 0; i < N_MENU_MORE_ENTRIES; i++) {
    context_menu_more.max_width = MAX(context_menu_more.max_width, pgf_text_width(language_container[menu_more_entries[i].name]));
  }

  context_menu_more.max_width += 2.0f * CONTEXT_MENU_MARGIN;
  context_menu_more.max_width = MAX(context_menu_more.max_width, CONTEXT_MENU_MIN_WIDTH);

  // New
  for (i = 0; i < N_MENU_NEW_ENTRIES; i++) {
    context_menu_new.max_width = MAX(context_menu_new.max_width,
        pgf_text_width(language_container[menu_new_entries[i].name]));
  }
  context_menu_new.max_width += 2.0f * CONTEXT_MENU_MARGIN;
  context_menu_new.max_width = MAX(context_menu_new.max_width, CONTEXT_MENU_MIN_WIDTH);

  // bookmarks
  for (i = 0; i < N_MENU_BOOKMARK_ENTRIES; i++) {
    context_menu_bookmarks.max_width = MAX(context_menu_bookmarks.max_width, pgf_text_width
        (language_container[menu_bookmark_entries[i].name]));
  }

  context_menu_bookmarks.max_width += 2.0f * CONTEXT_MENU_MARGIN;
  context_menu_bookmarks.max_width = MAX(context_menu_bookmarks.max_width, CONTEXT_MENU_MIN_WIDTH);

  // adhoc
  for (i = 0; i < N_MENU_ADHOC_ENTRIES; i++) {
    context_menu_adhoc.max_width = MAX(context_menu_adhoc.max_width, pgf_text_width
        (language_container[menu_adhoc_entries[i].name]));
  }

  context_menu_adhoc.max_width += 2.0f * CONTEXT_MENU_MARGIN;
  context_menu_adhoc.max_width = MAX(context_menu_adhoc.max_width, CONTEXT_MENU_MIN_WIDTH);


}

void setContextMenuHomeVisibilities() {
  int i;

  // All visible
  for (i = 0; i < N_MENU_HOME_ENTRIES; i++) {
    if (menu_home_entries[i].visibility == CTX_INVISIBLE)
      menu_home_entries[i].visibility = CTX_VISIBLE;
  }

  if (checkFolderExist("uma0:")) {
    menu_home_entries[MENU_HOME_ENTRY_MOUNT_UMA0].visibility = CTX_INVISIBLE;
  } else {
    menu_home_entries[MENU_HOME_ENTRY_MOUNT_USB_UX0].visibility = CTX_INVISIBLE;
  }

  if ((kernel_modid >= 0 || kernel_modid == 0x8002D013) && user_modid >= 0 &&
      shellUserIsUx0Redirected("sdstor0:uma-pp-act-a", "sdstor0:uma-lp-act-entire") == 1) {
    menu_home_entries[MENU_HOME_ENTRY_MOUNT_UMA0].visibility = CTX_INVISIBLE;
    menu_home_entries[MENU_HOME_ENTRY_MOUNT_USB_UX0].visibility = CTX_INVISIBLE;
  } else {
    menu_home_entries[MENU_HOME_ENTRY_UMOUNT_USB_UX0].visibility = CTX_INVISIBLE;
  }

  if (!checkFileExist("sdstor0:gcd-lp-ign-entire")) {
    menu_home_entries[MENU_HOME_ENTRY_MOUNT_GAMECARD_UX0].visibility = CTX_INVISIBLE;
    menu_home_entries[MENU_HOME_ENTRY_UMOUNT_GAMECARD_UX0].visibility = CTX_INVISIBLE;
  } else {
    if ((kernel_modid >= 0 || kernel_modid == 0x8002D013) && user_modid >= 0 &&
        shellUserIsUx0Redirected("sdstor0:gcd-lp-ign-entire", "sdstor0:gcd-lp-ign-entire") == 1) {
      menu_home_entries[MENU_HOME_ENTRY_MOUNT_GAMECARD_UX0].visibility = CTX_INVISIBLE;
    } else {
      menu_home_entries[MENU_HOME_ENTRY_UMOUNT_GAMECARD_UX0].visibility = CTX_INVISIBLE;
    }
  }

  // Invisible if already mounted or there is no internal storage
  if (!checkFileExist("sdstor0:int-lp-ign-userext") || checkFolderExist("imc0:"))
    menu_home_entries[MENU_HOME_ENTRY_MOUNT_IMC0].visibility = CTX_INVISIBLE;

  // Invisible if already mounted or there is no Memory Card
  if (!checkFileExist("sdstor0:xmc-lp-ign-userext") || checkFolderExist("xmc0:"))
    menu_home_entries[MENU_HOME_ENTRY_MOUNT_XMC0].visibility = CTX_INVISIBLE;

  // Invisible if not mounted
  if (!checkFolderExist("uma0:"))
    menu_home_entries[MENU_HOME_ENTRY_UMOUNT_UMA0].visibility = CTX_INVISIBLE;

  // Invisible if not mounted
  if (!checkFolderExist("imc0:"))
    menu_home_entries[MENU_HOME_ENTRY_UMOUNT_IMC0].visibility = CTX_INVISIBLE;

  // Invisible if not mounted
  if (!checkFolderExist("xmc0:"))
    menu_home_entries[MENU_HOME_ENTRY_UMOUNT_XMC0].visibility = CTX_INVISIBLE;

  // Go to first entry
  for (i = 0; i < N_MENU_HOME_ENTRIES; i++) {
    if (menu_home_entries[i].visibility == CTX_VISIBLE) {
      context_menu_home.sel = i;
      break;
    }
  }

  if (i == N_MENU_HOME_ENTRIES)
    context_menu_home.sel = -1;
}

void setContextMenuMainVisibilities() {
  int i;

  // All visible
  for (i = 0; i < N_MENU_MAIN_ENTRIES; i++) {
    if (menu_main_entries[i].visibility == CTX_INVISIBLE)
      menu_main_entries[i].visibility = CTX_VISIBLE;
  }

  FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
  if (!file_entry)
    return;

  // menu_main_entries[MENU_MAIN_ENTRY_SEND].flags = CTX_FLAG_BARRIER;
  // menu_main_entries[MENU_MAIN_ENTRY_RECEIVE].flags = 0;

  // Invisble entries when on '..'
  if (strcmp(file_entry->name, DIR_UP) == 0) {
    menu_main_entries[MENU_MAIN_ENTRY_OPEN_DECRYPTED].visibility = CTX_INVISIBLE;
    menu_main_entries[MENU_MAIN_ENTRY_MARK_UNMARK_ALL].visibility = CTX_INVISIBLE;
    menu_main_entries[MENU_MAIN_ENTRY_MOVE].visibility = CTX_INVISIBLE;
    menu_main_entries[MENU_MAIN_ENTRY_COPY].visibility = CTX_INVISIBLE;
    menu_main_entries[MENU_MAIN_ENTRY_DELETE].visibility = CTX_INVISIBLE;
    menu_main_entries[MENU_MAIN_ENTRY_RENAME].visibility = CTX_INVISIBLE;
    menu_main_entries[MENU_MAIN_ENTRY_PROPERTIES].visibility = CTX_INVISIBLE;
  }

  // Invisible 'Paste' if nothing is copied yet
  if (copy_list.length == 0) {
    menu_main_entries[MENU_MAIN_ENTRY_PASTE].visibility = CTX_INVISIBLE;
  }

  // Invisible write operations in archives
  // TODO: read-only mount points
  if (isInArchive() || (pfs_mounted_path[0] && strstr(file_list.path, pfs_mounted_path) && read_only)) {
    menu_main_entries[MENU_MAIN_ENTRY_OPEN_DECRYPTED].visibility = CTX_INVISIBLE;
    menu_main_entries[MENU_MAIN_ENTRY_MOVE].visibility = CTX_INVISIBLE;
    menu_main_entries[MENU_MAIN_ENTRY_PASTE].visibility = CTX_INVISIBLE;
    menu_main_entries[MENU_MAIN_ENTRY_DELETE].visibility = CTX_INVISIBLE;
    menu_main_entries[MENU_MAIN_ENTRY_RENAME].visibility = CTX_INVISIBLE;
    menu_main_entries[MENU_MAIN_ENTRY_NEW].visibility = CTX_INVISIBLE;
  }

  // Mark/Unmark all text
  if (mark_list.length == (file_list.length - 1)) { // All marked
    menu_main_entries[MENU_MAIN_ENTRY_MARK_UNMARK_ALL].name = UNMARK_ALL;
  } else { // Not all marked yet
    // On marked entry
    if (fileListFindEntry(&mark_list, file_entry->name)) {
      menu_main_entries[MENU_MAIN_ENTRY_MARK_UNMARK_ALL].name = UNMARK_ALL;
    } else {
      menu_main_entries[MENU_MAIN_ENTRY_MARK_UNMARK_ALL].name = MARK_ALL;
    }
  }

  // Invisible if it's not folder or sce_pfs does not exist
  if (!file_entry->is_folder) {
    menu_main_entries[MENU_MAIN_ENTRY_OPEN_DECRYPTED].visibility = CTX_INVISIBLE;
  } else {
    char path[MAX_PATH_LENGTH];
    snprintf(path, MAX_PATH_LENGTH, "%s%ssce_pfs", file_list.path, file_entry->name);

    if (!checkFolderExist(path))
      menu_main_entries[MENU_MAIN_ENTRY_OPEN_DECRYPTED].visibility = CTX_INVISIBLE;
  }

  // Launch app/game only visible for VPK files
  if (file_entry->type != FILE_TYPE_VPK) {
    menu_main_entries[MENU_MAIN_ENTRY_LAUNCH_APP].visibility = CTX_INVISIBLE;
  }

  // Go to first entry
  for (i = 0; i < N_MENU_MAIN_ENTRIES; i++) {
    if (menu_main_entries[i].visibility == CTX_VISIBLE) {
      context_menu_main.sel = i;
      break;
    }
  }

  if (i == N_MENU_MAIN_ENTRIES)
    context_menu_main.sel = -1;
}

void setContextMenuBookmarksVisibilities() {
  int i;
  // All visible
  for (i = 0; i < N_MENU_BOOKMARK_ENTRIES; i++) {
    if (menu_bookmark_entries[i].visibility == CTX_INVISIBLE)
      menu_bookmark_entries[i].visibility = CTX_VISIBLE;
  }

  FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
  if (!file_entry)
    return;

  if (strcmp(file_list.path, VITASHELL_BOOKMARKS_PATH) == 0) {
    menu_bookmark_entries[MENU_BOOKMARKS_SHOW_BOOKMARKS].visibility = CTX_INVISIBLE;
  }

  if (strcmp(file_list.path, VITASHELL_RECENT_PATH) == 0) {
    menu_bookmark_entries[MENU_BOOKMARKS_RECENT_FILES].visibility = CTX_INVISIBLE;
  }

  // Go to first entry
  for (i = 0; i < N_MENU_BOOKMARK_ENTRIES; i++) {
    if (menu_bookmark_entries[i].visibility == CTX_VISIBLE) {
      context_menu_bookmarks.sel = i;
      break;
    }
  }

  if (i == N_MENU_BOOKMARK_ENTRIES)
    context_menu_bookmarks.sel = -1;

}
void setContextMenuAdhocVisibilities() {
  int i;
  // All visible
  for (i = 0; i < N_MENU_ADHOC_ENTRIES; i++) {
    if (menu_adhoc_entries[i].visibility == CTX_INVISIBLE)
      menu_adhoc_entries[i].visibility = CTX_VISIBLE;
  }

  FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
  if (!file_entry)
    return;

  // Invisble entries when on '..'
  if (strcmp(file_entry->name, DIR_UP) == 0) {
    menu_adhoc_entries[MENU_ADHOC_SEND].visibility = CTX_INVISIBLE;
    // menu_adhoc_entries[MENU_ADHOC_RECEIVE].flags = CTX_FLAG_BARRIER;
  }

  // Invisible write operations in archives
  // TODO: read-only mount points
  if (isInArchive() || (pfs_mounted_path[0] && strstr(file_list.path, pfs_mounted_path) && read_only)) {
    menu_adhoc_entries[MENU_ADHOC_SEND].visibility = CTX_INVISIBLE;
    menu_adhoc_entries[MENU_ADHOC_RECEIVE].visibility = CTX_INVISIBLE;
  }
  // Go to first entry
  for (i = 0; i < N_MENU_ADHOC_ENTRIES; i++) {
    if (menu_adhoc_entries[i].visibility == CTX_VISIBLE) {
      context_menu_adhoc.sel = i;
      break;
    }
  }

  if (i == N_MENU_ADHOC_ENTRIES)
    context_menu_adhoc.sel = -1;
}

void setContextMenuSortVisibilities() {
  int i;

  // All visible
  for (i = 0; i < N_MENU_SORT_ENTRIES; i++) {
    if (menu_sort_entries[i].visibility == CTX_INVISIBLE)
      menu_sort_entries[i].visibility = CTX_VISIBLE;
  }

  // Invisible when it's the current mode
  if (sort_mode == SORT_BY_NAME)
    menu_sort_entries[MENU_SORT_ENTRY_BY_NAME].visibility = CTX_INVISIBLE;
  else if (sort_mode == SORT_BY_SIZE)
    menu_sort_entries[MENU_SORT_ENTRY_BY_SIZE].visibility = CTX_INVISIBLE;
  else if (sort_mode == SORT_BY_DATE)
    menu_sort_entries[MENU_SORT_ENTRY_BY_DATE].visibility = CTX_INVISIBLE;

  // Go to first entry
  for (i = 0; i < N_MENU_SORT_ENTRIES; i++) {
    if (menu_sort_entries[i].visibility == CTX_VISIBLE) {
      context_menu_sort.sel = i;
      break;
    }
  }

  if (i == N_MENU_SORT_ENTRIES)
    context_menu_sort.sel = -1;
}

void setContextMenuMoreVisibilities() {
  int i;

  // All visible
  for (i = 0; i < N_MENU_MORE_ENTRIES; i++) {
    if (menu_more_entries[i].visibility == CTX_INVISIBLE)
      menu_more_entries[i].visibility = CTX_VISIBLE;
  }

  FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
  if (!file_entry)
    return;

  // Invisble entries when on '..'
  if (strcmp(file_entry->name, DIR_UP) == 0) {
    menu_more_entries[MENU_MORE_ENTRY_COMPRESS].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_INSTALL_ALL].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_INSTALL_FOLDER].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_EXPORT_MEDIA].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_CALCULATE_SHA1].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_CALCULATE_MD5].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_CALCULATE_SHA256].visibility = CTX_INVISIBLE;
  }

  // Invisble operations in archives
  if (isInArchive() || (pfs_mounted_path[0] && strstr(file_list.path, pfs_mounted_path) && read_only)) {
    menu_more_entries[MENU_MORE_ENTRY_COMPRESS].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_INSTALL_ALL].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_INSTALL_FOLDER].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_EXPORT_MEDIA].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_CALCULATE_SHA1].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_CALCULATE_MD5].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_CALCULATE_SHA256].visibility = CTX_INVISIBLE;
  }

  if (file_entry->is_folder) {
    menu_more_entries[MENU_MORE_ENTRY_CALCULATE_SHA1].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_CALCULATE_MD5].visibility = CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_CALCULATE_SHA256].visibility = CTX_INVISIBLE;

    char check_path[MAX_PATH_LENGTH];

    do {
      if (strcasecmp(file_list.path, "ux0:app/") == 0 ||
          strcasecmp(file_list.path, "ux0:patch/") == 0) {
        menu_more_entries[MENU_MORE_ENTRY_INSTALL_FOLDER].visibility = CTX_INVISIBLE;
        break;
      }

      snprintf(check_path, MAX_PATH_LENGTH, "%s%s/eboot.bin", file_list.path, file_entry->name);
      if (!checkFileExist(check_path)) {
        menu_more_entries[MENU_MORE_ENTRY_INSTALL_FOLDER].visibility = CTX_INVISIBLE;
        break;
      }

      snprintf(check_path, MAX_PATH_LENGTH, "%s%s/sce_sys/param.sfo", file_list.path, file_entry->name);
      if (!checkFileExist(check_path)) {
        menu_more_entries[MENU_MORE_ENTRY_INSTALL_FOLDER].visibility = CTX_INVISIBLE;
        break;
      }
    } while (0);
  } else {
    menu_more_entries[MENU_MORE_ENTRY_INSTALL_FOLDER].visibility = CTX_INVISIBLE;
  }

  if(file_entry->type != FILE_TYPE_VPK) {
    menu_more_entries[MENU_MORE_ENTRY_INSTALL_ALL].visibility = CTX_INVISIBLE;
  }

  // Clear install_list when refreshing context menu to prevent unwanted installations
  fileListEmpty(&install_list);

  // Invisible export for non-media files
  if (!file_entry->is_folder &&
    file_entry->type != FILE_TYPE_BMP && file_entry->type != FILE_TYPE_JPEG &&
    file_entry->type != FILE_TYPE_PNG && file_entry->type != FILE_TYPE_MP3 &&
    file_entry->type != FILE_TYPE_MP4) {
    menu_more_entries[MENU_MORE_ENTRY_EXPORT_MEDIA].visibility = CTX_INVISIBLE;
  }

  // ISO <-> CSO conversion
  {
    const char *ext = strrchr(file_entry->name, '.');
    int is_file = !file_entry->is_folder && strcmp(file_entry->name, DIR_UP) != 0 && !isInArchive() &&
                  !(pfs_mounted_path[0] && strstr(file_list.path, pfs_mounted_path) && read_only);
    menu_more_entries[MENU_MORE_ENTRY_TO_CSO].visibility = (is_file && ext && strcasecmp(ext, ".iso") == 0) ? CTX_VISIBLE : CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_FROM_CSO].visibility = (is_file && ext && strcasecmp(ext, ".cso") == 0) ? CTX_VISIBLE : CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_PACK_CHD].visibility = (is_file && ext && (strcasecmp(ext, ".cue") == 0 || strcasecmp(ext, ".iso") == 0)) ? CTX_VISIBLE : CTX_INVISIBLE;
    {
      char gp[MAX_PATH_LENGTH];
      snprintf(gp, sizeof(gp), "%s%s/EBOOT.PBP", file_list.path, file_entry->name);
      int in_game = file_entry->is_folder && !isInArchive() && strstr(file_list.path, "pspemu/PSP/GAME") != NULL;
      menu_more_entries[MENU_MORE_ENTRY_CREATE_BUBBLE].visibility = (in_game && checkFileExist(gp)) ? CTX_VISIBLE : CTX_INVISIBLE;
    }
    {
      int in_dir = !isInArchive() && strchr(file_list.path, ':') != NULL;
      menu_more_entries[MENU_MORE_ENTRY_SPACE_USAGE].visibility = in_dir ? CTX_VISIBLE : CTX_INVISIBLE;
      menu_more_entries[MENU_MORE_ENTRY_FIND_DUPLICATES].visibility = in_dir ? CTX_VISIBLE : CTX_INVISIBLE;
      menu_more_entries[MENU_MORE_ENTRY_SMART_COLLECTIONS].visibility = !isInArchive() ? CTX_VISIBLE : CTX_INVISIBLE;
      menu_more_entries[MENU_MORE_ENTRY_WEB_TRANSFER].visibility = CTX_VISIBLE;
      menu_more_entries[MENU_MORE_ENTRY_TAI_EDITOR].visibility = CTX_VISIBLE;
      menu_more_entries[MENU_MORE_ENTRY_HISTORY].visibility = CTX_VISIBLE;
      menu_more_entries[MENU_MORE_ENTRY_HELP].visibility = CTX_VISIBLE;
    }
    menu_more_entries[MENU_MORE_ENTRY_SHARE_QR].visibility = is_file ? CTX_VISIBLE : CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_EXTRACT_ALL].visibility = (is_file && getFileType(file_entry->name) == FILE_TYPE_ARCHIVE) ? CTX_VISIBLE : CTX_INVISIBLE;
    menu_more_entries[MENU_MORE_ENTRY_CHD_TO_BINCUE].visibility = (is_file && ext && strcasecmp(ext, ".chd") == 0) ? CTX_VISIBLE : CTX_INVISIBLE;
  }

  // Go to first entry
  for (i = 0; i < N_MENU_MORE_ENTRIES; i++) {
    if (menu_more_entries[i].visibility == CTX_VISIBLE) {
      context_menu_more.sel = i;
      break;
    }
  }

  if (i == N_MENU_MORE_ENTRIES)
    context_menu_more.sel = -1;
}

void setContextMenuNewVisibilities() {
  int i;

  // All visible
  for (i = 0; i < N_MENU_NEW_ENTRIES; i++) {
    if (menu_new_entries[i].visibility == CTX_INVISIBLE)
      menu_new_entries[i].visibility = CTX_VISIBLE;
  }

  // Go to first entry
  for (i = 0; i < N_MENU_NEW_ENTRIES; i++) {
    if (menu_new_entries[i].visibility == CTX_VISIBLE) {
      context_menu_new.sel = i;
      break;
    }
  }

  FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
  if (file_entry) {
    snprintf(cur_file, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);
    if (strncmp(cur_file, VITASHELL_BOOKMARKS_PATH, MAX_PATH_LENGTH) == 0) {
      menu_new_entries[MENU_NEW_BOOKMARK].visibility = CTX_INVISIBLE;
    }
    // Invisble entries when on '..'
    if (strcmp(file_entry->name, DIR_UP) == 0 || file_entry->is_symlink) {
      menu_new_entries[MENU_NEW_BOOKMARK].visibility = CTX_INVISIBLE;
    }
  } else {
    menu_new_entries[MENU_NEW_BOOKMARK].visibility = CTX_INVISIBLE;
  }


  if (i == N_MENU_NEW_ENTRIES)
    context_menu_new.sel = -1;
}

static int contextMenuHomeEnterCallback(int sel, void *context) {
  switch (sel) {
    case MENU_HOME_ENTRY_REFRESH_LIVEAREA:
    {
      if (is_safe_mode) {
        infoDialog(language_container[EXTENDED_PERMISSIONS_REQUIRED]);
      } else {
        initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, language_container[REFRESH_LIVEAREA_QUESTION]);
        setDialogStep(DIALOG_STEP_REFRESH_LIVEAREA_QUESTION);
      }

      break;
    }

    case MENU_HOME_ENTRY_REFRESH_LICENSE_DB:
    {
      if (is_safe_mode) {
        infoDialog(language_container[EXTENDED_PERMISSIONS_REQUIRED]);
      } else {
        initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, language_container[REFRESH_LICENSE_DB_QUESTION]);
        setDialogStep(DIALOG_STEP_REFRESH_LICENSE_DB_QUESTION);
      }

      break;
    }

    case MENU_HOME_ENTRY_MOUNT_UMA0:
    {
      if (is_safe_mode) {
        infoDialog(language_container[EXTENDED_PERMISSIONS_REQUIRED]);
      } else {
        if (checkFileExist("sdstor0:uma-lp-act-entire")) {
          int res = mount(0xF00, NULL, 0);
          if (res < 0)
            errorDialog(res);
          else
            infoDialog(language_container[UMA0_MOUNTED]);
          refreshFileList();
        } else {
          initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_CANCEL, language_container[USB_WAIT_ATTACH]);
          setDialogStep(DIALOG_STEP_USB_ATTACH_WAIT);
        }
      }

      break;
    }

    case MENU_HOME_ENTRY_MOUNT_IMC0:
    {
      if (is_safe_mode) {
        infoDialog(language_container[EXTENDED_PERMISSIONS_REQUIRED]);
      } else {
        int res = mount(0xD00, NULL, 2);
        if (res < 0)
          errorDialog(res);
        else
          infoDialog(language_container[IMC0_MOUNTED]);
        refreshFileList();
      }

      break;
    }

    case MENU_HOME_ENTRY_MOUNT_XMC0:
    {
      if (is_safe_mode) {
        infoDialog(language_container[EXTENDED_PERMISSIONS_REQUIRED]);
      } else {
        int res = mount(0xE00, NULL, 2);
        if (res < 0)
          errorDialog(res);
        else
          infoDialog(language_container[XMC0_MOUNTED]);
        refreshFileList();
      }

      break;
    }
    
    case MENU_HOME_ENTRY_UMOUNT_UMA0:
    {
      if (is_safe_mode) {
        infoDialog(language_container[EXTENDED_PERMISSIONS_REQUIRED]);
      } else {
        vshIoUmount(0xF00, 0, 0, 0);
        vshIoUmount(0xF00, 1, 0, 0);
        infoDialog(language_container[UMA0_UMOUNTED]);
        refreshFileList();
      }

      break;
    }

    case MENU_HOME_ENTRY_UMOUNT_IMC0:
    {
      if (is_safe_mode) {
        infoDialog(language_container[EXTENDED_PERMISSIONS_REQUIRED]);
      } else {
        vshIoUmount(0xD00, 0, 0, 0);
        vshIoUmount(0xD00, 1, 0, 0);
        infoDialog(language_container[IMC0_UMOUNTED]);
        refreshFileList();
      }

      break;
    }
    
    case MENU_HOME_ENTRY_UMOUNT_XMC0:
    {
      if (is_safe_mode) {
        infoDialog(language_container[EXTENDED_PERMISSIONS_REQUIRED]);
      } else {
        vshIoUmount(0xE00, 0, 0, 0);
        vshIoUmount(0xE00, 1, 0, 0);
        infoDialog(language_container[XMC0_UMOUNTED]);
        refreshFileList();
      }

      break;
    }
    
    case MENU_HOME_ENTRY_MOUNT_USB_UX0:
    {
      if (mountUsbUx0() >= 0) {
        infoDialog(language_container[USB_UX0_MOUNTED]);
        refreshFileList();
      }
      break;
    }

    case MENU_HOME_ENTRY_UMOUNT_USB_UX0:
    {
      if (umountUsbUx0() >= 0) {
        infoDialog(language_container[USB_UX0_UMOUNTED]);
        refreshFileList();
      }
      break;
    }
    
    case MENU_HOME_ENTRY_MOUNT_GAMECARD_UX0:
    {
      if (mountGamecardUx0() >= 0) {
        infoDialog(language_container[GAMECARD_UX0_MOUNTED]);
        refreshFileList();
      }
      break;
    }

    case MENU_HOME_ENTRY_UMOUNT_GAMECARD_UX0:
    {
      if (umountGamecardUx0() >= 0) {
        infoDialog(language_container[GAMECARD_UX0_UMOUNTED]);
        refreshFileList();
      }
      break;
    }
  }

  return CONTEXT_MENU_CLOSING;
}

static int contextMenuMainEnterCallback(int sel, void *context) {
  switch (sel) {

    case MENU_MAIN_ENTRY_FIND:
      initImeDialog(language_container[FIND_BY_NAME], findLastQuery(), 64, SCE_IME_TYPE_DEFAULT, 0, 0);
      setDialogStep(DIALOG_STEP_FIND);
      break;

    case MENU_MAIN_ENTRY_OPEN_DECRYPTED:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        char path[MAX_PATH_LENGTH];
        int res;

        pfsUmount();

        snprintf(path, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);
        res = pfsMount(path);

        // In case we're at ux0:patch or grw0:patch we need to apply the mounting at ux0:app or gro0:app
        if (res < 0) {
          if (strncasecmp(file_list.path, "ux0:patch", 9) == 0 ||
              strncasecmp(file_list.path, "grw0:patch", 10) == 0) {
            snprintf(path, MAX_PATH_LENGTH, "ux0:app/%s", file_entry->name);
            res = pfsMount(path);

            if (res < 0) {
              snprintf(path, MAX_PATH_LENGTH, "gro0:app/%s", file_entry->name);
              res = pfsMount(path);
            }
          }
        }

        if (res < 0)
          errorDialog(res);

        if (res >= 0) {
          addEndSlash(file_list.path);
          strcat(file_list.path, file_entry->name);
          strcpy(pfs_mounted_path, file_list.path);
          dirLevelUp();

          // Save last dir
          WriteFile(VITASHELL_LASTDIR, file_list.path, strlen(file_list.path) + 1);

          // Open folder
          int res = refreshFileList();
          if (res < 0)
            errorDialog(res);
        } else {
          errorDialog(res);
        }
      }

      break;
    }

    case MENU_MAIN_ENTRY_MARK_UNMARK_ALL:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        int on_marked_entry = 0;
        int length = mark_list.length;

        if (fileListFindEntry(&mark_list, file_entry->name))
          on_marked_entry = 1;

        // Empty mark list
        fileListEmpty(&mark_list);

        // Mark all if not all entries are marked yet and we are not focusing on a marked entry
        if (length != (file_list.length - 1) && !on_marked_entry) {
          FileListEntry *file_entry = file_list.head->next; // Ignore '..'

          int i;
          for (i = 0; i < file_list.length - 1; i++) {
            fileListAddEntry(&mark_list, fileListCopyEntry(file_entry), SORT_NONE);

            // Next
            file_entry = file_entry->next;
          }
        }
      }

      break;
    }

    case MENU_MAIN_ENTRY_MOVE:
    case MENU_MAIN_ENTRY_COPY:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        // Umount if last path copied from is the pfs mounted path
        if (pfs_mounted_path[0] &&
            !strstr(file_list.path, pfs_mounted_path) &&
             strstr(copy_list.path, pfs_mounted_path)) {
          pfsUmount();
        }

        // Mode
        if (sel == MENU_MAIN_ENTRY_MOVE) {
          copy_mode = COPY_MODE_MOVE;
        } else {
          copy_mode = isInArchive() ? COPY_MODE_EXTRACT : COPY_MODE_NORMAL;
        }

        strcpy(archive_copy_path, archive_path);

        // Empty copy list at first
        fileListEmpty(&copy_list);

        // Paths
        if (fileListFindEntry(&mark_list, file_entry->name)) { // On marked entry
          // Copy mark list to copy list
          FileListEntry *mark_entry = mark_list.head;

          int i;
          for (i = 0; i < mark_list.length; i++) {
            fileListAddEntry(&copy_list, fileListCopyEntry(mark_entry), SORT_NONE);

            // Next
            mark_entry = mark_entry->next;
          }
        } else {
          fileListAddEntry(&copy_list, fileListCopyEntry(file_entry), SORT_NONE);
        }

        strcpy(copy_list.path, file_list.path);
        copy_list.is_in_archive = isInArchive();

        char *message;

        // On marked entry
        if (copy_list.length > 1 && fileListFindEntry(&copy_list, file_entry->name)) {
          message = language_container[COPIED_FILES_FOLDERS];
        } else {
          message = language_container[file_entry->is_folder ? COPIED_FOLDER : COPIED_FILE];
        }

        // Clear any previous titleid before showing copy message to prevent unwanted installation dialog
        memset(last_installed_titleid, 0, sizeof(last_installed_titleid));

        // Copy message
        infoDialog(message, copy_list.length);
      }

      break;
    }

    case MENU_MAIN_ENTRY_PASTE:
    {
      int copy_text = 0;

      switch (copy_mode) {
        case COPY_MODE_NORMAL:
          copy_text = COPYING;
          break;

        case COPY_MODE_MOVE:
          copy_text = MOVING;
          break;

        case COPY_MODE_EXTRACT:
          copy_text = EXTRACTING;
          break;
      }

      // Plain copies and moves between partitions run in the background queue
      int same_part = 0;
      {
        const char *a = strchr(file_list.path, ':'), *b = strchr(copy_list.path, ':');
        if (a && b && (a - file_list.path) == (b - copy_list.path) &&
            strncasecmp(file_list.path, copy_list.path, a - file_list.path) == 0)
          same_part = 1;
      }
      int queueable = copy_mode != COPY_MODE_EXTRACT && copy_list.length > 0 &&
                      (copy_mode == COPY_MODE_NORMAL || !same_part) &&
                      !(pfs_mounted_path[0] && strstr(copy_list.path, pfs_mounted_path));

      if (queueable) {
        FsJob job;
        memset(&job, 0, sizeof(job));
        job.kind = copy_mode == COPY_MODE_MOVE ? FSJOB_MOVE : FSJOB_COPY;
        snprintf(job.src_dir, sizeof(job.src_dir), "%s", copy_list.path);
        snprintf(job.dst, sizeof(job.dst), "%s", file_list.path);

        char label[48];
        snprintf(label, sizeof(label), "%s", copy_list.head->name);

        int r = fsjobSetNames(&job, copy_list.head, copy_list.length);
        if (r == 0)
          r = queueAddFs(&job, label);

        if (r == 0) {
          fileListEmpty(&mark_list);
          if (copy_mode == COPY_MODE_MOVE)
            fileListEmpty(&copy_list);
        } else {
          errorDialog(r);
        }
        break;
      }

      initMessageDialog(MESSAGE_DIALOG_PROGRESS_BAR, language_container[copy_text]);
      setDialogStep(DIALOG_STEP_PASTE);
      break;
    }

    case MENU_MAIN_ENTRY_DELETE:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        char *message;
        char full_path[MAX_PATH_LENGTH];
        snprintf(full_path, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);

        // Check if file is important/dangerous
        int is_important = isImportantFile(full_path);
        
        // On marked entry
        if (mark_list.length > 1 && fileListFindEntry(&mark_list, file_entry->name)) {
          // Check if any marked file is important
          int important_found = 0;
          FileListEntry *mark_entry = mark_list.head;
          for (int i = 0; i < mark_list.length && !important_found; i++) {
            char mark_path[MAX_PATH_LENGTH];
            snprintf(mark_path, MAX_PATH_LENGTH, "%s%s", file_list.path, mark_entry->name);
            if (isImportantFile(mark_path)) {
              important_found = 1;
            }
            mark_entry = mark_entry->next;
          }
          
          if (important_found) {
            message = language_container[DELETE_IMPORTANT_FILE_QUESTION];
          } else {
            message = language_container[DELETE_FILES_FOLDERS_QUESTION];
          }
        } else {
          if (is_important) {
            message = language_container[DELETE_IMPORTANT_FILE_QUESTION];
          } else {
            message = language_container[file_entry->is_folder ? DELETE_FOLDER_QUESTION : DELETE_FILE_QUESTION];
          }
        }

        initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, message);
        setDialogStep(DIALOG_STEP_DELETE_QUESTION);
      }

      break;
    }

    case MENU_MAIN_ENTRY_RENAME:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        char name[MAX_NAME_LENGTH];
        strcpy(name, file_entry->name);
        removeEndSlash(name);

        initImeDialog(language_container[RENAME], name, MAX_NAME_LENGTH, SCE_IME_TYPE_DEFAULT, 0, 0);

        setDialogStep(DIALOG_STEP_RENAME);
      }

      break;
    }

    case MENU_MAIN_ENTRY_PROPERTIES:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        snprintf(cur_file, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);
        initPropertyDialog(cur_file, file_entry);
      }

      break;
    }

    case MENU_MAIN_ENTRY_LAUNCH_APP:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry && !file_entry->is_folder) {
        int type = getFileType(file_entry->name);
        if (type == FILE_TYPE_VPK) {
          // Only launch if no dialog is currently active (user explicitly selected from context menu)
          if (getDialogStep() == DIALOG_STEP_NONE) {
            // For launch app, install directly without asking and launch after
            snprintf(cur_file, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);

            // Clear any previous titleid to avoid confusion
            memset(last_installed_titleid, 0, sizeof(last_installed_titleid));

            // Set direct launch flag
            is_direct_launch = 1;

            // Start installation directly
            initMessageDialog(MESSAGE_DIALOG_PROGRESS_BAR, language_container[INSTALLING]);
            setDialogStep(DIALOG_STEP_INSTALL_CONFIRMED);
          }
        }
      }

      break;
    }

    case MENU_MAIN_ENTRY_NEW:
    {
      setContextMenu(&context_menu_new);
      setContextMenuNewVisibilities();
      return CONTEXT_MENU_MORE_OPENING;
    }

    case MENU_MAIN_ENTRY_MORE:
    {
      setContextMenu(&context_menu_more);
      setContextMenuMoreVisibilities();
      return CONTEXT_MENU_MORE_OPENING;
    }

    case MENU_MAIN_ENTRY_SORT_BY:
    {
      setContextMenu(&context_menu_sort);
      setContextMenuSortVisibilities();
      return CONTEXT_MENU_MORE_OPENING;
    }

    case MENU_MAIN_ENTRY_BOOKMARKS:
    {
      setContextMenu(&context_menu_bookmarks);
      setContextMenuBookmarksVisibilities();
      return CONTEXT_MENU_MORE_OPENING;
    }

    case MENU_MAIN_ENTRY_ADHOC:
    {
      setContextMenu(&context_menu_adhoc);
      setContextMenuAdhocVisibilities();
      return CONTEXT_MENU_MORE_OPENING;
    }
  }

  return CONTEXT_MENU_CLOSING;
}

static int contextMenuSortEnterCallback(int sel, void *context) {
  switch (sel) {
    case MENU_SORT_ENTRY_BY_NAME:
      sort_mode = SORT_BY_NAME;
      break;

    case MENU_SORT_ENTRY_BY_SIZE:
      sort_mode = SORT_BY_SIZE;
      break;

    case MENU_SORT_ENTRY_BY_DATE:
      sort_mode = SORT_BY_DATE;
      break;
  }

  last_set_sort_mode = sort_mode;

  // Refresh list
  refreshFileList();

  return CONTEXT_MENU_CLOSING;
}
static int contextMenuBookmarksEnterCallback(int sel, void *context) {
  switch (sel) {
    case MENU_BOOKMARKS_SHOW_BOOKMARKS:
    {
      char path[MAX_PATH_LENGTH] = VITASHELL_BOOKMARKS_PATH;
      jump_to_directory_track_current_path(path);
      break;
    }
    case MENU_BOOKMARKS_RECENT_FILES:
    {
      char path[MAX_PATH_LENGTH] = VITASHELL_RECENT_PATH;
      jump_to_directory_track_current_path(path);
      break;
    }
  }
  return CONTEXT_MENU_CLOSING;
}

static int contextMenuAdhocEnterCallback(int sel, void *context) {
  switch(sel) {
    case MENU_ADHOC_RECEIVE: {
      initNetCheckDialog(SCE_NETCHECK_DIALOG_MODE_PSP_ADHOC_CONN, 0);
      setDialogStep(DIALOG_STEP_ADHOC_RECEIVE_NETCHECK);
      break;
    };
    case MENU_ADHOC_SEND : {
      initNetCheckDialog(SCE_NETCHECK_DIALOG_MODE_PSP_ADHOC_JOIN, 60 * 1000 * 1000);
      setDialogStep(DIALOG_STEP_ADHOC_SEND_NETCHECK);
    }
    break;
  }
  return CONTEXT_MENU_CLOSING;
}


static int contextMenuMoreEnterCallback(int sel, void *context) {
  switch (sel) {
    case MENU_MORE_ENTRY_COMPRESS:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        char path[MAX_NAME_LENGTH];

        // On marked entry
        if (mark_list.length > 1 && fileListFindEntry(&mark_list, file_entry->name)) {
          int end_slash = removeEndSlash(file_list.path);

          char *p = strrchr(file_list.path, '/');
          if (!p)
            p = strrchr(file_list.path, ':');

          if (strlen(p + 1) > 0) {
            strcpy(path, p + 1);
          } else {
            strncpy(path, file_list.path, p - file_list.path);
            path[p - file_list.path] = '\0';
          }

          if (end_slash)
            addEndSlash(file_list.path);
        } else {
          char *p = strrchr(file_entry->name, '.');
          if (!p)
            p = strrchr(file_entry->name, '/');
          if (!p)
            p = file_entry->name + strlen(file_entry->name);

          strncpy(path, file_entry->name, p-file_entry->name);
          path[p - file_entry->name] = '\0';
        }

        // Append .zip extension
        strcat(path, ".zip");

        initImeDialog(language_container[ARCHIVE_NAME], path, MAX_NAME_LENGTH, SCE_IME_TYPE_BASIC_LATIN, 0, 0);
        setDialogStep(DIALOG_STEP_COMPRESS_NAME);
      }

      break;
    }

    case MENU_MORE_ENTRY_SPACE_USAGE:
      reportStartUsage(file_list.path);
      break;

    case MENU_MORE_ENTRY_SMART_COLLECTIONS:
      reportStartCollections();
      break;

    case MENU_MORE_ENTRY_WEB_TRANSFER:
      webshareStart();
      break;

    case MENU_MORE_ENTRY_TAI_EDITOR:
      taiEditorStart();
      break;

    case MENU_MORE_ENTRY_HISTORY:
      historyStartView();
      break;

    case MENU_MORE_ENTRY_HELP:
      helpStart();
      break;

    case MENU_MORE_ENTRY_SHARE_QR:
    {
      FileListEntry *fe = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (fe && !fe->is_folder) {
        char full[MAX_PATH_LENGTH];
        snprintf(full, sizeof(full), "%s%s", file_list.path, fe->name);
        webshareStartFile(full);
      }
      break;
    }

    case MENU_MORE_ENTRY_FIND_DUPLICATES:
      reportStartDuplicates(file_list.path);
      break;

    case MENU_MORE_ENTRY_EXTRACT_ALL:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        static ExtractArguments ex_args;
        memset(&ex_args, 0, sizeof(ex_args));
        snprintf(ex_args.src, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);
        snprintf(ex_args.name, MAX_NAME_LENGTH, "%s", file_entry->name);
        char *dot = strrchr(ex_args.name, '.');
        if (dot)
          *dot = '\0';
        snprintf(ex_args.dst, MAX_PATH_LENGTH, "%s%s", file_list.path, ex_args.name);

        if (checkFolderExist(ex_args.dst) || checkFileExist(ex_args.dst)) {
          initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_OK, language_container[TARGET_EXISTS]);
          setDialogStep(DIALOG_STEP_ERROR);
        } else {
          int qr = queueAddExtract(&ex_args, ex_args.name);
          if (qr < 0)
            errorDialog(qr);
        }
      }
      break;
    }

    case MENU_MORE_ENTRY_CREATE_BUBBLE:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        char dir[MAX_PATH_LENGTH];
        snprintf(dir, sizeof(dir), "%s%s", file_list.path, file_entry->name);
        removeEndSlash(dir);
        int res = createPspBubble(dir);
        if (res < 0) {
          errorDialog(res);
        } else {
          initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_OK, language_container[BUBBLE_CREATED]);
          setDialogStep(DIALOG_STEP_ERROR);
        }
      }
      break;
    }

    case MENU_MORE_ENTRY_TO_CSO:
    case MENU_MORE_ENTRY_FROM_CSO:
    case MENU_MORE_ENTRY_CHD_TO_BINCUE:
    case MENU_MORE_ENTRY_PACK_CHD:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        static CsoBatch cso_batch;
        memset(&cso_batch, 0, sizeof(cso_batch));
        int skipped_exists = 0;

        FileListEntry *it = file_entry;
        int count = 1;
        if (mark_list.length > 1 && fileListFindEntry(&mark_list, file_entry->name)) {
          it = mark_list.head;
          count = mark_list.length;
        }

        for (; count > 0 && it && cso_batch.count < CSO_MAX_JOBS; count--, it = it->next) {
          // Extension must fit the chosen operation
          const char *ext = strrchr(it->name, '.');
          if (it->is_folder || !ext)
            continue;
          int ok = 0;
          if (sel == MENU_MORE_ENTRY_TO_CSO) ok = !strcasecmp(ext, ".iso");
          else if (sel == MENU_MORE_ENTRY_FROM_CSO) ok = !strcasecmp(ext, ".cso");
          else if (sel == MENU_MORE_ENTRY_CHD_TO_BINCUE) ok = !strcasecmp(ext, ".chd");
          else ok = !strcasecmp(ext, ".cue") || !strcasecmp(ext, ".iso");
          if (!ok)
            continue;

          CsoArguments *ca = &cso_batch.jobs[cso_batch.count];
          ca->decompress = (sel == MENU_MORE_ENTRY_FROM_CSO);
          ca->chd = (sel == MENU_MORE_ENTRY_CHD_TO_BINCUE);
          ca->chd_pack = (sel == MENU_MORE_ENTRY_PACK_CHD);

          snprintf(ca->src, MAX_PATH_LENGTH, "%s%s", file_list.path, it->name);

          snprintf(ca->name, MAX_NAME_LENGTH, "%s", it->name);
          char *dot = strrchr(ca->name, '.');
          if (dot)
            *dot = '\0';
          strncat(ca->name, ca->chd_pack ? ".chd" : (ca->chd ? ".bin" : (ca->decompress ? ".iso" : ".cso")), MAX_NAME_LENGTH - strlen(ca->name) - 1);
          snprintf(ca->dst, MAX_PATH_LENGTH, "%s%s", file_list.path, ca->name);

          if (ca->chd) {
            snprintf(ca->cue, MAX_PATH_LENGTH, "%s", ca->dst);
            char *cdot = strrchr(ca->cue, '.');
            if (cdot)
              strcpy(cdot, ".cue");
          }

          if (checkFileExist(ca->dst) || (ca->chd && checkFileExist(ca->cue))) {
            skipped_exists++;
            continue;
          }

          cso_batch.count++;
        }

        if (cso_batch.count == 0) {
          if (skipped_exists) {
            initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_OK, language_container[TARGET_EXISTS]);
            setDialogStep(DIALOG_STEP_ERROR);
          }
        } else {
          char label[48];
          snprintf(label, sizeof(label), "%s%s", cso_batch.jobs[0].name, cso_batch.count > 1 ? " +" : "");
          if (cso_batch.count > 1) {
            char more[8];
            snprintf(more, sizeof(more), "%d", cso_batch.count - 1);
            strncat(label, more, sizeof(label) - strlen(label) - 1);
          }
          int qr = queueAddCso(&cso_batch, label);
          if (qr < 0)
            errorDialog(qr);
        }
      }

      break;
    }

    case MENU_MORE_ENTRY_INSTALL_ALL:
    {
      // Only allow install all if no dialog is currently active (user explicitly selected from context menu)
      if (getDialogStep() == DIALOG_STEP_NONE) {
        // Empty install list
        fileListEmpty(&install_list);

        FileListEntry *file_entry = file_list.head->next; // Ignore '..'

        int i;
        for (i = 0; i < file_list.length - 1; i++) {
          char path[MAX_PATH_LENGTH];
          snprintf(path, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);

          int type = getFileType(path);
          if (type == FILE_TYPE_VPK) {
            fileListAddEntry(&install_list, fileListCopyEntry(file_entry), SORT_NONE);
          }

          // Next
          file_entry = file_entry->next;
        }

        strcpy(install_list.path, file_list.path);

        initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, language_container[INSTALL_ALL_QUESTION]);
        setDialogStep(DIALOG_STEP_INSTALL_QUESTION);
      }

      break;
    }

    case MENU_MORE_ENTRY_INSTALL_FOLDER:
    {
      // Only allow install folder if no dialog is currently active (user explicitly selected from context menu)
      if (getDialogStep() == DIALOG_STEP_NONE) {
        FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
        if (file_entry) {
          snprintf(cur_file, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);
          initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, language_container[INSTALL_FOLDER_QUESTION]);
          setDialogStep(DIALOG_STEP_INSTALL_QUESTION);
        }
      }

      break;
    }

    case MENU_MORE_ENTRY_EXPORT_MEDIA:
    {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        char *message;

        // On marked entry
        if (mark_list.length > 1 && fileListFindEntry(&mark_list, file_entry->name)) {
          message = language_container[EXPORT_FILES_FOLDERS_QUESTION];
        } else {
          message = language_container[file_entry->is_folder ? EXPORT_FOLDER_QUESTION : EXPORT_FILE_QUESTION];
        }

        initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, message);
        setDialogStep(DIALOG_STEP_EXPORT_QUESTION);
      }

      break;
    }

    case MENU_MORE_ENTRY_CALCULATE_SHA1:
    {
      // Ensure user wants to actually take the hash
      initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, language_container[HASH_FILE_QUESTION]);
      setDialogStep(DIALOG_STEP_HASH_QUESTION);
      break;
    }
    
    case MENU_MORE_ENTRY_CALCULATE_MD5:
    {
      // Ensure user wants to actually take the hash
      initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, language_container[HASH_FILE_QUESTION]);
      setDialogStep(DIALOG_STEP_HASH_MD5_QUESTION);
      break;
    }
    
    case MENU_MORE_ENTRY_CALCULATE_SHA256:
    {
      // Ensure user wants to actually take the hash
      initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, language_container[HASH_FILE_QUESTION]);
      setDialogStep(DIALOG_STEP_HASH_SHA256_QUESTION);
      break;
    }
  }

  return CONTEXT_MENU_CLOSING;
}
static int contextMenuNewEnterCallback(int sel, void *context) {
  switch (sel) {
    case MENU_NEW_FILE: {
      char path[MAX_PATH_LENGTH];
      int count = 1;
      while (1) {
        if (count == 1) {
          snprintf(path, MAX_PATH_LENGTH, "%s%s", file_list.path,
                   language_container[NEW_FILE]);
        } else {
          snprintf(path, MAX_PATH_LENGTH, "%s%s (%d)", file_list.path,
                   language_container[NEW_FILE], count);
        }
        if (!checkFileExist(path))
          break;

        count++;
      }
      initImeDialog(language_container[NEW_FILE], path + strlen(file_list.path),
                    MAX_NAME_LENGTH, SCE_IME_TYPE_DEFAULT, 0, 0);
      setDialogStep(DIALOG_STEP_NEW_FILE);
      break;
    };
    case MENU_NEW_FOLDER: {
      // Find a new folder name
      char path[MAX_PATH_LENGTH];

      int count = 1;
      while (1) {
        if (count == 1) {
          snprintf(path, MAX_PATH_LENGTH, "%s%s", file_list.path,
                   language_container[NEW_FOLDER]);
        } else {
          snprintf(path, MAX_PATH_LENGTH, "%s%s (%d)", file_list.path,
                   language_container[NEW_FOLDER], count);
        }

        if (!checkFolderExist(path))
          break;

        count++;
      }

      initImeDialog(language_container[NEW_FOLDER], path + strlen(file_list.path),
                    MAX_NAME_LENGTH, SCE_IME_TYPE_DEFAULT, 0, 0);
      setDialogStep(DIALOG_STEP_NEW_FOLDER);
      break;
    };
    case MENU_NEW_BOOKMARK: {
      FileListEntry *file_entry = fileListGetNthEntry(&file_list, base_pos + rel_pos);
      if (file_entry) {
        snprintf(cur_file, MAX_PATH_LENGTH, "%s%s", file_list.path, file_entry->name);
        char target[MAX_PATH_LENGTH];
        char name[MAX_PATH_LENGTH];
        strncpy(name, file_entry->name, MAX_PATH_LENGTH-1);
        name[MAX_PATH_LENGTH-1] = '\0';
        removeEndSlash(name);
        snprintf(target, MAX_PATH_LENGTH, "%s%s."SYMLINK_EXT, VITASHELL_BOOKMARKS_PATH, name);
        int res;
        if ((res = createSymLink(target, cur_file)) < 0) {
          errorDialog(res);
        } else {
          infoDialog(language_container[BOOKMARK_CREATED]);
        }
      } else {
        errorDialog(-2);
      }
      break;
    }
  }
  // Refresh list
  refreshFileList();

  return CONTEXT_MENU_CLOSING;
}
