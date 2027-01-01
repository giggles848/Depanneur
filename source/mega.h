#ifndef MEGA_H
#define MEGA_H
#include <stddef.h>

/* Downloads public MEGA links, the ones some mod makers publish their files with. MEGA keeps files encrypted; the
   part of the link after the # is the key. The file is decrypted while it arrives (AES-128-CTR) and checked against
   the code in the key (MEGA's chunked CBC-MAC), so a damaged or altered download is noticed. */

typedef struct { long long size; char name[96]; char url[400]; } MegaFile;

/* Asks MEGA about the file behind a handle and key. 0 on success, with the reason in err otherwise. */
int mega_info(const char *handle, const char *key, MegaFile *out, char *err, size_t errlen);

typedef struct MegaDec MegaDec;
MegaDec *mega_dec_new(const char *key);                              /* NULL if the key is not a file key */
void mega_dec_feed(void *dec, unsigned char *data, size_t n);        /* decrypts in place, in file order */
int  mega_dec_end(MegaDec *dec);                                     /* 1 if the whole file checks out; frees dec */
#endif
