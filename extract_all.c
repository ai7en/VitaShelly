/*
  VitaShelly
  Extract a whole archive in a background thread without building the file tree first.
  Needed for huge (solid) RAR/7z where listing alone means decompressing everything.
  GPLv3, see LICENSE.
*/

#include "main.h"
#include "io_process.h"
#include "extract_all.h"
#include "archive.h"
#include "file.h"
#include "utils.h"

#include <archive.h>
#include <archive_entry.h>

struct archive *open_archive(const char *filename);
void setCompressName(const char *name);

static void makeDirs(const char *path) {
  char tmp[MAX_PATH_LENGTH];
  snprintf(tmp, sizeof(tmp), "%s", path);
  char *p = strchr(tmp, ':');
  p = p ? p + 1 : tmp;
  for (; *p; p++) {
    if (*p == '/') {
      *p = '\0';
      sceIoMkdir(tmp, 0777);
      *p = '/';
    }
  }
  sceIoMkdir(tmp, 0777);
}

// Returns 0 if the entry name is unsafe (absolute or contains ..)
static int safeName(const char *name) {
  if (!name || !*name || name[0] == '/' || strchr(name, ':'))
    return 0;
  const char *p = name;
  while (*p) {
    const char *q = strchr(p, '/');
    size_t len = q ? (size_t)(q - p) : strlen(p);
    if (len == 2 && p[0] == '.' && p[1] == '.')
      return 0;
    if (!q)
      break;
    p = q + 1;
  }
  return 1;
}

static int extractAll(ExtractArguments *args, uint64_t total) {
  archiveClearPassword();

  struct archive *a = open_archive(args->src);
  if (!a)
    return ERR_ARCHIVE_READ;

  makeDirs(args->dst);

  void *buf = memalign(4096, TRANSFER_SIZE);
  if (!buf) {
    archive_read_free(a);
    return VITASHELL_ERROR_NO_MEMORY;
  }

  int ret = 1;

  while (1) {
    struct archive_entry *e;
    int r = archive_read_next_header(a, &e);
    if (r == ARCHIVE_EOF)
      break;
    if (r < ARCHIVE_OK && r != ARCHIVE_WARN) {
      ret = ERR_ARCHIVE_READ;
      break;
    }

    if (archive_entry_is_encrypted(e)) {
      ret = ERR_ARCHIVE_ENCRYPTED;
      break;
    }

    const char *name = archive_entry_pathname(e);
    if (!safeName(name))
      continue;

    char path[MAX_PATH_LENGTH];
    snprintf(path, sizeof(path), "%s/%s", args->dst, name);

    if (archive_entry_filetype(e) == AE_IFDIR) {
      removeEndSlash(path);
      makeDirs(path);
      continue;
    }

    if (archive_entry_filetype(e) != AE_IFREG)
      continue; // symlinks, devices

    char *slash = strrchr(path, '/');
    if (slash) {
      *slash = '\0';
      makeDirs(path);
      *slash = '/';
    }

    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd < 0) {
      ret = fd;
      break;
    }

    while (1) {
      ssize_t n = archive_read_data(a, buf, TRANSFER_SIZE);
      if (n == 0)
        break;
      if (n < 0) {
        ret = ERR_ARCHIVE_READ;
        break;
      }

      char *p = buf;
      ssize_t left = n;
      while (left > 0) {
        int w = sceIoWrite(fd, p, left);
        if (w <= 0) {
          ret = (w < 0) ? w : -1;
          break;
        }
        p += w;
        left -= w;
      }
      if (ret <= 0)
        break;

      int64_t used = archive_filter_bytes(a, -1);
      if (used < 0)
        used = 0;
      SetProgress((uint64_t)used > total ? total : (uint64_t)used, total);

      if (cancelHandler()) {
        ret = 0;
        break;
      }
    }

    sceIoClose(fd);
    if (ret <= 0)
      break;
  }

  free(buf);
  archive_read_free(a);
  return ret;
}

int extract_all_thread(SceSize args_size, ExtractArguments *args) {
  SceUID thid = -1;

  powerLock();

  sceMsgDialogProgressBarSetValue(SCE_MSG_DIALOG_PROGRESSBAR_TARGET_BAR_DEFAULT, 0);
  sceKernelDelayThread(DIALOG_WAIT);

  SceIoStat st;
  memset(&st, 0, sizeof(st));
  sceIoGetstat(args->src, &st);
  uint64_t total = st.st_size ? (uint64_t)st.st_size : 1;

  // Compressed size is a lower bound of what will be written
  if (checkMemoryCardFreeSpace(args->dst, total))
    goto EXIT;

  thid = createStartUpdateThread(total, 1);

  int res = extractAll(args, total);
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
