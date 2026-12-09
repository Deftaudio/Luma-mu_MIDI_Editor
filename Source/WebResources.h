#pragma once

#include <juce_core/juce_core.h>

#include <optional>
#include <vector>

// The editor page served to the web view. Kept apart from the editor window
// so the tests can check what is served without a web view.
namespace WebResources
{
struct File
{
    std::vector<std::byte> data;
    juce::String mimeType;
};

// path: as the web view asks for it ("/", "/luma_midi.js", ...).
// hostInit: the JSON that juce_host_state.js hands to juce_host.js (state, ports).
std::optional<File> get (const juce::String& path, const juce::String& hostInit);

// index.html with the plugin's scripts added before luma_midi.js
juce::String pluginIndexHtml();
} // namespace WebResources
