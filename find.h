#ifndef __FIND_H__
#define __FIND_H__

// Moves the cursor to the next entry (after the current one, wrapping) whose name contains
// the text, case-insensitive. Returns 1 if found.
int findByName(const char *query);
const char *findLastQuery(void);

#endif
