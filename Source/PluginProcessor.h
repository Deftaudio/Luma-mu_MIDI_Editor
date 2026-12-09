#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>

#include "MidiFifo.h"

// Luma-mu MIDI Editor: the Luma-mu MIDI firmware's editor (editor/index.html) as a
// plugin. It makes no sound. The editor talks to the Luma-mu one of two ways,
// chosen in its Device menu:
//
//   External port  the plugin opens the Luma-mu's USB MIDI port itself. The
//                  editor's messages and the track's MIDI (notes, automation)
//                  go to that port; its replies come back to the editor.
//   DAW track      the editor's messages leave through the plugin's MIDI
//                  output, mixed with the track's MIDI (passed through), and
//                  replies that the DAW routes to the track reach the editor.
//
// In both cases the track's CCs also reach the editor, so its controls follow
// automation. The editor's state and the chosen port are kept in the project.
class LumaMidiProcessor : public juce::AudioProcessor,
                          private juce::MidiInputCallback,
                          private juce::Thread,
                          private juce::AsyncUpdater
{
public:
    static constexpr const char* dawPortId = "daw";
    static constexpr const char* dawPortName = "Luma-mu via DAW track";

    LumaMidiProcessor();
    ~LumaMidiProcessor() override;

    //==============================================================================
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    // Called by the editor (message thread)
    struct Port { juce::String id, name; };
    std::vector<Port> listPorts() const;          // devices: an output with the input of the same name
    void selectPort (const juce::String& id);     // "daw", an output identifier, or "" for none
    juce::String getSelectedPortId() const;
    void sendFromEditor (const juce::String& portId, const uint8_t* data, int size);
    // Messages for the editor: replies from the port and the track's MIDI
    template <typename Fn> void drainToEditor (Fn&& fn) { fromDaw.drain (fn); fromPort.drain (fn); }

    juce::String getEditorState() const;
    void setEditorState (const juce::String& json);
    // Incremented when the host restores a project, so an open editor reloads
    std::atomic<int> stateGeneration { 0 };

    juce::String getPortStatus() const;           // "" or why the port could not be opened

    // For tests: what a port-less route would do
    enum class Route { none, daw, external };
    Route getRoute() const { return route.load(); }

private:
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void run() override;   // sends the track's MIDI to the external port
    void handleAsyncUpdate() override { reopenSavedPort(); }
    void openExternal (const juce::String& outputId);
    void closeExternal();
    void reopenSavedPort();

    std::atomic<Route> route { Route::none };

    mutable juce::CriticalSection portLock;       // extOut / extIn / port names
    std::unique_ptr<juce::MidiOutput> extOut;
    std::unique_ptr<juce::MidiInput> extIn;
    juce::String selectedId, selectedName, portStatus;

    MidiFifo<1024> editorToDaw;   // message thread -> audio thread (DAW route)
    MidiFifo<1024> dawToPort;     // audio thread -> sender thread (external route)
    MidiFifo<2048> fromDaw;       // audio thread -> editor
    MidiFifo<2048> fromPort;      // MIDI input thread -> editor

    mutable juce::CriticalSection stateLock;
    juce::String editorState;     // the editor's JSON (its localStorage on the web)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LumaMidiProcessor)
};
