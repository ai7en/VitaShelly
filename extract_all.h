#ifndef __EXTRACT_ALL_H__
#define __EXTRACT_ALL_H__

#include "main.h"

typedef struct {
  char src[MAX_PATH_LENGTH];
  char dst[MAX_PATH_LENGTH];  // destination folder, created by the thread
  char name[MAX_NAME_LENGTH]; // folder name, used to focus it afterwards
} ExtractArguments;

// Error codes shown with a hint by errorDialog()
#define ERR_ARCHIVE_TIMEOUT   ((int)0x80FF0001)
#define ERR_ARCHIVE_ENCRYPTED ((int)0x80FF0002)
#define ERR_ARCHIVE_READ      ((int)0x80FF0003)

int extract_run(ExtractArguments *args, char *name, int name_size);

#endif
