#pragma once

#include <JuceHeader.h>

namespace ts::commands
{
/** Every action that has a shortcut or a menu entry. */
enum ID : int
{
    newSong = 1, openSong, save, revealSong,
    undo, redo, deleteSelection, splitAtPlayhead, duplicate, nudgeLeft, nudgeRight,
    selectPrevTrack, selectNextTrack, addTrack,
    togglePlay, record, toStart, toEnd, toggleLoop, togglePunch, toggleMetronome, toggleSnap,
    muteTrack, soloTrack, armTrack, addMarker, zoomIn, zoomOut,
    audioSettings, importAudio, measureLatency,
    nudgeLeftFine, nudgeRightFine, moveBy, lowLatency, exportSong, karaoke,
    saveAs, renameSong, closeWindow, restartAudio, selectAll, silence
};

/** All IDs, in menu order. */
juce::Array<juce::CommandID> all();

/** Name, category and default keys for an ID. */
void describe (juce::CommandID, juce::ApplicationCommandInfo&);
}
