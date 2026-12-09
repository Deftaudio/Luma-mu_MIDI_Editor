#include "WebResources.h"

#include "BinaryData.h"

namespace WebResources
{
namespace
{
juce::String binaryText (const char* filename)
{
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        if (juce::String (BinaryData::originalFilenames[i]) == filename)
        {
            int size = 0;
            const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
            return juce::String::fromUTF8 (data, size);
        }
    }
    return {};
}

std::vector<std::byte> bytes (const juce::String& text)
{
    const auto utf8 = text.toRawUTF8();
    const auto n = text.getNumBytesAsUTF8();
    std::vector<std::byte> v (n);
    std::memcpy (v.data(), utf8, n);
    return v;
}
} // namespace

juce::String pluginIndexHtml()
{
    // The same page as the web version; the plugin's scripts go first, so
    // the page finds the plugin's Web MIDI and storage when it starts.
    const juce::String marker = "<script src=\"luma_midi.js\"></script>";
    auto html = binaryText ("index.html");
    jassert (html.contains (marker));
    return html.replace (marker, "<script src=\"juce_host_state.js\"></script>\n"
                                 "<script src=\"juce_host.js\"></script>\n" + marker);
}

std::optional<File> get (const juce::String& path, const juce::String& hostInit)
{
    if (path == "/" || path == "/index.html")
        return File { bytes (pluginIndexHtml()), "text/html" };
    if (path == "/juce_host_state.js")
        return File { bytes ("window.LumaHostInit = " + hostInit + ";\n"), "text/javascript" };
    if (path == "/luma_midi.js" || path == "/juce_host.js")
    {
        const auto text = binaryText (path.substring (1).toRawUTF8());
        if (text.isNotEmpty())
            return File { bytes (text), "text/javascript" };
    }
    return std::nullopt;
}
} // namespace WebResources
