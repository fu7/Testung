#include "clipboard.h"
#include "string.h"

#define CLIP_CAP 4096

static char clip[CLIP_CAP];

void clipboard_set(const char *text, int len)
{
    if (len > CLIP_CAP - 1)
        len = CLIP_CAP - 1;
    memcpy(clip, text, len);
    clip[len] = 0;
}

const char *clipboard_get(void)
{
    return clip;
}
