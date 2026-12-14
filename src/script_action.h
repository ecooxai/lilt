#ifndef LILT_SCRIPT_ACTION_H
#define LILT_SCRIPT_ACTION_H
#include <stdint.h>
/* GTK-owned decoder snapshot. No file names or handles enter the realm. */
enum { PLAY_FRAME=1, PLAY_PAUSED=2, PLAY_ENDED=4, PLAY_MUTED=8,
       PLAY_SEEKING=16, PLAY_ERROR=32, PLAY_PROGRESSIVE=64, PLAY_WAITING=128, PLAY_ALL=255 };
typedef struct {
    int64_t pts_us, duration_us, buffered_us;
    uint32_t flags, width, height;
} ScriptPlayback;
/* Native control updates, never raw keystrokes or clipboard data. */
enum { SCRIPT_CLICK=1, SCRIPT_INPUT, SCRIPT_CHANGE, SCRIPT_SELECT, SCRIPT_CHECK, SCRIPT_UNCHECK, SCRIPT_TIMER, SCRIPT_SOURCES, SCRIPT_PLAYBACK,
       SCRIPT_HIDE, SCRIPT_SHOW, SCRIPT_RESIZE };
enum { SOURCE_BLUE=1, SOURCE_BLACK=2, SOURCE_VIDEO=3, SOURCE_SILENCE=4, SOURCE_ALL=7 };
enum { MEDIA_NONE,MEDIA_START,MEDIA_PAUSE,MEDIA_SEEK };
enum { SCRIPT_ACTIONS=192, SCRIPT_VALUE=2048, SCRIPT_LINES=8, SCRIPT_WIDTH=224 };
typedef struct {uint32_t count;char lines[SCRIPT_LINES][SCRIPT_WIDTH];} ScriptLog;
#endif
