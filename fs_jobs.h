#ifndef __FS_JOBS_H__
#define __FS_JOBS_H__

#include "main.h"

// Compress / copy / move run in the background queue.
enum { FSJOB_ZIP = 0, FSJOB_COPY = 1, FSJOB_MOVE = 2 };

typedef struct {
  int kind;
  int level;                 // zip level
  int count;
  char src_dir[MAX_PATH_LENGTH]; // folder the names live in (ends with /)
  char dst[MAX_PATH_LENGTH];     // zip: archive path, copy/move: destination folder (ends with /)
  char *names;               // count names, each NUL-terminated, one after another; owned by the job
} FsJob;

int fsjob_run(FsJob *job, char *name, int name_size);
void fsjob_free(FsJob *job); // frees the name list only
int fsjobSetNames(FsJob *job, FileListEntry *head, int count);

#endif
