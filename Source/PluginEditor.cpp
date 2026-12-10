#include "PluginEditor.h"
#include "WebResources.h"

namespace
{
juce::WebBrowserComponent::Options browserOptions()
{
    using Options = juce::WebBrowserComponent::Options;
    auto options = Options {}
                       .withNativeIntegrationEnabled()
                       .withKeepPageLoadedWhenBrowserIsHidden();
#if JUCE_WINDOWS
    // WebView2 (Edge). Its profile goes to the temp folder: the folder next to
    // the DAW's program is often not writable.
    options = options.withBackend (Options::Backend::webview2)
                     .withWinWebView2Options (Options::WinWebView2 {}
                                                  .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory)
                                                                           .getChildFile ("Luma-mu MIDI Editor WebView2"))
                                                  .withStatusBarDisabled());
#endif
    return options;
}
} // namespace

LumaMidiEditor::LumaMidiEditor (LumaMidiProcessor& p)
    : AudioProcessorEditor (p), lumaProcessor (p), stateGeneration (p.stateGeneration.load())
{
    auto options = browserOptions()
        .withResourceProvider ([this] (const juce::String& path) -> std::optional<juce::WebBrowserComponent::Resource>
        {
            auto* init = new juce::DynamicObject();
            const auto state = lumaProcessor.getEditorState();
            init->setProperty ("state", state.isEmpty() ? juce::var() : juce::var (state));
            init->setProperty ("ports", portsVar());
            init->setProperty ("selected", lumaProcessor.getSelectedPortId());
            init->setProperty ("dawPort", LumaMidiProcessor::dawPortId);
            if (auto f = WebResources::get (path, juce::JSON::toString (juce::var (init), true)))
                return juce::WebBrowserComponent::Resource { std::move (f->data), f->mimeType };
            return std::nullopt;
        })
        // juce_host.js: a MIDI message from the page to the chosen device
        .withEventListener ("lumaSend", [this] (const juce::var& e)
        {
            const auto* data = e["data"].getArray();
            if (data == nullptr || data->size() < 1 || data->size() > 3)
                return;
            uint8_t bytes[3] {};
            for (int i = 0; i < data->size(); ++i)
                bytes[i] = (uint8_t) (int) (*data)[i];
            const auto before = lumaProcessor.getSelectedPortId();
            lumaProcessor.sendFromEditor (e["id"].toString(), bytes, data->size());
            if (lumaProcessor.getSelectedPortId() != before)
                emitPortStatus();
        })
        // The page listens on a device (its input): it is now the chosen one
        .withEventListener ("lumaListen", [this] (const juce::var& e)
        {
            lumaProcessor.selectPort (e["id"].toString());
            emitPortStatus();
        })
        .withEventListener ("lumaSaveState", [this] (const juce::var& e)
        {
            lumaProcessor.setEditorState (e["json"].toString());
        });

    browser = std::make_unique<juce::WebBrowserComponent> (options);
    addAndMakeVisible (*browser);
    browser->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());

    // Wide enough for the Drums tab's five sections (Body, Metal, Noise,
    // Effects, Output) in one row, next to the always-visible scroll bar,
    // and tall enough to show every tab's controls down to the keyboard.
    // Never larger than the screen.
    constexpr int defaultWidth = 1480, defaultHeight = 951;
    int width = defaultWidth, height = defaultHeight;
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        width = juce::jmin (defaultWidth, display->userArea.getWidth() - 40);
        height = juce::jmin (defaultHeight, display->userArea.getHeight() - 80);   // room for the host's window title and toolbar
    }
    setResizable (true, true);
    setResizeLimits (420, 360, 2400, 2400);
    setSize (juce::jmax (420, width), juce::jmax (360, height));
    lastPorts = juce::JSON::toString (portsVar(), true);
    startTimerHz (60);
}

LumaMidiEditor::~LumaMidiEditor()
{
    stopTimer();
}

void LumaMidiEditor::resized()
{
    browser->setBounds (getLocalBounds());
}

juce::var LumaMidiEditor::portsVar() const
{
    juce::Array<juce::var> list;
    for (const auto& p : lumaProcessor.listPorts())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", p.id);
        o->setProperty ("name", p.name);
        list.add (juce::var (o));
    }
    return list;
}

void LumaMidiEditor::emitPortStatus()
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("selected", lumaProcessor.getSelectedPortId());
    o->setProperty ("error", lumaProcessor.getPortStatus());
    browser->emitEventIfBrowserIsVisible ("lumaStatus", juce::var (o));
}

void LumaMidiEditor::timerCallback()
{
    // The Luma-mu's replies and the track's MIDI, in batches
    juce::Array<juce::var> messages;
    lumaProcessor.drainToEditor ([&] (const uint8_t* d, int n)
    {
        juce::Array<juce::var> m;
        for (int i = 0; i < n; ++i)
            m.add ((int) d[i]);
        messages.add (m);
    });
    if (! messages.isEmpty())
        browser->emitEventIfBrowserIsVisible ("lumaMidiIn", messages);

    if (++tick % 60 == 0)
    {
        // Devices plugged in or out
        const auto ports = portsVar();
        const auto text = juce::JSON::toString (ports, true);
        if (text != lastPorts)
        {
            lastPorts = text;
            browser->emitEventIfBrowserIsVisible ("lumaPorts", ports);
        }
    }

    // The host restored a project while the window was open: show its state
    if (lumaProcessor.stateGeneration.load() != stateGeneration)
    {
        stateGeneration = lumaProcessor.stateGeneration.load();
        browser->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
    }
}
