#pragma once

#include "TestHelpers.h"

namespace ts::test
{
/** A pretend plugin: delays audio by a fixed number of samples (its reported latency) and scales
    it by a saved "gain" parameter. */
class FakePluginInstance : public juce::AudioPluginInstance
{
public:
    FakePluginInstance (juce::String n, int latencySamples)
        : juce::AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                      .withOutput ("Out", juce::AudioChannelSet::stereo())),
          name (std::move (n)), latency (latencySamples)
    {
        setLatencySamples (latency);
    }

    const juce::String getName() const override             { return name; }
    void fillInPluginDescription (juce::PluginDescription& d) const override
    {
        d.name = name; d.pluginFormatName = "Fake"; d.manufacturerName = "Test Co"; d.category = "Effect";
        d.numInputChannels = 2; d.numOutputChannels = 2;
    }
    void prepareToPlay (double, int) override
    {
        for (auto& l : lines) { l.assign ((size_t) latency + 1, 0.0f); }
        pos = 0;
    }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        auto g = gain.load();
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            for (int ch = 0; ch < juce::jmin (2, b.getNumChannels()); ++ch)
            {
                auto& line = lines[(size_t) ch];
                if (latency == 0) { b.setSample (ch, i, b.getSample (ch, i) * g); continue; }
                auto out = line[(size_t) pos];
                line[(size_t) pos] = b.getSample (ch, i);
                b.setSample (ch, i, out * g);
            }
            if (latency > 0) pos = (pos + 1) % latency;
        }
    }
    double getTailLengthSeconds() const override            { return 0.0; }
    bool acceptsMidi() const override                       { return false; }
    bool producesMidi() const override                      { return false; }
    juce::AudioProcessorEditor* createEditor() override      { return nullptr; }
    bool hasEditor() const override                         { return false; }
    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override                   {}
    const juce::String getProgramName (int) override        { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& m) override { juce::MemoryOutputStream (m, false).writeFloat (gain.load()); }
    void setStateInformation (const void* data, int size) override
    {
        if (size >= 4) gain = juce::MemoryInputStream (data, (size_t) size, false).readFloat();
    }

    std::atomic<float> gain { 1.0f };   // saved with the plugin's state

private:
    juce::String name;
    int latency;
    std::array<std::vector<float>, 2> lines;
    int pos = 0;
};

/** Plugins are "*.fakeplugin" text files, one line per plugin: "effect <name> <latency>",
    "instrument <name>", or "fail" (scanning finds nothing, like a plugin that crashes). */
class FakePluginFormat : public juce::AudioPluginFormat
{
public:
    static inline std::map<juce::String, int> scansOf;   // file -> times scanned

    juce::String getName() const override { return "Fake"; }

    void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>& results, const juce::String& id) override
    {
        ++scansOf[id];

        for (auto& line : juce::StringArray::fromLines (juce::File (id).loadFileAsString()))
        {
            auto words = juce::StringArray::fromTokens (line, " ", {});

            if (words.size() < 2 || (words[0] != "effect" && words[0] != "instrument" && words[0] != "generator"))
                continue;

            auto d = std::make_unique<juce::PluginDescription>();
            d->name = words.joinIntoString (" ", 1, words[0] == "effect" ? words.size() - 2 : words.size() - 1);
            d->pluginFormatName = getName();
            d->manufacturerName = "Test Co";
            d->category = words[0] == "effect" ? "Effect" : words[0] == "generator" ? "Generator" : "Synth";
            d->isInstrument = words[0] == "instrument";
            d->fileOrIdentifier = id;
            d->uniqueId = d->deprecatedUid = (int) d->name.hashCode();
            d->numInputChannels = words[0] == "effect" ? 2 : 0;   // instruments and generators make sound from nothing
            d->numOutputChannels = 2;
            d->lastFileModTime = juce::File (id).getLastModificationTime();
            results.add (d.release());
        }
    }

    bool fileMightContainThisPluginType (const juce::String& f) override  { return juce::File (f).hasFileExtension ("fakeplugin"); }
    juce::String getNameOfPluginFromIdentifier (const juce::String& f) override { return juce::File (f).getFileNameWithoutExtension(); }
    bool pluginNeedsRescanning (const juce::PluginDescription&) override  { return false; }
    bool doesPluginStillExist (const juce::PluginDescription& d) override { return juce::File (d.fileOrIdentifier).existsAsFile(); }
    bool canScanForPlugins() const override                               { return true; }
    bool isTrivialToScan() const override                                 { return false; }
    juce::FileSearchPath getDefaultLocationsToSearch() override          { return {}; }
    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }

    juce::StringArray searchPathsForPlugins (const juce::FileSearchPath& paths, bool recursive, bool) override
    {
        juce::StringArray out;
        for (int i = 0; i < paths.getNumPaths(); ++i)
            for (auto& f : paths[i].findChildFiles (juce::File::findFiles, recursive, "*.fakeplugin"))
                out.add (f.getFullPathName());
        return out;
    }

    void createPluginInstance (const juce::PluginDescription& d, double rate, int block, PluginCreationCallback callback) override
    {
        for (auto& line : juce::StringArray::fromLines (juce::File (d.fileOrIdentifier).loadFileAsString()))
        {
            auto words = juce::StringArray::fromTokens (line, " ", {});

            if (words.size() >= 3 && words[0] == "effect" && words.joinIntoString (" ", 1, words.size() - 2) == d.name)
            {
                auto p = std::make_unique<FakePluginInstance> (d.name, words[words.size() - 1].getIntValue());
                p->prepareToPlay (rate, block);
                callback (std::move (p), {});
                return;
            }
        }

        callback (nullptr, "not installed");
    }
};

/** Registers the fake format with the test engine (once). */
inline void useFakePlugins()
{
    static bool done = false;
    if (! done)
    {
        engine().getPluginManager().pluginFormatManager.addFormat (new FakePluginFormat());
        done = true;
    }
}
}
