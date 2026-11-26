#include "Autosaver.h"

namespace ts
{
Autosaver::Autosaver (Session& s, int intervalMs) : session (s)
{
    startTimer (intervalMs);
}

Autosaver::~Autosaver()
{
    stopTimer();
}

bool Autosaver::saveNow()
{
    if (! session.hasUnsavedChanges())
        return true;

    return session.save();
}

void Autosaver::timerCallback()
{
    // Never write the edit mid-take; the take is saved when recording stops.
    if (! session.isRecording())
        saveNow();
}
}
