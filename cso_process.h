#ifndef __CSO_PROCESS_H__
#define __CSO_PROCESS_H__

#include "file.h"

typedef struct {
  char src[MAX_PATH_LENGTH];
  char dst[MAX_PATH_LENGTH];
  char name[MAX_NAME_LENGTH];
  char cue[MAX_PATH_LENGTH];
  int decompress;
  int chd;
  int chd_pack;
} CsoArguments;

#define CSO_MAX_JOBS 32

typedef struct {
  int count;
  CsoArguments jobs[CSO_MAX_JOBS];
} CsoBatch;

int cso_run(CsoBatch *batch, char *name, int name_size);

#endif
