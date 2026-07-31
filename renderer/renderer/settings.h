#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <sdl.h>

// Open/close the settings overlay (called on ESC)
void settings_toggle(void);

// Whether the settings overlay is currently visible
bool settings_is_open(void);

// Feed SDL events (keyboard + mouse) to the settings overlay
void settings_handle_event(SDL_Event* event);

// Draw the overlay (dim background + panel + buttons + help text)
void settings_draw(void);

#endif // SETTINGS_H
