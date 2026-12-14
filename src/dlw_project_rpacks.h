#ifndef DLUMA_PROJECT_RPACKS_H
#define DLUMA_PROJECT_RPACKS_H

#include "dlw_project_owner_identity.h"

typedef int (*DlumaProjectRPackOwnerCurrent)(void* context);

/* Call from the confirmed Editor UI thread with its current document. */
unsigned int dluma_project_rpacks_load(
    const DlumaDirectoryIdentity* project,
    DlumaProjectRPackOwnerCurrent owner_current,
    void* context,
    const char* host);

#endif
