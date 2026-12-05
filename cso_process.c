/*
  VitaShelly
  Background thread for ISO <-> CSO conversion with progress dialog.
  GPLv3, see LICENSE.
*/

#include "main.h"
#include "io_process.h"
#include "cso_process.h"
#include "cso.h"
#include "chd_convert.h"
#include "chd_write.h"
#include "file.h"
#include "utils.h"
#include "settings.h"

static int csoProgress(uint64_t done, uint64_t total, void *user) {
  SetProgress(done, total);
  return cancelHandler();
}

static int chdProgress(uint64_t done, uint64_t total, void *user) {
  SetProgress(done * 2352, total * 2352);
  return cancelHandler();
}

int cso_thread(SceSize args_size, CsoArguments *args) {
  SceUID thid = -1;

  powerLock();

  sceMsgDialogProgressBarSetValue(SCE_MSG_DIALOG_PROGRESSBAR_TARGET_BAR_DEFAULT, 0);
  sceKernelDelayThread(DIALOG_WAIT);

  // Size used for progress and free space check
  uint64_t size = 0;

  if (args->chd_pack) {
    int64_t raw = chdWriteSize(args->src);
    if (raw <= 0) {
      closeWaitDialog();
      setDialogStep(DIALOG_STEP_CANCELED);
      errorDialog(CHDW_ERR_CUE);
      goto EXIT;
    }

    if (checkMemoryCardFreeSpace(args->dst, (uint64_t)raw / 10 * 9))
      goto EXIT;

    thid = createStartUpdateThread((uint64_t)raw, 1);

    int pres = chdWrite(args->src, args->dst, getCompressionLevel(), csoProgress, NULL);
    if (pres <= 0) {
      closeWaitDialog();
      setDialogStep(DIALOG_STEP_CANCELED);
      errorDialog(pres);
      goto EXIT;
    }

    sceMsgDialogProgressBarSetValue(SCE_MSG_DIALOG_PROGRESSBAR_TARGET_BAR_DEFAULT, 100);
    sceKernelDelayThread(COUNTUP_WAIT);
    sceMsgDialogClose();

    setCompressName(args->name);
    setDialogStep(DIALOG_STEP_COMPRESSED);
    goto EXIT;
  }

  if (args->chd) {
    int64_t frames = chdCdFrames(args->src);
    if (frames <= 0) {
      closeWaitDialog();
      setDialogStep(DIALOG_STEP_CANCELED);
      errorDialog(CHDCONV_ERR_FORMAT);
      goto EXIT;
    }

    // Progress is counted in frames
    if (checkMemoryCardFreeSpace(args->dst, (uint64_t)frames * 2352))
      goto EXIT;

    thid = createStartUpdateThread((uint64_t)frames * 2352, 1);

    int cres = chdToBinCue(args->src, args->dst, args->cue, args->name, chdProgress, NULL);
    if (cres <= 0) {
      closeWaitDialog();
      setDialogStep(DIALOG_STEP_CANCELED);
      errorDialog(cres);
      goto EXIT;
    }

    sceMsgDialogProgressBarSetValue(SCE_MSG_DIALOG_PROGRESSBAR_TARGET_BAR_DEFAULT, 100);
    sceKernelDelayThread(COUNTUP_WAIT);
    sceMsgDialogClose();

    setCompressName(args->name);
    setDialogStep(DIALOG_STEP_COMPRESSED);
    goto EXIT;
  }

  SceUID fd = sceIoOpen(args->src, SCE_O_RDONLY, 0);
  if (fd < 0) {
    closeWaitDialog();
    setDialogStep(DIALOG_STEP_CANCELED);
    errorDialog(fd);
    goto EXIT;
  }

  if (args->decompress) {
    uint8_t header[24];
    int r = sceIoRead(fd, header, sizeof(header));
    if (r != sizeof(header) || memcmp(header, "CISO", 4) != 0) {
      sceIoClose(fd);
      closeWaitDialog();
      setDialogStep(DIALOG_STEP_CANCELED);
      errorDialog(-3);
      goto EXIT;
    }
    size = (uint64_t)(header[8] | (header[9] << 8) | (header[10] << 16) | ((uint32_t)header[11] << 24)) |
           ((uint64_t)(header[12] | (header[13] << 8) | (header[14] << 16) | ((uint32_t)header[15] << 24)) << 32);
  } else {
    size = (uint64_t)sceIoLseek(fd, 0, SCE_SEEK_END);
  }
  sceIoClose(fd);

  uint64_t needed = args->decompress ? size : size / 10 * 9;
  if (checkMemoryCardFreeSpace(args->dst, needed))
    goto EXIT;

  thid = createStartUpdateThread(size, 1);

  int res;
  if (args->decompress)
    res = csoDecompress(args->src, args->dst, csoProgress, NULL);
  else
    res = csoCompress(args->src, args->dst, getCompressionLevel(), csoProgress, NULL);

  if (res <= 0) {
    closeWaitDialog();
    setDialogStep(DIALOG_STEP_CANCELED);
    errorDialog(res);
    goto EXIT;
  }

  sceMsgDialogProgressBarSetValue(SCE_MSG_DIALOG_PROGRESSBAR_TARGET_BAR_DEFAULT, 100);
  sceKernelDelayThread(COUNTUP_WAIT);

  sceMsgDialogClose();

  setCompressName(args->name);
  setDialogStep(DIALOG_STEP_COMPRESSED);

EXIT:
  if (thid >= 0)
    sceKernelWaitThreadEnd(thid, NULL, NULL);

  powerUnlock();

  return sceKernelExitDeleteThread(0);
}
