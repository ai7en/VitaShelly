/*
  VitaShelly
  Background compress / copy / move jobs.
  GPLv3, see LICENSE.
*/

#include "main.h"
#include "io_process.h"
#include "makezip.h"
#include "minizip/zip.h"
#include "file.h"
#include "utils.h"
#include "queue.h"
#include "fs_jobs.h"
#include "logger.h"

static void qProgress(uint64_t value, uint64_t max) {
  queueSetProgress(value, max);
}

static int qCancel(void) {
  return queueCancelled();
}

void fsjob_free(FsJob *job) {
  free(job->names);
  job->names = NULL;
}

static const char *nthName(const FsJob *job, int n) {
  const char *p = job->names;
  while (n-- > 0)
    p += strlen(p) + 1;
  return p;
}

int fsjob_run(FsJob *job, char *name, int name_size) {
  char src[MAX_PATH_LENGTH], dst[MAX_PATH_LENGTH];
  uint64_t size = 0;
  uint32_t folders = 0, files = 0;
  int i, res;

  for (i = 0; i < job->count; i++) {
    snprintf(src, sizeof(src), "%s%s", job->src_dir, nthName(job, i));
    getPathInfo(src, &size, &folders, &files, NULL);
  }

  uint64_t guess = job->kind == FSJOB_ZIP ? (uint64_t)((double)size * 0.7) : size;
  res = queueHasSpace(job->dst, guess);
  if (res < 0)
    return res;

  uint64_t value = 0;
  uint64_t total = size + (uint64_t)folders * DIRECTORY_SIZE;
  if (job->kind == FSJOB_MOVE)
    total += files + folders;

  FileProcessParam param;
  param.value = &value;
  param.max = total;
  param.SetProgress = qProgress;
  param.cancelHandler = qCancel;

  if (job->kind == FSJOB_ZIP) {
    param.max = size;
    for (i = 0; i < job->count; i++) {
      snprintf(src, sizeof(src), "%s%s", job->src_dir, nthName(job, i));
      res = makeZip(job->dst, src, (int)strlen(job->src_dir), job->level,
                    i == 0 ? APPEND_STATUS_CREATE : APPEND_STATUS_ADDINZIP, &param);
      if (res <= 0) {
        sevenZipFinish();
        sceIoRemove(job->dst); // never leave a half-written archive behind
        return res < 0 ? res : 0;
      }
    }
    if (sevenZipFinish() < 0) {
      sceIoRemove(job->dst);
      return -1;
    }
    const char *base = strrchr(job->dst, '/');
    snprintf(name, name_size, "%s", base ? base + 1 : job->dst);
    return 0;
  }

  for (i = 0; i < job->count; i++) {
    snprintf(src, sizeof(src), "%s%s", job->src_dir, nthName(job, i));
    snprintf(dst, sizeof(dst), "%s%s", job->dst, nthName(job, i));
    res = copyPath(src, dst, &param);
    if (res <= 0)
      return res < 0 ? res : 0;
  }

  if (job->kind == FSJOB_MOVE) {
    for (i = 0; i < job->count; i++) {
      snprintf(src, sizeof(src), "%s%s", job->src_dir, nthName(job, i));
      res = removePath(src, &param);
      if (res <= 0)
        return res < 0 ? res : 0;
    }
  }

  snprintf(name, name_size, "%s", nthName(job, 0));
  return 0;
}

// Packs the entry names of a file list into the job
int fsjobSetNames(FsJob *job, FileListEntry *head, int count) {
  size_t cap = 1;
  FileListEntry *e = head;
  int i;
  for (i = 0; i < count && e; i++, e = e->next)
    cap += strlen(e->name) + 1;

  job->names = malloc(cap);
  if (!job->names)
    return VITASHELL_ERROR_NO_MEMORY;

  char *p = job->names;
  e = head;
  job->count = 0;
  for (i = 0; i < count && e; i++, e = e->next) {
    size_t l = strlen(e->name) + 1;
    memcpy(p, e->name, l);
    p += l;
    job->count++;
  }
  return job->count > 0 ? 0 : -1;
}
