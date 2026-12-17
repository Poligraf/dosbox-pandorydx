/*
 *  Pandory DX support for DOSBox.  GPL v2 or later, as DOSBox.
 */
#ifndef DOSBOX_PANDORY_H
#define DOSBOX_PANDORY_H

#include "SDL.h"

/* before DOSBox reads its command line: shows the game list and builds the
 * arguments for the chosen game (does nothing without PANDORY_DIR) */
void PANDORY_Launch(int * argc, char *** argv);
/* after the sections are set up, before the machine runs */
void PANDORY_Start(void);
/* true: the event is dealt with and DOSBox must not see it */
bool PANDORY_Event(SDL_Event * event);
/* after DOSBox has read its events: opens the menu if it was asked for */
void PANDORY_AfterEvents(void);
void PANDORY_ApplyJoystick(void);
/* around each picture sent to the screen */
void PANDORY_PresentBegin(void);
void PANDORY_PresentEnd(void);
void PANDORY_MixBegin(void);
void PANDORY_MixEnd(void);
/* the exit code of main: 42 = show the game list again */
int PANDORY_Finish(void);

#endif
