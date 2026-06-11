#pragma once

void app_terminal(void);
void app_explorer(void);
void app_notepad(void);
void app_paint(void);
void app_sysmon(void);
void app_settings(void);

void notepad_open(const char *path);   /* launch Notepad on a file */
void sysmon_second(void);              /* called once per second by the GUI */
