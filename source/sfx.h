#ifndef SFX_H
#define SFX_H
#include <stdbool.h>
enum { SFX_SELECT, SFX_PAGE, SFX_BACK, SFX_TOGGLE, SFX_KEY };
void sfx_init(void);
void sfx_enable(bool on);
void sfx_play(int kind);
/* Call every frame: true while something is loading or being checked. */
void sfx_waiting(bool waiting);
void sfx_downloading(bool downloading);   /* turns the music down during loading and downloading */
void sfx_done(void);                  /* a load or check has ended, well or not */
#endif
