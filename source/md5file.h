#ifndef MD5FILE_H
#define MD5FILE_H

/* MD5 of a file, as 32 lowercase hex characters. Open Shop Channel lists its downloads by MD5.
   Returns 0 on success, -1 if the file cannot be read, -2 if *cancel turned non-zero. */
int md5_file(const char *path, char hex[33], volatile int *cancel, void (*prog)(long long done, long long total));
#endif
