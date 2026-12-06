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

static uint64_t batch_base = 0;
static uint64_t batch_total = 1;

static int csoProgress(uint64_t done, uint64_t total, void *user) {
  SetProgress(batch_base + done, batch_total);
  return cancelHandler();
}

static int chdProgress(uint64_t done, uint64_t total, void *user) {
  SetProgress(batch_base + done * 2352, batch_total);
  return cancelHandler();
}

// Progress units and free space needed for one job; returns <0 on error
static int jobSize(const CsoArguments *a, uint64_t *units, uint64_t *needed) {
  if (a->chd_pack) {
    int64_t raw = chdWriteSize(a->src);
    if (raw <= 0)
      return CHDW_ERR_CUE;
    *units = (uint64_t)raw;
    *needed = (uint64_t)raw / 10 * 9;
    return 1;
  }

  if (a->chd) {
    int64_t frames = chdCdFrames(a->src);
    if (frames <= 0)
      return CHDCONV_ERR_FORMAT;
    *units = (uint64_t)frames * 2352;
    *needed = *units;
    return 1;
  }

  SceUID fd = sceIoOpen(a->src, SCE_O_RDONLY, 0);
  if (fd < 0)
    return fd;

  uint64_t size;
  if (a->decompress) {
    uint8_t header[24];
    int r = sceIoRead(fd, header, sizeof(header));
    if (r != sizeof(header) || memcmp(header, "CISO", 4) != 0) {
      sceIoClose(fd);
      return -3;
    }
    size = (uint64_t)(header[8] | (header[9] << 8) | (header[10] << 16) | ((uint32_t)header[11] << 24)) |
           ((uint64_t)(header[12] | (header[13] << 8) | (header[14] << 16) | ((uint32_t)header[15] << 24)) << 32);
  } else {
    size = (uint64_t)sceIoLseek(fd, 0, SCE_SEEK_END);
  }
  sceIoClose(fd);

  *units = size;
  *needed = a->decompress ? size : size / 10 * 9;
  return 1;
}

static int runJob(const CsoArguments *a) {
  if (a->chd_pack)
    return chdWrite(a->src, a->dst, getCompressionLevel(), csoProgress, NULL);
  if (a->chd)
    return chdToBinCue(a->src, a->dst, a->cue, a->name, chdProgress, NULL);
  if (a->decompress)
    return csoDecompress(a->src, a->dst, csoProgress, NULL);
  return csoCompress(a->src, a->dst, getCompressionLevel(), csoProgress, NULL);
}

int cso_thread(SceSize args_size, CsoBatch *batch) {
  SceUID thid = -1;
  uint64_t units[CSO_MAX_JOBS];

  powerLock();

  sceMsgDialogProgressBarSetValue(SCE_MSG_DIALOG_PROGRESSBAR_TARGET_BAR_DEFAULT, 0);
  sceKernelDelayThread(DIALOG_WAIT);

  uint64_t total = 0, needed_total = 0;
  int i;
  for (i = 0; i < batch->count; i++) {
    uint64_t needed = 0;
    int r = jobSize(&batch->jobs[i], &units[i], &needed);
    if (r < 0) {
      closeWaitDialog();
      setDialogStep(DIALOG_STEP_CANCELED);
      errorDialog(r);
      goto EXIT;
    }
    total += units[i];
    needed_total += needed;
  }

  if (checkMemoryCardFreeSpace(batch->jobs[0].dst, needed_total))
    goto EXIT;

  batch_base = 0;
  batch_total = total ? total : 1;
  thid = createStartUpdateThread(batch_total, 1);

  for (i = 0; i < batch->count; i++) {
    int res = runJob(&batch->jobs[i]);
    if (res <= 0) {
      closeWaitDialog();
      setDialogStep(DIALOG_STEP_CANCELED);
      errorDialog(res);
      goto EXIT;
    }
    batch_base += units[i];
  }

  sceMsgDialogProgressBarSetValue(SCE_MSG_DIALOG_PROGRESSBAR_TARGET_BAR_DEFAULT, 100);
  sceKernelDelayThread(COUNTUP_WAIT);
  sceMsgDialogClose();

  setCompressName(batch->jobs[batch->count - 1].name);
  setDialogStep(DIALOG_STEP_COMPRESSED);

EXIT:
  if (thid >= 0)
    sceKernelWaitThreadEnd(thid, NULL, NULL);

  powerUnlock();

  return sceKernelExitDeleteThread(0);
}
