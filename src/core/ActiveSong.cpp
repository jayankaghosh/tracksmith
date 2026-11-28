#include "ActiveSong.h"
#include "Session.h"

namespace ts
{
ActiveSong::ActiveSong()            { startTimerHz (4); }
ActiveSong::~ActiveSong()           { stopTimer(); }

void ActiveSong::focus (Session& s)
{
    front = &s;
    update();

    if (live != &s)
        s.setLive (false);
}

bool ActiveSong::requestStart (Session& s)
{
    if (live == &s)
        return true;

    if (live != nullptr && live->isRecording())
        return false;

    switchTo (s);
    return true;
}

void ActiveSong::forget (Session& s)
{
    if (live == &s)
        live = nullptr;

    if (front == &s)
        front = nullptr;
}

void ActiveSong::update()
{
    if (front == nullptr || live == front)
        return;

    if (live != nullptr && (live->isPlaying() || live->isRecording()))
        return;

    switchTo (*front);
}

void ActiveSong::switchTo (Session& s)
{
    if (live != nullptr && live != &s)
    {
        live->stop();
        live->setLive (false);
    }

    live = &s;
    s.setLive (true);
}
}
