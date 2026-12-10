// Tests for the Luma-mu MIDI Editor plugin: the served page, project state, the
// DAW route, and (macOS) the external route against a fake Luma-mu on
// virtual MIDI ports.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>

#include "../Source/PluginProcessor.h"
#include "../Source/WebResources.h"

static int failures = 0;
#define CHECK(cond, what) do { if (cond) std::printf ("ok    %s\n", what); else { std::printf ("FAIL  %s\n", what); ++failures; } } while (0)

static juce::String text (const std::optional<WebResources::File>& f)
{
    return f ? juce::String::fromUTF8 ((const char*) f->data.data(), (int) f->data.size()) : juce::String();
}

static juce::MidiBuffer runBlock (LumaMidiProcessor& p, juce::MidiBuffer in)
{
    juce::AudioBuffer<float> audio (2, 64);
    audio.clear();
    p.processBlock (audio, in);
    return in;
}

static std::vector<juce::MidiMessage> messages (const juce::MidiBuffer& b)
{
    std::vector<juce::MidiMessage> v;
    for (const auto m : b) v.push_back (m.getMessage());
    return v;
}

static std::vector<std::vector<int>> drainEditor (LumaMidiProcessor& p)
{
    std::vector<std::vector<int>> v;
    p.drainToEditor ([&] (const uint8_t* d, int n) { v.push_back (std::vector<int> (d, d + n)); });
    return v;
}

static void testWebResources()
{
    const auto index = text (WebResources::get ("/", "{\"state\":null}"));
    const int host = index.indexOf ("juce_host.js"), state = index.indexOf ("juce_host_state.js"), lib = index.indexOf ("luma_midi.js\"");
    CHECK (index.contains ("Luma-mu MIDI Editor") && state >= 0 && host > state && lib > host,
           "index.html is served with juce_host_state.js and juce_host.js before luma_midi.js");
    CHECK (text (WebResources::get ("/juce_host_state.js", "{\"state\":\"x\"}")) == "window.LumaHostInit = {\"state\":\"x\"};\n",
           "juce_host_state.js carries the host data");
    CHECK (text (WebResources::get ("/juce_host.js", "")).contains ("requestMIDIAccess")
           && text (WebResources::get ("/luma_midi.js", "")).contains ("ReplyParser"), "juce_host.js and luma_midi.js are served");
    CHECK (! WebResources::get ("/nothing.js", "").has_value() && ! WebResources::get ("/../secret", "").has_value(),
           "unknown paths are not served");
}

static void testState()
{
    LumaMidiProcessor a;
    a.setEditorState ("{\"tab\":\"bass\"}");
    a.selectPort (LumaMidiProcessor::dawPortId);
    juce::MemoryBlock block;
    a.getStateInformation (block);

    LumaMidiProcessor b;
    b.setStateInformation (block.getData(), (int) block.getSize());
    CHECK (b.getEditorState() == "{\"tab\":\"bass\"}" && b.stateGeneration.load() == 1, "the editor state is saved in the project and restored");
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);   // the port is reopened asynchronously
    CHECK (b.getRoute() == LumaMidiProcessor::Route::daw, "the project's device (DAW track) is chosen again on load");
    CHECK (messages (runBlock (b, {})).empty(), "loading a project sends nothing");
}

static void testDawRoute()
{
    LumaMidiProcessor p;
    juce::MidiBuffer in;
    in.addEvent (juce::MidiMessage::noteOn (10, 60, (juce::uint8) 100), 3);
    auto out = messages (runBlock (p, in));
    CHECK (out.size() == 1 && out[0].isNoteOn(), "no device chosen: the track's MIDI passes through");

    p.selectPort (LumaMidiProcessor::dawPortId);
    const uint8_t cc[3] { 0xB9, 102, 90 };
    p.sendFromEditor (LumaMidiProcessor::dawPortId, cc, 3);
    in.clear();
    in.addEvent (juce::MidiMessage::noteOn (12, 48, (juce::uint8) 90), 5);
    in.addEvent (juce::MidiMessage::controllerEvent (16, 25, 40), 6);   // a CPU reply routed back to the track
    in.addEvent (juce::MidiMessage::controllerEvent (10, 73, 64), 7);   // automation
    out = messages (runBlock (p, in));
    bool hasEditorCc = false, hasNote = false, hasReply = false, hasAutomation = false;
    for (auto& m : out)
    {
        hasEditorCc |= m.isController() && m.getChannel() == 10 && m.getControllerNumber() == 102 && m.getControllerValue() == 90;
        hasNote |= m.isNoteOn() && m.getChannel() == 12;
        hasReply |= m.isController() && m.getControllerNumber() == 25;
        hasAutomation |= m.isController() && m.getControllerNumber() == 73;
    }
    CHECK (hasEditorCc, "DAW route: the editor's CC leaves on the plugin's MIDI output");
    CHECK (hasNote && hasAutomation, "DAW route: the track's notes and CCs pass through");
    CHECK (! hasReply, "DAW route: the Luma-mu's reply CCs are not passed back to it");
    const auto ed = drainEditor (p);
    bool edReply = false, edAutomation = false;
    for (auto& m : ed) { edReply |= m.size() == 3 && m[1] == 25 && m[2] == 40; edAutomation |= m.size() == 3 && m[1] == 73; }
    CHECK (edReply && edAutomation, "DAW route: replies and automation from the track reach the editor");
}

#if JUCE_MAC
// A fake Luma-mu: a virtual MIDI device pair named like one, recording what it receives
struct FakeLuma : juce::MidiInputCallback
{
    std::unique_ptr<juce::MidiInput> in;    // the plugin's output port
    std::unique_ptr<juce::MidiOutput> out;  // the plugin's input port
    juce::CriticalSection lock;
    std::vector<juce::MidiMessage> got;

    FakeLuma()
    {
        in = juce::MidiInput::createNewDevice ("Luma-mu MIDI Test", this);
        out = juce::MidiOutput::createNewDevice ("Luma-mu MIDI Test");
        if (in) in->start();
    }
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override
    {
        const juce::ScopedLock sl (lock);
        got.push_back (m);
        if (m.isController() && m.getChannel() == 16 && m.getControllerNumber() == 118)   // a CPU request
            out->sendMessageNow (juce::MidiMessage::controllerEvent (16, 25, 33));
    }
    bool received (std::function<bool (const juce::MidiMessage&)> pred, int ms = 1000)
    {
        for (int t = 0; t < ms; t += 5)
        {
            {
                const juce::ScopedLock sl (lock);
                for (auto& m : got) if (pred (m)) return true;
            }
            juce::Thread::sleep (5);
        }
        return false;
    }
};

static void testExternalRoute()
{
    FakeLuma fake;
    if (fake.in == nullptr || fake.out == nullptr)
    {
        std::printf ("skip  external route: no virtual MIDI ports\n");
        return;
    }
    LumaMidiProcessor p;
    juce::String id;
    // Let CoreMIDI publish the ports. On a machine without a MIDI session (the
    // CI's headless macOS runners) virtual ports are created but never listed:
    // then there is nothing to test the external route against.
    for (int t = 0; t < 2000 && id.isEmpty(); t += 50)
    {
        for (auto& port : p.listPorts()) if (port.name == "Luma-mu MIDI Test") id = port.id;
        if (id.isEmpty()) juce::Thread::sleep (50);
    }
    if (id.isEmpty())
    {
        std::printf ("skip  external route: this machine does not list virtual MIDI ports\n");
        return;
    }
    CHECK (id.isNotEmpty(), "the fake Luma-mu is listed as one device (output + input of the same name)");
    p.selectPort (id);
    CHECK (p.getRoute() == LumaMidiProcessor::Route::external && p.getPortStatus().isEmpty(), "external route: the port opens");

    const uint8_t req[3] { 0xBF, 118, 0 };
    p.sendFromEditor (id, req, 3);
    CHECK (fake.received ([] (auto& m) { return m.isController() && m.getControllerNumber() == 118; }), "external route: the editor's message reaches the port");

    bool reply = false;
    for (int t = 0; t < 200 && ! reply; ++t)
    {
        for (auto& m : drainEditor (p)) reply |= m.size() == 3 && m[0] == 0xBF && m[1] == 25 && m[2] == 33;
        juce::Thread::sleep (5);
    }
    CHECK (reply, "external route: the port's reply reaches the editor");

    juce::MidiBuffer in;
    in.addEvent (juce::MidiMessage::noteOn (11, 62, (juce::uint8) 100), 0);
    const auto out = messages (runBlock (p, in));
    CHECK (fake.received ([] (auto& m) { return m.isNoteOn() && m.getChannel() == 11 && m.getNoteNumber() == 62; }),
           "external route: the track's notes are played on the port");
    CHECK (out.empty(), "external route: nothing is sent to the DAW as well (no double notes)");

    p.selectPort ("");
    CHECK (p.getRoute() == LumaMidiProcessor::Route::none, "no device: the port is closed");
}
#endif

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    testWebResources();
    testState();
    testDawRoute();
#if JUCE_MAC
    testExternalRoute();
#endif
    std::printf (failures ? "\n%d CHECKS FAILED\n" : "\nall checks passed\n", failures);
    return failures ? 1 : 0;
}
