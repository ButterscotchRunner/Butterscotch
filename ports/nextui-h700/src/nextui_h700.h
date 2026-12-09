#ifndef BUTTERSCOTCH_NEXTUI_H700_H
#define BUTTERSCOTCH_NEXTUI_H700_H

#include "common.h"
#include "runner.h"

#include <SDL2/SDL.h>

void nextui_h700_lid_poll(Runner* runner);
bool nextui_h700_menu_event(const SDL_Event* event);
void nextui_h700_audio_install(AudioSystem* audio);

#endif
