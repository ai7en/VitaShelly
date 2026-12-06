/*
  VitaShelly
  Find an entry by name in the current folder.
  GPLv3, see LICENSE.
*/

#define _GNU_SOURCE
#include <string.h>
#include <strings.h>

#include "main.h"
#include "browser.h"
#include "file.h"
#include "find.h"

static char last_query[64] = "";

const char *findLastQuery(void) {
  return last_query;
}

int findByName(const char *query) {
  snprintf(last_query, sizeof(last_query), "%s", query);

  int n = file_list.length;
  if (n <= 0)
    return 0;
  int start = base_pos + rel_pos;
  int i;

  for (i = 1; i <= n; i++) {
    int idx = (start + i) % n;
    FileListEntry *e = fileListGetNthEntry(&file_list, idx);
    if (!e || strcmp(e->name, DIR_UP) == 0)
      continue;
    if (strcasestr(e->name, query)) {
      setFocusOnFilename(e->name);
      return 1;
    }
  }

  return 0;
}
