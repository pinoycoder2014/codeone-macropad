
#ifndef CODEONE_LEDS_H
#define CODEONE_LEDS_H

#include <stdbool.h>
#include <stdint.h>

void codeone_leds_toggle(void);
void codeone_leds_music_set(bool enabled, uint8_t mask);
void codeone_christmas_play(void);

#endif
