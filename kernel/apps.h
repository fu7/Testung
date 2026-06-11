#pragma once

void app_terminal(void);
void app_explorer(void);
void app_notepad(void);
void app_paint(void);
void app_sysmon(void);
void app_settings(void);
void app_calc(void);
void app_snake(void);
void app_viewer(void);
void app_taskmgr(void);

void notepad_open(const char *path);   /* launch Notepad on a file */
void viewer_open(const char *path);    /* launch Image Viewer on a .gim file */
void sysmon_second(void);              /* called once per second by the GUI */
