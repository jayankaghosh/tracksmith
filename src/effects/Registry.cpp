#include "Registry.h"

#if ! JUCE_ANDROID   // the Android app has no Tracktion: it runs the processors itself
 #include "Effect.h"
#endif

namespace ts::effects
{
std::vector<EffectInfo> coreEffects();
std::vector<EffectInfo> moreEffects();
std::vector<ChainPreset> chainPresets();

const std::vector<EffectInfo>& catalogue()
{
    static const std::vector<EffectInfo> list = []
    {
        auto all = coreEffects();
        auto more = moreEffects();
        all.insert (all.end(), std::make_move_iterator (more.begin()), std::make_move_iterator (more.end()));

        // Browser order: by category, then as listed.
        auto order = categories();
        std::stable_sort (all.begin(), all.end(), [&] (const EffectInfo& a, const EffectInfo& b)
                          { return order.indexOf (a.category) < order.indexOf (b.category); });
        return all;
    }();

    return list;
}

const EffectInfo* find (const juce::String& id)
{
    for (auto& e : catalogue())
        if (e.id == id)
            return &e;

    return nullptr;
}

const std::vector<ChainPreset>& chains()
{
    static const std::vector<ChainPreset> list = chainPresets();
    return list;
}

juce::StringArray categories()
{
    return { "Space", "Tone", "Dynamics", "Modulation", "Drive & Amp", "Pitch & Utility" };
}

#if ! JUCE_ANDROID
//==============================================================================
// Tracktion creates plugins by a static type name, so each effect gets its own small class.
namespace
{
    // Tracktion has its own "reverb", "compressor" etc., so ours are named "tracksmith.<id>".
    constexpr const char* effectIds[] = {
        "tracksmith.reverb", "tracksmith.delay", "tracksmith.eq", "tracksmith.compressor", "tracksmith.limiter",
        "tracksmith.gate", "tracksmith.deesser", "tracksmith.chorus", "tracksmith.overdrive", "tracksmith.amp",
        "tracksmith.tape", "tracksmith.utility", "tracksmith.convolution", "tracksmith.pingpong", "tracksmith.tapeecho",
        "tracksmith.tilt", "tracksmith.filter", "tracksmith.autowah", "tracksmith.transient", "tracksmith.multiband",
        "tracksmith.flanger", "tracksmith.phaser", "tracksmith.tremolo", "tracksmith.vibrato", "tracksmith.rotary",
        "tracksmith.widener", "tracksmith.distortion", "tracksmith.bitcrusher", "tracksmith.pitch", "tracksmith.denoise",
        "tracksmith.autotune"
    };

    template <size_t Index>
    struct EffectPlugin : Effect
    {
        static constexpr const char* xmlTypeName = effectIds[Index];
        static const char* getPluginName() { return effectIds[Index]; }
        explicit EffectPlugin (te::PluginCreationInfo info) : Effect (info, juce::String (effectIds[Index]).fromFirstOccurrenceOf (".", false, false)) {}
    };

    template <size_t... Is>
    void registerEach (te::Engine& engine, std::index_sequence<Is...>)
    {
        auto add = [&] (auto tag)
        {
            using Plugin = EffectPlugin<decltype (tag)::value>;

            if (find (juce::String (Plugin::xmlTypeName).fromFirstOccurrenceOf (".", false, false)) != nullptr)
                engine.getPluginManager().createBuiltInType<Plugin>();
        };

        (add (std::integral_constant<size_t, Is>{}), ...);
    }
}

juce::String pluginTypeFor (const juce::String& effectId)
{
    return "tracksmith." + effectId;
}

void registerAll (te::Engine& engine)
{
    registerEach (engine, std::make_index_sequence<std::size (effectIds)>{});
}
#endif
}
