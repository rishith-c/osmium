#ifndef OSMIUM_SOUND_H
#define OSMIUM_SOUND_H

/* Square-wave tone output. On bare metal this drives the PC speaker (PIT
 * channel 2); on the hosted target it is a no-op. */
void sound_tone(int hz);   /* start a tone at hz (<=0 silences) */
void sound_off(void);      /* stop sound */

#endif /* OSMIUM_SOUND_H */
