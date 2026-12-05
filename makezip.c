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
#include "io_process.h"
#include "makezip.h"
#include "file.h"
#include "utils.h"

#include "minizip/zip.h"

#include <archive.h>
#include <archive_entry.h>
#include <strings.h>

static void convertToZipTime(SceDateTime *time, tm_zip *tmzip) {
  SceDateTime time_local;
  convertUtcToLocalTime(&time_local, time);

  tmzip->tm_sec  = time_local.second;
  tmzip->tm_min  = time_local.minute;
  tmzip->tm_hour = time_local.hour;
  tmzip->tm_mday = time_local.day;
  tmzip->tm_mon  = time_local.month;
  tmzip->tm_year = time_local.year;
}

static int zipAddFile(zipFile zf, const char *path, int filename_start, int level, FileProcessParam *param) {
  int res;

  // Get file stat
  SceIoStat stat;
  memset(&stat, 0, sizeof(SceIoStat));
  res = sceIoGetstat(path, &stat);
  if (res < 0)
    return res;

  // Get file local time
  zip_fileinfo zi;
  memset(&zi, 0, sizeof(zip_fileinfo));
  convertToZipTime(&stat.st_mtime, &zi.tmz_date);

  // Large file?
  int use_zip64 = (stat.st_size >= 0xFFFFFFFF);

  // Open new file in zip
  char filename[MAX_PATH_LENGTH];
  strcpy(filename, path+filename_start);

  res = zipOpenNewFileInZip3_64(zf, filename, &zi,
                                NULL, 0, NULL, 0, NULL,
                                (level != 0) ? Z_DEFLATED : 0,
                                level, 0,
                                -MAX_WBITS, DEF_MEM_LEVEL, Z_DEFAULT_STRATEGY,
                                NULL, 0, use_zip64);

  if (res < 0)
    return res;

  // Open file to add
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0) {
    zipCloseFileInZip(zf);
    return fd;
  }

  // Add file to zip
  void *buf = memalign(4096, TRANSFER_SIZE);

  uint64_t seek = 0;

  while (1) {
    int read = sceIoRead(fd, buf, TRANSFER_SIZE);

    if (read < 0) {
      free(buf);

      sceIoClose(fd);
      zipCloseFileInZip(zf);

      return read;
    }

    if (read == 0)
      break;

    int written = zipWriteInFileInZip(zf, buf, read);
    if (written < 0) {
      free(buf);

      sceIoClose(fd);
      zipCloseFileInZip(zf);

      return written;
    }

    seek += written;

    if (param) {
      if (param->value)
        (*param->value) += read;

      if (param->SetProgress)
        param->SetProgress(param->value ? *param->value : 0, param->max);

      if (param->cancelHandler && param->cancelHandler()) {
        free(buf);

        sceIoClose(fd);
        zipCloseFileInZip(zf);

        return 0;
      }
    }
  }

  free(buf);

  sceIoClose(fd);
  zipCloseFileInZip(zf);

  return 1;
}

static int zipAddFolder(zipFile zf, const char *path, int filename_start, int level, FileProcessParam *param) {
  int res;

  // Get file stat
  SceIoStat stat;
  memset(&stat, 0, sizeof(SceIoStat));
  res = sceIoGetstat(path, &stat);
  if (res < 0)
    return res;

  // Get file local time
  zip_fileinfo zi;
  memset(&zi, 0, sizeof(zip_fileinfo));
  convertToZipTime(&stat.st_mtime, &zi.tmz_date);

  // Open new file in zip
  char filename[MAX_PATH_LENGTH];
  strcpy(filename, path+filename_start);
  addEndSlash(filename);

  res = zipOpenNewFileInZip3_64(zf, filename, &zi,
                                NULL, 0, NULL, 0, NULL,
                                (level != 0) ? Z_DEFLATED : 0,
                                level, 0,
                                -MAX_WBITS, DEF_MEM_LEVEL, Z_DEFAULT_STRATEGY,
                                NULL, 0, 0);

  if (res < 0)
    return res;

  if (param) {
    if (param->value)
      (*param->value)++;

    if (param->SetProgress)
      param->SetProgress(param->value ? *param->value : 0, param->max);

    if (param->cancelHandler && param->cancelHandler()) {
      zipCloseFileInZip(zf);
      return 0;
    }
  }

  zipCloseFileInZip(zf);

  return 1;
}

static int zipAddPath(zipFile zf, const char *path, int filename_start, int level, FileProcessParam *param) {
  SceUID dfd = sceIoDopen(path);
  if (dfd >= 0) {
    int ret = zipAddFolder(zf, path, filename_start, level, param);
    if (ret <= 0)
      return ret;

    int res = 0;

    do {
      SceIoDirent dir;
      memset(&dir, 0, sizeof(SceIoDirent));

      res = sceIoDread(dfd, &dir);
      if (res > 0) {
        char *new_path = malloc(strlen(path) + strlen(dir.d_name) + 2);
        snprintf(new_path, MAX_PATH_LENGTH, "%s%s%s", path, hasEndSlash(path) ? "" : "/", dir.d_name);

        int ret = 0;

        if (SCE_S_ISDIR(dir.d_stat.st_mode)) {
          ret = zipAddPath(zf, new_path, filename_start, level, param);
        } else {
          ret = zipAddFile(zf, new_path, filename_start, level, param);
        }

        free(new_path);

        // Some folders are protected and return 0x80010001. Bypass them
        if (ret <= 0 && ret != 0x80010001) {
          sceIoDclose(dfd);
          return ret;
        }
      }
    } while (res > 0);

    sceIoDclose(dfd);
  } else {
    return zipAddFile(zf, path, filename_start, level, param);
  }

  return 1;
}

/* ---- 7z writing through libarchive ---- */

static struct archive *sz_archive = NULL;
static SceUID sz_fd = -1;

static int sz_open_cb(struct archive *a, void *d) { return ARCHIVE_OK; }

static ssize_t sz_write_cb(struct archive *a, void *d, const void *buf, size_t len) {
  const char *p = buf;
  size_t done = 0;
  while (done < len) {
    int w = sceIoWrite(sz_fd, p + done, len - done);
    if (w <= 0)
      return -1;
    done += w;
  }
  return done;
}

static int sz_close_cb(struct archive *a, void *d) {
  if (sz_fd >= 0)
    sceIoClose(sz_fd);
  sz_fd = -1;
  return ARCHIVE_OK;
}

static int sevenZipBegin(const char *file, int level) {
  sceIoMkdir("ux0:data/VitaShelly_tmp", 0777);
  setenv("TMPDIR", "ux0:data/VitaShelly_tmp", 1);

  sz_fd = sceIoOpen(file, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (sz_fd < 0)
    return sz_fd;

  sz_archive = archive_write_new();
  if (!sz_archive || archive_write_set_format_7zip(sz_archive) != ARCHIVE_OK) {
    sz_close_cb(NULL, NULL);
    return VITASHELL_ERROR_NO_MEMORY;
  }

  if (level <= 0) {
    archive_write_set_options(sz_archive, "7zip:compression=copy");
  } else {
    char opt[64];
    if (level > 6)
      level = 6; // LZMA presets above 6 need too much RAM on Vita
    snprintf(opt, sizeof(opt), "7zip:compression=lzma2,7zip:compression-level=%d", level);
    if (archive_write_set_options(sz_archive, opt) != ARCHIVE_OK) {
      snprintf(opt, sizeof(opt), "7zip:compression=deflate,7zip:compression-level=%d", level);
      archive_write_set_options(sz_archive, opt);
    }
  }

  if (archive_write_open(sz_archive, NULL, sz_open_cb, sz_write_cb, sz_close_cb) != ARCHIVE_OK) {
    archive_write_free(sz_archive);
    sz_archive = NULL;
    sz_close_cb(NULL, NULL);
    return VITASHELL_ERROR_NO_MEMORY;
  }

  return 1;
}

int sevenZipFinish(void) {
  int ret = 1;
  if (sz_archive) {
    if (archive_write_close(sz_archive) != ARCHIVE_OK)
      ret = -1;
    archive_write_free(sz_archive);
    sz_archive = NULL;
  }
  sz_close_cb(NULL, NULL);
  return ret;
}

static int sevenZipAddPath(const char *path, int filename_start, FileProcessParam *param) {
  SceIoStat stat;
  memset(&stat, 0, sizeof(stat));
  int res = sceIoGetstat(path, &stat);
  if (res < 0)
    return res;

  int is_dir = SCE_S_ISDIR(stat.st_mode);

  struct archive_entry *e = archive_entry_new();
  char name[MAX_PATH_LENGTH];
  strcpy(name, path + filename_start);
  if (is_dir)
    removeEndSlash(name);
  archive_entry_set_pathname(e, name);

  SceDateTime lt;
  convertUtcToLocalTime(&lt, &stat.st_mtime);
  struct tm tmv;
  memset(&tmv, 0, sizeof(tmv));
  tmv.tm_year = lt.year - 1900; tmv.tm_mon = lt.month - 1; tmv.tm_mday = lt.day;
  tmv.tm_hour = lt.hour; tmv.tm_min = lt.minute; tmv.tm_sec = lt.second;
  archive_entry_set_mtime(e, mktime(&tmv), 0);

  archive_entry_set_perm(e, is_dir ? 0755 : 0644);
  archive_entry_set_filetype(e, is_dir ? AE_IFDIR : AE_IFREG);
  if (!is_dir)
    archive_entry_set_size(e, stat.st_size);

  if (archive_write_header(sz_archive, e) != ARCHIVE_OK) {
    archive_entry_free(e);
    return -1;
  }
  archive_entry_free(e);

  if (is_dir) {
    if (param) {
      if (param->value) (*param->value)++;
      if (param->SetProgress) param->SetProgress(param->value ? *param->value : 0, param->max);
      if (param->cancelHandler && param->cancelHandler()) return 0;
    }

    SceUID dfd = sceIoDopen(path);
    if (dfd < 0)
      return dfd;

    int r;
    do {
      SceIoDirent dir;
      memset(&dir, 0, sizeof(dir));
      r = sceIoDread(dfd, &dir);
      if (r > 0) {
        char *np = malloc(strlen(path) + strlen(dir.d_name) + 2);
        snprintf(np, MAX_PATH_LENGTH, "%s%s%s", path, hasEndSlash(path) ? "" : "/", dir.d_name);
        int ret = sevenZipAddPath(np, filename_start, param);
        free(np);
        if (ret <= 0 && ret != 0x80010001) {
          sceIoDclose(dfd);
          return ret;
        }
      }
    } while (r > 0);
    sceIoDclose(dfd);
    return 1;
  }

  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return fd;

  void *buf = memalign(4096, TRANSFER_SIZE);
  int ret = 1;
  while (1) {
    int rd = sceIoRead(fd, buf, TRANSFER_SIZE);
    if (rd < 0) { ret = rd; break; }
    if (rd == 0) break;
    if (archive_write_data(sz_archive, buf, rd) < 0) { ret = -1; break; }
    if (param) {
      if (param->value) (*param->value) += rd;
      if (param->SetProgress) param->SetProgress(param->value ? *param->value : 0, param->max);
      if (param->cancelHandler && param->cancelHandler()) { ret = 0; break; }
    }
  }
  free(buf);
  sceIoClose(fd);
  return ret;
}

static int hasSevenZipExt(const char *f) {
  const char *d = strrchr(f, '.');
  return d && strcasecmp(d, ".7z") == 0;
}

int makeZip(const char *zip_file, const char *src_path, int filename_start, int level, int append, FileProcessParam *param) {
  if (hasSevenZipExt(zip_file)) {
    // 7z cannot be appended to: all marked items share one open writer
    if (append == APPEND_STATUS_CREATE || !sz_archive) {
      int r = sevenZipBegin(zip_file, level);
      if (r <= 0)
        return r;
    }
    return sevenZipAddPath(src_path, filename_start, param);
  }

  zipFile zf = zipOpen64(zip_file, append);
  if (zf == NULL)
    return VITASHELL_ERROR_NO_MEMORY;

  int res = zipAddPath(zf, src_path, filename_start, level, param);

  zipClose(zf, NULL);

  return res;
}

int compress_thread(SceSize args_size, CompressArguments *args) {
  SceUID thid = -1;

  // Lock power timers
  powerLock();

  // Set progress to 0%
  sceMsgDialogProgressBarSetValue(SCE_MSG_DIALOG_PROGRESSBAR_TARGET_BAR_DEFAULT, 0);
  sceKernelDelayThread(DIALOG_WAIT); // Needed to see the percentage

  FileListEntry *file_entry = fileListGetNthEntry(args->file_list, args->index);

  int count = 0;
  FileListEntry *head = NULL;
  FileListEntry *mark_entry_one = NULL;

  if (fileListFindEntry(args->mark_list, file_entry->name)) { // On marked entry
    count = args->mark_list->length;
    head = args->mark_list->head;
  } else {
    count = 1;
    mark_entry_one = fileListCopyEntry(file_entry);
    head = mark_entry_one;
  }

  char path[MAX_PATH_LENGTH];
  FileListEntry *mark_entry = NULL;

  // Get paths info
  uint64_t size = 0;
  uint32_t folders = 0, files = 0;

  mark_entry = head;

  int i;
  for (i = 0; i < count; i++) {
    snprintf(path, MAX_PATH_LENGTH, "%s%s", args->file_list->path, mark_entry->name);
    getPathInfo(path, &size, &folders, &files, NULL);
    mark_entry = mark_entry->next;
  }

  // Check memory card free space
  double guessed_size = (double)size * 0.7;
  if (checkMemoryCardFreeSpace(args->path, (uint64_t)guessed_size))
    goto EXIT;

  // Update thread
  thid = createStartUpdateThread(size+folders, 1);

  // Remove process
  uint64_t value = 0;

  mark_entry = head;

  for (i = 0; i < count; i++) {
    snprintf(path, MAX_PATH_LENGTH, "%s%s", args->file_list->path, mark_entry->name);

    FileProcessParam param;
    param.value = &value;
    param.max = size;
    param.SetProgress = SetProgress;
    param.cancelHandler = cancelHandler;

    int res = makeZip(args->path, path, strlen(args->file_list->path), args->level, i == 0 ? APPEND_STATUS_CREATE : APPEND_STATUS_ADDINZIP, &param);
    if (res <= 0) {
      sevenZipFinish();
      closeWaitDialog();
      setDialogStep(DIALOG_STEP_CANCELED);
      errorDialog(res);
      goto EXIT;
    }

    mark_entry = mark_entry->next;
  }

  if (sevenZipFinish() < 0) {
    closeWaitDialog();
    setDialogStep(DIALOG_STEP_CANCELED);
    errorDialog(-1);
    goto EXIT;
  }

  // Set progress to 100%
  sceMsgDialogProgressBarSetValue(SCE_MSG_DIALOG_PROGRESSBAR_TARGET_BAR_DEFAULT, 100);
  sceKernelDelayThread(COUNTUP_WAIT);

  // Close
  sceMsgDialogClose();

  setDialogStep(DIALOG_STEP_COMPRESSED);

EXIT:
  if (mark_entry_one)
    free(mark_entry_one);

  if (thid >= 0)
    sceKernelWaitThreadEnd(thid, NULL, NULL);

  // Unlock power timers
  powerUnlock();

  return sceKernelExitDeleteThread(0);
}
