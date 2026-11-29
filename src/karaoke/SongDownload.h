#pragma once

#include <JuceHeader.h>
#include <optional>

namespace ts
{
/** A pasted link to a song: where it's from ("YouTube") and the one clean link to fetch it from. */
struct SongLink
{
    juce::String source, url;
};

/** Recognises a link by what it links to (today YouTube, in all its forms: youtu.be, watch, shorts,
    embed, music and mobile), keeping only the song itself. Nothing when it isn't a song link. */
std::optional<SongLink> recogniseLink (const juce::String& pasted);

/** True when recogniseLink knows the link. */
bool isVideoLink (const juce::String&);

/** What yt-dlp is given: the audio-only stream in a format macOS reads without converting (so no
    ffmpeg is needed), one song even from a playlist link, saved in `folder`. The link goes last. */
juce::StringArray downloadArguments (const juce::String& link, const juce::File& folder);

/** 0..1 from a progress line yt-dlp prints, or nothing for other lines. */
std::optional<float> downloadProgress (const juce::String& line);

/** The finished file's path, from the line downloadArguments asks yt-dlp to print; empty otherwise. */
juce::String downloadedFile (const juce::String& line);

/** Songs (audio files) in `folder` changed within `maxAge` of `now`, newest first. */
juce::Array<juce::File> recentSongs (const juce::File& folder, juce::Time now, juce::RelativeTime maxAge);

/** Where Tracksmith's setup puts the tools it installs: ~/Library/Application Support/Tracksmith/Tools
    on the Mac, %LOCALAPPDATA%\Tracksmith\Tools on Windows. */
juce::File toolsDir();

/** yt-dlp as Setup installs it, in toolsDir. */
juce::File installedDownloader();

/** Where yt-dlp may be: Homebrew (Apple Silicon and Intel) on the Mac, winget and Scoop on Windows,
    and Tracksmith's own tools folder. */
juce::Array<juce::File> downloaderPlaces();

/** yt-dlp if it is installed. */
std::optional<juce::File> findDownloader();

#if JUCE_LINUX
/** ffmpeg, which yt-dlp needs on Linux to turn a song's audio into FLAC. */
std::optional<juce::File> findFfmpeg();
#endif

struct DownloadResult
{
    juce::File file;
    juce::String error;
};

/** Downloads a song's audio with yt-dlp. Blocks (call from a background thread); `progress` gets 0..1
    and returns false to stop. */
DownloadResult downloadSong (const juce::String& link, const juce::File& folder, const std::function<bool (float)>& progress);
}
