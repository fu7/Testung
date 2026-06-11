#pragma once

/* Run an ELF program from the filesystem in ring 3 and wait for it.
   Returns its exit code, or: -2 not found, -3 no memory, -4 bad ELF. */
int exec_file(const char *path);
