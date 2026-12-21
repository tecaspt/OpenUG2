#ifndef OPENUG2_BOOT_SEQUENCE_H
#define OPENUG2_BOOT_SEQUENCE_H
#include <stddef.h>
typedef struct BootEntry { const char *package; const char *movie; } BootEntry;
const BootEntry *boot_entries(size_t *count);
int boot_splash_timeout(double elapsed_seconds);
#endif
