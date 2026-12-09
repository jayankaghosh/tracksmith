#include "Commands.h"

namespace ts::commands
{
juce::Array<juce::CommandID> all()
{
    juce::Array<juce::CommandID> ids;

    for (int i = newSong; i <= silence; ++i)
        ids.add (i);

    return ids;
}

void describe (juce::CommandID id, juce::ApplicationCommandInfo& info)
{
    using KP = juce::KeyPress;
    const auto cmd = juce::ModifierKeys::commandModifier;
    const auto shift = juce::ModifierKeys::shiftModifier;

    auto set = [&] (const char* name, const char* category, std::initializer_list<KP> keys = {})
    {
        info.setInfo (name, name, category, 0);

        for (auto& k : keys)
            info.addDefaultKeypress (k.getKeyCode(), k.getModifiers());
    };

    switch (id)
    {
        case newSong:          set ("New Song", "File", { KP ('n', cmd, 0) }); break;
        case openSong:         set ("Open Song...", "File", { KP ('o', cmd, 0) }); break;
        case save:             set ("Save", "File", { KP ('s', cmd, 0) }); break;
        case saveAs:           set ("Save As...", "File", { KP ('s', cmd | shift, 0) }); break;
        case renameSong:       set ("Rename Song...", "File"); break;
        case closeWindow:      set ("Close Window", "File", { KP ('w', cmd, 0) }); break;
        case restartAudio:     set ("Restart Audio", "Audio"); break;
        case selectAll:        set ("Select All Tracks", "Edit", { KP ('a', cmd, 0) }); break;
        case silence:          set ("Silence", "Edit", { KP ('l', cmd, 0) }); break;
        case revealSong:       set ("Show Song in Finder", "File"); break;
        case importAudio:      set ("Import Audio...", "File", { KP ('i', cmd, 0) }); break;

        case undo:             set ("Undo", "Edit", { KP ('z', cmd, 0) }); break;
        case redo:             set ("Redo", "Edit", { KP ('z', cmd | shift, 0) }); break;
        case deleteSelection:  set ("Delete", "Edit", { KP (KP::backspaceKey, 0, 0), KP (KP::deleteKey, 0, 0) }); break;
        case splitAtPlayhead:  set ("Split at Playhead", "Edit", { KP ('s', 0, 0) }); break;
        case duplicate:        set ("Duplicate", "Edit", { KP ('d', cmd, 0) }); break;
        case nudgeLeft:        set ("Nudge Left", "Edit", { KP (KP::leftKey, 0, 0) }); break;
        case nudgeRight:       set ("Nudge Right", "Edit", { KP (KP::rightKey, 0, 0) }); break;
        case nudgeLeftFine:    set ("Nudge Left 1 ms", "Edit", { KP (KP::leftKey, juce::ModifierKeys::altModifier, 0) }); break;
        case nudgeRightFine:   set ("Nudge Right 1 ms", "Edit", { KP (KP::rightKey, juce::ModifierKeys::altModifier, 0) }); break;
        case moveBy:           set ("Move By...", "Edit"); break;
        case lowLatency:       set ("Low-Latency Monitoring", "Audio"); break;
        case addMarker:        set ("Add Marker", "Edit", { KP ('m', shift, 0) }); break;

        case selectPrevTrack:  set ("Select Previous Track", "Track", { KP (KP::upKey, 0, 0) }); break;
        case selectNextTrack:  set ("Select Next Track", "Track", { KP (KP::downKey, 0, 0) }); break;
        case addTrack:         set ("Add Track", "Track", { KP ('t', cmd, 0) }); break;
        case muteTrack:        set ("Mute Track", "Track", { KP ('m', 0, 0) }); break;
        case soloTrack:        set ("Solo Track", "Track", { KP ('s', shift, 0) }); break;
        case armTrack:         set ("Arm Track", "Track", { KP ('a', 0, 0) }); break;

        case togglePlay:       set ("Play / Pause", "Transport", { KP (KP::spaceKey, 0, 0) }); break;
        case record:           set ("Record", "Transport", { KP ('r', 0, 0) }); break;
        case toStart:          set ("Go to Start", "Transport", { KP (KP::returnKey, 0, 0), KP (KP::homeKey, 0, 0), KP (KP::leftKey, cmd, 0) }); break;
        case toEnd:            set ("Go to End", "Transport", { KP (KP::endKey, 0, 0), KP (KP::rightKey, cmd, 0) }); break;
        case toggleLoop:       set ("Loop", "Transport", { KP ('l', 0, 0) }); break;
        case togglePunch:      set ("Punch In/Out", "Transport", { KP ('p', 0, 0) }); break;
        case toggleMetronome:  set ("Metronome", "Transport", { KP ('k', 0, 0) }); break;

        case toggleSnap:       set ("Snap to Grid", "View", { KP ('g', 0, 0) }); break;
        case zoomIn:           set ("Zoom In", "View", { KP ('=', cmd, 0) }); break;
        case zoomOut:          set ("Zoom Out", "View", { KP ('-', cmd, 0) }); break;

        case exportSong:       set ("Export...", "File", { KP ('e', cmd, 0) }); break;
        case karaoke:          set ("Karaoke from a Song...", "File", { KP ('k', cmd | juce::ModifierKeys::shiftModifier, 0) }); break;
        case audioSettings:    set ("Audio Settings...", "Audio", { KP (',', cmd, 0) }); break;
        case measureLatency:   set ("Measure Latency...", "Audio"); break;
        default: break;
    }
}
}
