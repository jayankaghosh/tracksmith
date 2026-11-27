#include "ScanWorker.h"

namespace ts
{
namespace
{
    constexpr const char* commandLineUID = "PluginScan";   // what Tracktion's scanner launches us with

    juce::MemoryBlock encode (const juce::XmlElement& xml)
    {
        juce::MemoryOutputStream mo;
        xml.writeTo (mo, juce::XmlElement::TextFormat().withoutHeader().singleLine());
        return mo.getMemoryBlock();
    }

    class ScanWorker : public juce::ChildProcessWorker,
                       private juce::AsyncUpdater
    {
    public:
        explicit ScanWorker (juce::File log) : logFile (std::move (log))
        {
            juce::addDefaultFormatsToManager (formats);
        }

        void note (const juce::String& s)
        {
            if (logFile != juce::File())
                logFile.appendText (juce::Time::getCurrentTime().toString (false, true, true, true) + "  " + s + "\n");
        }

    private:
        void handleConnectionMade() override  { note ("connected"); }

        void handleConnectionLost() override
        {
            note ("connection lost: exiting");
            std::_Exit (0);   // no teardown: a plugin may still be running on the message thread
        }

        void handleMessageFromCoordinator (const juce::MemoryBlock& mb) override
        {
            if (auto xml = juce::parseXML (mb.toString()))
            {
                pending.add (xml.release());
                triggerAsyncUpdate();   // scan on the message thread, where plugins expect to be created
            }
        }

        void handleAsyncUpdate() override
        {
            while (pending.size() > 0)
                if (auto xml = std::unique_ptr<juce::XmlElement> (pending.removeAndReturn (0)))
                    if (xml->hasTagName ("SCAN"))
                        scan (xml->getIntAttribute ("id"), xml->getStringAttribute ("type"), xml->getStringAttribute ("file"));
        }

        void scan (int id, const juce::String& formatName, const juce::String& file)
        {
            note ("scanning " + formatName + " " + file);
            juce::XmlElement reply ("FOUND");
            reply.setAttribute ("id", id);

            for (auto* format : formats.getFormats())
                if (format->getName() == formatName)
                {
                    juce::OwnedArray<juce::PluginDescription> found;
                    format->findAllTypesForFile (found, file);

                    for (auto* d : found)
                        reply.addChildElement (d->createXml().release());

                    note ("found " + juce::String (found.size()));
                }

            auto sent = sendMessageToCoordinator (encode (reply));
            note (sent ? "replied" : "reply failed");
        }

        juce::File logFile;
        juce::AudioPluginFormatManager formats;
        juce::OwnedArray<juce::XmlElement, juce::CriticalSection> pending;
    };
}

bool isPluginScanWorkerCommandLine (const juce::String& commandLine)
{
    return commandLine.contains ("--" + juce::String (commandLineUID) + ":");
}

bool startPluginScanWorker (const juce::String& commandLine, const juce::File& logFile)
{
    if (! isPluginScanWorkerCommandLine (commandLine))
        return false;

    auto worker = std::make_unique<ScanWorker> (logFile);
    worker->note ("started: " + commandLine);

    if (! worker->initialiseFromCommandLine (commandLine, commandLineUID))
    {
        worker->note ("could not connect");
        return false;
    }

    worker.release();   // lives until the scanner disconnects, then the process exits
    return true;
}
}
