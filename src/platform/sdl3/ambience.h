#ifndef ACR_AMBIENCE_H
#define ACR_AMBIENCE_H
/* Stage ambience: a stage's own looping sound from its map bank, under the
 * whole fight (ambience.c). Only stages confirmed by ear have one so far
 * (Ocean Platform's water). Fight sound volume. */
int  ambience_open(const char *import_dir);
void ambience_close(void);
void ambience_set_volume(float v);     /* 0..1, SETTINGS > SOUND > FIGHT */
int  ambience_start(int stage);        /* 0: this stage has none (or not in the import) */
void ambience_stop(void);
#endif
