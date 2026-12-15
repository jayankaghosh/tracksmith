#include "VideoProject.h"
#include "core/ProjectFolder.h"

namespace ts
{
std::vector<VideoFormat> formatsFor (Orientation o, const VideoInfo& source)
{
    if (o == Orientation::portrait)
        return { { "reels", "Reels / Shorts / TikTok 9:16", 1080, 1920 },
                 { "instagram", "Instagram post 4:5", 1080, 1350 },
                 { "square", "Square 1:1", 1080, 1080 } };

    std::vector<VideoFormat> list { { "youtube", "YouTube 16:9", 1920, 1080 } };

    // Only when the largest 16:9 crop of the source is 4K tall (a portrait 4K source's is not).
    if (juce::jmin (source.height, source.width * 9 / 16) >= 2160)
        list.push_back ({ "youtube4k", "YouTube 4K 16:9", 3840, 2160 });

    list.push_back ({ "cinematic", "Cinematic 2.39:1", 1920, 804 });
    list.push_back ({ "square", "Square 1:1", 1080, 1080 });
    return list;
}

VideoFormat VideoProject::outputFormat() const
{
    auto list = formatsFor (orientation, info);

    for (auto& f : list)
        if (f.id == format)
            return f;

    return list.front();
}

double VideoProject::trimmedLength() const
{
    auto end = trimEnd < 0 ? info.duration : trimEnd;
    return juce::jmax (0.0, end - trimStart);
}

std::pair<double, double> VideoProject::effectiveFades() const
{
    auto half = trimmedLength() * 0.5;
    return { juce::jlimit (0.0, half, fadeIn), juce::jlimit (0.0, half, fadeOut) };
}

juce::var VideoProject::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("video", video.getFullPathName());
    o->setProperty ("song", song.getFullPathName());

    auto* i = new juce::DynamicObject();
    i->setProperty ("width", info.width);
    i->setProperty ("height", info.height);
    i->setProperty ("fps", info.fps);
    i->setProperty ("duration", info.duration);
    i->setProperty ("hasAudio", info.hasAudio);
    i->setProperty ("transfer", info.transfer);
    o->setProperty ("info", juce::var (i));

    o->setProperty ("songOffset", songOffset);
    o->setProperty ("trimStart", trimStart);
    o->setProperty ("trimEnd", trimEnd);
    o->setProperty ("fadeIn", fadeIn);
    o->setProperty ("fadeOut", fadeOut);
    o->setProperty ("orientation", orientation == Orientation::portrait ? "portrait" : "landscape");
    o->setProperty ("format", format);
    o->setProperty ("framing", framing);

    auto* f = new juce::DynamicObject();
    f->setProperty ("time", face.time);
    f->setProperty ("x", face.x);
    f->setProperty ("y", face.y);
    o->setProperty ("face", juce::var (f));

    auto* l = new juce::DynamicObject();
    l->setProperty ("preset", look.preset);
    l->setProperty ("brightness", look.brightness);
    l->setProperty ("contrast", look.contrast);
    l->setProperty ("highlights", look.highlights);
    l->setProperty ("shadows", look.shadows);
    l->setProperty ("saturation", look.saturation);
    l->setProperty ("warmth", look.warmth);
    l->setProperty ("vignette", look.vignette);
    l->setProperty ("tint", look.tint);
    o->setProperty ("look", juce::var (l));
    return juce::var (o);
}

std::optional<VideoProject> VideoProject::fromVar (const juce::var& v, const juce::File& folder)
{
    if (v.getDynamicObject() == nullptr)
        return std::nullopt;

    VideoProject p;
    p.folder = folder;
    p.video = juce::File (v.getProperty ("video", {}).toString());
    p.song = juce::File (v.getProperty ("song", {}).toString());

    auto num = [] (const juce::var& o, const char* key, double fallback)
    {
        auto x = o.getProperty (key, {});
        return x.isVoid() ? fallback : (double) x;
    };

    auto i = v.getProperty ("info", {});
    p.info.width = (int) num (i, "width", 0);
    p.info.height = (int) num (i, "height", 0);
    p.info.fps = num (i, "fps", 0);
    p.info.duration = num (i, "duration", 0);
    p.info.hasAudio = (bool) i.getProperty ("hasAudio", false);
    p.info.transfer = i.getProperty ("transfer", {}).toString();

    p.songOffset = num (v, "songOffset", p.songOffset);
    p.trimStart = num (v, "trimStart", p.trimStart);
    p.trimEnd = num (v, "trimEnd", p.trimEnd);
    p.fadeIn = num (v, "fadeIn", p.fadeIn);
    p.fadeOut = num (v, "fadeOut", p.fadeOut);
    // Older projects had a shape: vertical is Reels 9:16, landscape YouTube 16:9. Neither: the source's own shape.
    auto shape = v.getProperty ("shape", {}).toString();
    auto orientation = v.getProperty ("orientation", shape == "vertical" ? "portrait"
                                                   : shape == "landscape" ? "landscape"
                                                   : p.info.width >= p.info.height ? "landscape" : "portrait").toString();
    p.orientation = orientation == "portrait" ? Orientation::portrait : Orientation::landscape;
    p.format = v.getProperty ("format", formatsFor (p.orientation, p.info).front().id).toString();
    p.framing = (float) num (v, "framing", p.framing);

    auto f = v.getProperty ("face", {});
    p.face.time = num (f, "time", p.face.time);
    p.face.x = (float) num (f, "x", 0);
    p.face.y = (float) num (f, "y", 0);

    auto l = v.getProperty ("look", {});
    if (l.hasProperty ("preset"))
        p.look.preset = l["preset"].toString();
    p.look.brightness = (float) num (l, "brightness", 0);
    p.look.contrast = (float) num (l, "contrast", 0);
    p.look.highlights = (float) num (l, "highlights", 0);
    p.look.shadows = (float) num (l, "shadows", 0);
    p.look.saturation = (float) num (l, "saturation", 0);
    p.look.warmth = (float) num (l, "warmth", 0);
    p.look.vignette = (float) num (l, "vignette", 0);
    p.look.tint = (float) num (l, "tint", 0);
    return p;
}

juce::File videoLibraryDir()
{
    return ProjectFolder::defaultSongsDir().getChildFile ("Video");
}

juce::Result saveProject (const VideoProject& p)
{
    if (! p.folder.createDirectory())
        return juce::Result::fail ("Couldn't make the folder " + p.folder.getFullPathName());

    juce::TemporaryFile temp (p.folder.getChildFile ("video.json"));

    if (! temp.getFile().replaceWithText (juce::JSON::toString (p.toVar())) || ! temp.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("Couldn't save the video project");

    return juce::Result::ok();
}

std::optional<VideoProject> loadProject (const juce::File& folder)
{
    auto file = folder.getChildFile ("video.json");

    if (! file.existsAsFile())
        return std::nullopt;

    return VideoProject::fromVar (juce::JSON::parse (file), folder);
}

juce::File newProjectFolder (const juce::String& name, const juce::File& library)
{
    auto base = ProjectFolder::sanitiseName (name);

    if (base.isEmpty())
        base = "Video";

    auto folder = library.getChildFile (base);

    for (int n = 2; folder.exists(); ++n)
        folder = library.getChildFile (base + " " + juce::String (n));

    return folder;
}

juce::Array<juce::File> recentProjects (int max, const juce::File& library)
{
    juce::Array<juce::File> found;

    for (auto& f : library.findChildFiles (juce::File::findDirectories, false))
        if (f.getChildFile ("video.json").existsAsFile())
            found.add (f);

    std::sort (found.begin(), found.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getChildFile ("video.json").getLastModificationTime() > b.getChildFile ("video.json").getLastModificationTime();
    });

    if (found.size() > max)
        found.removeRange (max, found.size() - max);

    return found;
}
}
