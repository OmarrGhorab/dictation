#ifndef DICT_UNIX_H
#define DICT_UNIX_H
#include <stdbool.h>
#include <sys/types.h>
bool unix_start(void);    // false: another copy is running and was asked to open
void unix_drained(void);  // forgets wakes already seen
pid_t unix_run(char *const argv[]);
void unix_play(char *const argv[]); // NULL: stop
#endif
