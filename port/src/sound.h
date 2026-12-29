/* The PC speaker: a list of notes on the emulated clock, played through waveOut. */
#ifndef SOUND_H
#define SOUND_H

void sound_init(int silent);
void sound_shutdown(void);
void sound_add(double freq, double on, double total); /* after the notes already waiting; freq 0 = rest */
void sound_stop(void);
double sound_end(void);    /* host_time() when the last note ends */
int sound_waiting(void);   /* notes that have not ended */

#endif
