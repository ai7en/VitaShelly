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

#include <curl/curl.h>

#include "main.h"
#include "io_process.h"
#include "network_update.h"
#include "logger.h"
#include "network_download.h"
#include "package_installer.h"
#include "archive.h"
#include "file.h"
#include "message_dialog.h"
#include "language.h"
#include "utils.h"

// Built by GitHub Actions and published on the dist branch of this repository
#define BASE_ADDRESS "https://raw.githubusercontent.com/ai7en/VitaShelly/dist"
#define VERSION_URL "/version.bin"
#define VITASHELL_UPDATE_FILE "ux0:VitaShelly/internal/VitaShell.vpk"
#define VITASHELL_VERSION_FILE "ux0:VitaShelly/internal/version.bin"

extern unsigned char _binary_resources_updater_eboot_bin_start;
extern unsigned char _binary_resources_updater_eboot_bin_size;
extern unsigned char _binary_resources_updater_param_bin_start;
extern unsigned char _binary_resources_updater_param_bin_size;

// Thread to auto-close the "no updates" message
static int autoCloseNoUpdateThread(SceSize args, void *argp) {
  sceKernelDelayThread(2500 * 1000L); // Wait 2.5 seconds
  if (getDialogStep() == DIALOG_STEP_UPDATE_NONE_AVAILABLE) { // Still showing our message
    // Close the no updates message and reset dialog step
    closeWaitDialog();
    setDialogStep(DIALOG_STEP_NONE);
  }
  return sceKernelExitDeleteThread(0);
}

int network_update_thread(SceSize args, void *argp) {
  int64_t size = -1;
  long code = 0;
  int manual = (args >= sizeof(int) && argp && *(int *)argp);
  char diag[160];
  diag[0] = '\0';
  download_last_curl_error = 0;
  // Prepare the update check URL
  int info_res = getDownloadFileInfo(BASE_ADDRESS VERSION_URL, &size, NULL, &code);
  vsLog("update check: info_res=%d size=%lld http=%ld curl=%d", info_res, (long long)size, code, download_last_curl_error);
  if (!(info_res >= 0 && size == sizeof(uint32_t))) {
    snprintf(diag, sizeof(diag), "Update check failed: %s (curl %d, HTTP %ld, size %lld)",
             download_last_curl_error ? curl_easy_strerror((CURLcode)download_last_curl_error) : "unexpected reply",
             download_last_curl_error, code, (long long)size);
  }

  if (info_res >= 0 && size == sizeof(uint32_t)) {
    uint64_t value = 0;
  
    FileProcessParam param;
    param.value = &value;
    param.max = size;
    param.SetProgress = NULL;
    param.cancelHandler = NULL;

    int res = downloadFile(BASE_ADDRESS VERSION_URL, VITASHELL_VERSION_FILE, &param);
    if (res <= 0)
      goto EXIT;

    // Read version
    uint32_t version = 0;
    ReadFile(VITASHELL_VERSION_FILE, &version, sizeof(uint32_t));
    vsLog("update check: remote 0x%08X, local 0x%08X", version, (unsigned)VITASHELL_VERSION);
    sceIoRemove(VITASHELL_VERSION_FILE);

    // Only show update question if no dialog is running
    if (getDialogStep() == DIALOG_STEP_NONE) {
      // New update available
      if (version > VITASHELL_VERSION) {
        int major = (version >> 0x18) & 0xFF;
        int minor = (version >> 0x10) & 0xFF;

        char version_string[8];
        sprintf(version_string, "%d.%02d", major, minor);
        if (version_string[3] == '0')
          version_string[3] = '\0';

        // Update question
        initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, language_container[UPDATE_QUESTION], version_string);
        setDialogStep(DIALOG_STEP_UPDATE_QUESTION);

        // Wait for response
        while (getDialogStep() == DIALOG_STEP_UPDATE_QUESTION) {
          sceKernelDelayThread(10 * 1000);
        }

        // No
        if (getDialogStep() == DIALOG_STEP_NONE) {
          goto EXIT;
        }

        // Yes
        return downloadFileProcess(BASE_ADDRESS "/VitaShelly.vpk", VITASHELL_UPDATE_FILE, DIALOG_STEP_DOWNLOADED);
      }
    }
  }

EXIT:
  // If no update dialog was shown and we're coming from manual check,
  // show "no updates available" message
  if (getDialogStep() == DIALOG_STEP_NONE && diag[0] && manual) {
    initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_OK, "%s", diag);
    setDialogStep(DIALOG_STEP_UPDATE_NONE_AVAILABLE);
  } else if (getDialogStep() == DIALOG_STEP_NONE) {
    initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_OK, language_container[NO_UPDATES_AVAILABLE]);
    setDialogStep(DIALOG_STEP_UPDATE_NONE_AVAILABLE);

    // Auto-close after 2.5 seconds in background (not for error details)
    SceUID closeThid = sceKernelCreateThread("auto_close_no_update",
                                            (SceKernelThreadEntry)autoCloseNoUpdateThread,
                                            0x10000100, 0x10000, 0, 0, NULL);
    if (closeThid >= 0) {
      sceKernelStartThread(closeThid, 0, NULL);
    }
  }

  return sceKernelExitDeleteThread(0);
}

int installUpdater() {
  // Recursively clean up pkg directory
  removePath(PACKAGE_DIR, NULL);
  sceIoMkdir(PACKAGE_DIR, 0777);

  // Make dir
  sceIoMkdir("ux0:data/pkg/sce_sys", 0777);

  // Write VitaShell updater files
  WriteFile("ux0:data/pkg/eboot.bin", (void *)&_binary_resources_updater_eboot_bin_start, (int)&_binary_resources_updater_eboot_bin_size);
  WriteFile("ux0:data/pkg/sce_sys/param.sfo", (void *)&_binary_resources_updater_param_bin_start, (int)&_binary_resources_updater_param_bin_size);

  // Make head.bin
  makeHeadBin();

  // Promote app
  return promoteApp(PACKAGE_DIR);
}

// Installs the package that was just extracted to PACKAGE_DIR over the running VitaShelly:
// the running app cannot be replaced directly (error 0x80101114), so the separate updater app does it.
int installSelfViaUpdater() {
  const char *stash = "ux0:data/pkg_self";
  vsLog("self-install via updater: begin");

  removePath(stash, NULL);
  int res = sceIoRename(PACKAGE_DIR, stash);
  if (res < 0)
    return res;

  res = installUpdater(); // also cleans PACKAGE_DIR
  removePath(PACKAGE_DIR, NULL);

  int res2 = sceIoRename(stash, PACKAGE_DIR);
  if (res < 0)
    return res;
  if (res2 < 0)
    return res2;

  res = makeHeadBin();
  if (res < 0)
    return res;

  vsLog("self-install via updater: launching updater");
  // The updater promotes PACKAGE_DIR and starts VitaShelly again
  launchAppByUriExit("VSHLYUPDT");
  return 0;
}

int update_extract_thread(SceSize args, void *argp) {
  SceUID thid = -1;

  // Lock power timers
  powerLock();

  // Set progress to 0%
  sceMsgDialogProgressBarSetValue(SCE_MSG_DIALOG_PROGRESSBAR_TARGET_BAR_DEFAULT, 0);
  sceKernelDelayThread(DIALOG_WAIT); // Needed to see the percentage

  // Install updater
  int res = installUpdater();
  if (res < 0) {
    closeWaitDialog();
    setDialogStep(DIALOG_STEP_CANCELED);
    errorDialog(res);
    goto EXIT;
  }

  // Recursively clean up pkg directory
  removePath(PACKAGE_DIR, NULL);
  sceIoMkdir(PACKAGE_DIR, 0777);

  // Open archive
  archiveClearPassword();
  res = archiveOpen(VITASHELL_UPDATE_FILE);
  if (res < 0) {
    closeWaitDialog();
    errorDialog(res);
    goto EXIT;
  }

  // Src path
  char *src_path = VITASHELL_UPDATE_FILE "/";

  // Get archive path info
  uint64_t size = 0;
  uint32_t folders = 0, files = 0;
  getArchivePathInfo(src_path, &size, &folders, &files, NULL);

  // Update thread
  thid = createStartUpdateThread(size + folders * DIRECTORY_SIZE, 1);

  // Extract process
  uint64_t value = 0;

  FileProcessParam param;
  param.value = &value;
  param.max = size + folders * DIRECTORY_SIZE;
  param.SetProgress = SetProgress;
  param.cancelHandler = cancelHandler;

  res = extractArchivePath(src_path, PACKAGE_DIR "/", &param);
  if (res <= 0) {
    closeWaitDialog();
    setDialogStep(DIALOG_STEP_CANCELED);
    errorDialog(res);
    goto EXIT;
  }

  // Remove update file
  sceIoRemove(VITASHELL_UPDATE_FILE);

  // Make head.bin
  res = makeHeadBin();
  if (res < 0) {
    closeWaitDialog();
    errorDialog(res);
    goto EXIT;
  }

  // Set progress to 100%
  sceMsgDialogProgressBarSetValue(SCE_MSG_DIALOG_PROGRESSBAR_TARGET_BAR_DEFAULT, 100);
  sceKernelDelayThread(COUNTUP_WAIT);

  // Close
  sceMsgDialogClose();

  setDialogStep(DIALOG_STEP_EXTRACTED);

EXIT:
  if (thid >= 0)
    sceKernelWaitThreadEnd(thid, NULL, NULL);

  // Unlock power timers
  powerUnlock();

  return sceKernelExitDeleteThread(0);
}
