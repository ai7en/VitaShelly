#ifndef __CSO_PROCESS_H__
#define __CSO_PROCESS_H__

#include "file.h"

typedef struct {
  char src[MAX_PATH_LENGTH];
  char dst[MAX_PATH_LENGTH];
  char name[MAX_NAME_LENGTH];
  int decompress;
} CsoArguments;

int cso_thread(SceSize args_size, CsoArguments *args);

#endif
