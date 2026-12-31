#ifndef THEMEBUILD_H
#define THEMEBUILD_H
#include <stddef.h>
/* Makes a Wii Menu theme (.csm) out of this console's own menu file and a theme pack. A pack holds only what the
   theme changes; everything else is taken from the menu file. tools/theme_pack.py writes packs.

   base is the menu file (for example 00000097-v513.app), pack is the whole .dtp file. On success returns a
   buffer to free() and stores its length in *out_len. On failure returns NULL and writes why into err.
   The result is only returned if it matches the checksum in the pack. */
unsigned char *theme_build(const unsigned char *base, size_t base_len, const unsigned char *pack, size_t pack_len,
                           size_t *out_len, char *err, size_t errlen);
#endif
