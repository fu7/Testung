#pragma once

void shell_run(void) __attribute__((noreturn));

/* Execute one command line (mutated in place). Used by the GUI terminal. */
void shell_execute(char *line);
