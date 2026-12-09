#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

#include "PluginProcessor.h"

// The editor window: a web view showing the same page as editor/index.html,
// served from inside the plugin. juce_host.js replaces the browser's Web MIDI
// and storage with this plugin (see WebResources.cpp for the served files).
class LumaMidiEditor : public juce::AudioProcessorEditor,
                       private juce::Timer
{
public:
    explicit LumaMidiEditor (LumaMidiProcessor&);
    ~LumaMidiEditor() override;

    void resized() override;

private:
    void timerCallback() override;
    juce::var portsVar() const;
    void emitPortStatus();

    LumaMidiProcessor& lumaProcessor;
    std::unique_ptr<juce::WebBrowserComponent> browser;
    juce::String lastPorts;
    int stateGeneration = 0;
    int tick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LumaMidiEditor)
};
