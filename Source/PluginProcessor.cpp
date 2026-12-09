#include "PluginProcessor.h"
#if ! LUMA_NO_EDITOR
 #include "PluginEditor.h"
#endif

namespace
{
// The Luma-mu's reply CCs (synth.h CC_R_*): never passed through to the
// Luma-mu again on the DAW route (it ignores them anyway).
bool isReplyCc (const juce::MidiMessage& m)
{
    return m.isController() && m.getControllerNumber() >= 20 && m.getControllerNumber() <= 27;
}
} // namespace

LumaMidiProcessor::LumaMidiProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      Thread ("Luma-mu MIDI out")
{
    startThread (Thread::Priority::high);
}

LumaMidiProcessor::~LumaMidiProcessor()
{
    cancelPendingUpdate();
    stopThread (1000);
    closeExternal();
}

//==============================================================================
void LumaMidiProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    audio.clear();   // the plugin makes no sound

    const auto r = route.load();
    juce::MidiBuffer out;

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        fromDaw.push (m);                                   // the editor follows the track
        if (r == Route::external)
            dawToPort.push (m);                             // the sender thread plays it on the port
        else if (! (r == Route::daw && isReplyCc (m)))
            out.addEvent (m, meta.samplePosition);          // pass the track's MIDI through
    }

    if (r == Route::daw)
        editorToDaw.drain ([&] (const uint8_t* d, int n) { out.addEvent (d, n, 0); });

    midi.swapWith (out);
}

void LumaMidiProcessor::run()
{
    while (! threadShouldExit())
    {
        {
            const juce::ScopedLock sl (portLock);
            dawToPort.drain ([this] (const uint8_t* d, int n)
            {
                if (extOut != nullptr)
                    extOut->sendMessageNow (juce::MidiMessage (d, n));
            });
        }
        wait (1);
    }
}

void LumaMidiProcessor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    fromPort.push (m);
}

//==============================================================================
std::vector<LumaMidiProcessor::Port> LumaMidiProcessor::listPorts() const
{
    // A device is an output paired with the input of the same name; with
    // several devices of one name, the n-th output goes with the n-th input.
    std::vector<Port> ports;
    auto ins = juce::MidiInput::getAvailableDevices();
    for (const auto& o : juce::MidiOutput::getAvailableDevices())
    {
        for (int i = 0; i < ins.size(); ++i)
        {
            if (ins[i].name == o.name)
            {
                ports.push_back ({ o.identifier, o.name });
                ins.remove (i);
                break;
            }
        }
    }
    ports.push_back ({ dawPortId, dawPortName });
    return ports;
}

void LumaMidiProcessor::selectPort (const juce::String& id)
{
    const auto current = route.load();
    if (id.isNotEmpty() && id == getSelectedPortId()
        && (id == dawPortId ? current == Route::daw : current == Route::external))
        return;

    closeExternal();
    editorToDaw.clear();

    if (id == dawPortId)
    {
        const juce::ScopedLock sl (portLock);
        selectedId = dawPortId;
        selectedName = dawPortName;
        portStatus = {};
        route = Route::daw;
        return;
    }
    if (id.isEmpty())
    {
        const juce::ScopedLock sl (portLock);
        selectedId = selectedName = portStatus = {};
        route = Route::none;
        return;
    }
    openExternal (id);
}

void LumaMidiProcessor::openExternal (const juce::String& outputId)
{
    juce::String name;
    for (const auto& o : juce::MidiOutput::getAvailableDevices())
        if (o.identifier == outputId)
            name = o.name;

    auto out = juce::MidiOutput::openDevice (outputId);
    std::unique_ptr<juce::MidiInput> in;
    for (const auto& i : juce::MidiInput::getAvailableDevices())
    {
        if (i.name == name)
        {
            in = juce::MidiInput::openDevice (i.identifier, this);
            break;
        }
    }
    if (in != nullptr)
        in->start();

    const juce::ScopedLock sl (portLock);
    extOut = std::move (out);
    extIn = std::move (in);
    selectedId = outputId;
    selectedName = name;
    // On Windows a port is often held by one program only (the DAW, Luma.tools)
    portStatus = extOut == nullptr ? "Could not open " + (name.isEmpty() ? juce::String ("the port") : name)
                                         + ": another program may be using it."
                                   : juce::String();
    route = extOut != nullptr ? Route::external : Route::none;
}

void LumaMidiProcessor::closeExternal()
{
    std::unique_ptr<juce::MidiInput> in;
    std::unique_ptr<juce::MidiOutput> out;
    {
        const juce::ScopedLock sl (portLock);
        route = Route::none;
        in = std::move (extIn);
        out = std::move (extOut);
    }
    if (in != nullptr)
        in->stop();
    dawToPort.clear();
}

juce::String LumaMidiProcessor::getSelectedPortId() const
{
    const juce::ScopedLock sl (portLock);
    return selectedId;
}

juce::String LumaMidiProcessor::getPortStatus() const
{
    const juce::ScopedLock sl (portLock);
    return portStatus;
}

void LumaMidiProcessor::sendFromEditor (const juce::String& portId, const uint8_t* data, int size)
{
    if (portId != getSelectedPortId())
        selectPort (portId);

    if (route == Route::daw)
    {
        editorToDaw.pushBytes (data, size);
        return;
    }
    const juce::ScopedLock sl (portLock);
    if (extOut != nullptr && size >= 1 && size <= 3)
        extOut->sendMessageNow (juce::MidiMessage (data, size));
}

// A saved project names its port; reopen it if that device is connected now.
void LumaMidiProcessor::reopenSavedPort()
{
    juce::String name;
    {
        const juce::ScopedLock sl (portLock);
        name = selectedName;
    }
    if (name == dawPortName)
    {
        selectPort (dawPortId);
        return;
    }
    for (const auto& p : listPorts())
    {
        if (p.name == name && p.id != dawPortId)
        {
            selectPort (p.id);
            return;
        }
    }
}

//==============================================================================
juce::String LumaMidiProcessor::getEditorState() const
{
    const juce::ScopedLock sl (stateLock);
    return editorState;
}

void LumaMidiProcessor::setEditorState (const juce::String& json)
{
    const juce::ScopedLock sl (stateLock);
    editorState = json;
}

void LumaMidiProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree tree ("LumaMidiEditor");
    tree.setProperty ("version", 1, nullptr);
    tree.setProperty ("editorState", getEditorState(), nullptr);
    {
        const juce::ScopedLock sl (portLock);
        tree.setProperty ("port", selectedName, nullptr);
    }
    juce::MemoryOutputStream stream (dest, false);
    tree.writeToStream (stream);
}

void LumaMidiProcessor::setStateInformation (const void* data, int size)
{
    const auto tree = juce::ValueTree::readFromData (data, (size_t) size);
    if (! tree.hasType ("LumaMidiEditor"))
        return;
    setEditorState (tree.getProperty ("editorState").toString());
    {
        const juce::ScopedLock sl (portLock);
        selectedName = tree.getProperty ("port").toString();
    }
    ++stateGeneration;
    // Opening MIDI devices belongs on the message thread. Nothing is sent.
    triggerAsyncUpdate();
}

//==============================================================================
juce::AudioProcessorEditor* LumaMidiProcessor::createEditor()
{
#if LUMA_NO_EDITOR
    return nullptr;   // the tests have no web view
#else
    return new LumaMidiEditor (*this);
#endif
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LumaMidiProcessor();
}
