/* Hosted sound backend: no-op (sound is a bare-metal PC-speaker feature). */
#include "sound.h"

void sound_tone(int hz) { (void)hz; }
void sound_off(void) {}
