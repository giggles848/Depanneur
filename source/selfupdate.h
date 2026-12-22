#ifndef SELFUPDATE_H
#define SELFUPDATE_H
#include <stdbool.h>
#include <stddef.h>
#include "net.h"

/* At start-up Depanneur asks GitHub for its newest release. A release with a higher version number than this
   build can be downloaded and unpacked over apps/depanneur. Settings and install records are not in the zip,
   so they stay as they are. */
typedef struct {
    char version[24];
    char url[300];
    char sha[65];       /* SHA-256 of the zip, as GitHub lists it */
} Release;

/* Reads GitHub's "latest release" answer. True if it has a newer version with a zip and a checksum. */
bool release_parse(const char *json, size_t len, const char *current, Release *out);
/* True and fills out if a newer release exists. False if not, or if GitHub cannot be reached. */
bool selfupdate_check(Release *out);
/* Downloads, checks and installs it. Returns 0, or an error code with a message in err. *phase follows the
   install screen: 1 downloading, 2 checking, 3 unpacking. */
int  selfupdate_install(const Release *r, volatile int *phase, net_progress_fn dl,
                        void (*sha)(long long, long long), void (*unz)(int, int), char *err, size_t errlen);
#endif
