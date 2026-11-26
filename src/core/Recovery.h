#pragma once

#include "Session.h"

namespace ts
{
/** Repairs every WAV in the song's Audio folder, then puts any that no clip uses on a
    "Recovered" track, end to end. Only files written after the song was last saved count, so takes the
    user removed on purpose don't come back. Returns how many takes were recovered. */
int recoverOrphanedTakes (Session&);
}
