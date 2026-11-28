#pragma once

#include <JuceHeader.h>

namespace ts
{
class Session;

/** Several songs can be open, each in its own window, but only one uses the audio interface at a time
    (two would play the mic twice and could record the same input into both). That live song is the one
    in front, except that a song still playing or recording keeps it until it stops. */
class ActiveSong : private juce::Timer
{
public:
    ActiveSong();
    ~ActiveSong() override;

    /** This song's window came to the front. */
    void focus (Session&);

    /** Play or record was pressed in this song. It becomes the live song, stopping the other one;
        false (and nothing changes) while another song is recording. */
    bool requestStart (Session&);

    /** The song is closing. */
    void forget (Session&);

    /** Hands the interface to the song in front once the live one has stopped (also checked regularly). */
    void update();

    Session* current() const { return live; }

private:
    void timerCallback() override { update(); }
    void switchTo (Session&);

    Session* live = nullptr;
    Session* front = nullptr;
};
}
