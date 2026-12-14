#ifndef LILT_SCRIPT_ACTION_H
#define LILT_SCRIPT_ACTION_H
/* Native control updates, never raw keystrokes or clipboard data. */
enum { SCRIPT_CLICK=1, SCRIPT_INPUT, SCRIPT_CHANGE, SCRIPT_SELECT, SCRIPT_CHECK, SCRIPT_UNCHECK, SCRIPT_TIMER };
enum { SCRIPT_ACTIONS=192, SCRIPT_VALUE=2048 };
#endif
