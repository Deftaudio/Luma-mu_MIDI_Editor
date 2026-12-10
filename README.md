# Luma-mu MIDI Editor (Deftaudio)

The editor for the **Luma-mu MIDI firmware** (the PicoROM firmware that makes the Luma-mu a USB MIDI sound module) as a **VST3 / AU plugin and a standalone app**, for **macOS and Windows**. It shows the same page as the firmware's web editor, with the same tabs, presets, library, CPU monitor and keyboard. The plugin makes no sound.

![Luma-mu MIDI Editor: the Drums tab, in the standalone app](docs/screenshot.jpg)

**Downloads:** the [Releases](../../releases) page, with a macOS zip (AU, VST3, Standalone; universal) and a Windows zip (VST3, Standalone).

## Firmware

The editor needs a **PicoROM running the PicoROM MIDI firmware**. That firmware turns the Luma-mu into a USB MIDI sound module, and the editor sets up its sounds over MIDI. With a plain EPROM, or a PicoROM running the original PicoROM firmware or the PicoROM DAC firmware, the Luma-mu has no MIDI port, so there is nothing to edit.

**Firmware files:** the `.uf2` files for the PicoROM ROM, MIDI and DAC firmware are on GitHub: [Luma-mu firmware updates](https://github.com/Deftaudio/Luma/tree/main/Luma-mu).

**Installing it:** the PicoROM takes a new firmware in its update mode, where it shows up on the computer as a drive named **RPI-RP2**. Copy the `.uf2` onto that drive, and the PicoROM restarts by itself once the copy is done.

- **From the original PicoROM firmware or the PicoROM MIDI firmware:** use **PicoROM FW Update Mode** in Luma.tools (Luma-Mu mode, Advanced tab). It works over the PicoROM's USB serial port.
- **From the PicoROM DAC firmware:** it is a USB audio device with no serial port, so use the Luma-mu's voice knob right after power-on:
  1. Unplug the PicoROM's USB cable. Set the voice knob to **0** and turn on the Eurorack system.
  2. Within **3 seconds**, turn the knob **0 → 7 → 0 → 7 → 5** and leave it on 5.
  3. After a moment on 5, both LEDs light: the PicoROM is in firmware update mode. Plug the USB cable in, and the RPI-RP2 drive appears.

  The USB cable must be unplugged when the rack powers on: USB keeps the PicoROM powered while the rack is off, so turning the rack on is then not a power-on and the 3 seconds never start. Only the knob's turning points count, not the numbers it passes on the way. If you don't copy a file, the next power-on starts the DAC firmware as before. DAC firmware from before this gesture still needs the **USB** and **GND** pads next to the RP2040 jumpered while powering on.

The bank stored on the PicoROM may be lost when you change its firmware: save it first (Save Bank or Save ROM in Luma.tools).

## Two ways to reach the Luma-mu

The editor's **Device** menu lists the computer's MIDI ports, plus **Luma-mu via DAW track**, which is listed last.

| Device | Editor → Luma-mu | Luma-mu → editor (replies) | The track's MIDI (notes, automation) |
| --- | --- | --- | --- |
| **A port** (e.g. *Luma-mu MIDI*) | The plugin opens the port itself | From the same port | Played on the port by the plugin. Nothing goes to the plugin's MIDI output, so notes are never doubled. |
| **Luma-mu via DAW track** | The plugin's MIDI output, mixed with the track's MIDI | The track's MIDI input, routed there by the DAW | Passed through to the plugin's MIDI output. The Luma-mu's reply CCs (20–27) are not passed back to it. |

**Which device is picked:**
- At start, the device the project used.
- Otherwise the first connected *Luma-mu MIDI* port.
- With no Luma-mu port, the DAW track.

**Editor follows the track:** in both cases the track's CCs reach the editor, so its controls follow automation. The update happens in place, so a slider you are dragging stays put.

**Using the DAW track:**
- **Out:** route the track's MIDI output to the Luma-mu.
- **Replies:** for reading, the library and the CPU report, route the Luma-mu's MIDI input to the track.
- **Hosts:** Reaper, Bitwig, Cubase and FL Studio route plugin MIDI output. **Ableton Live and Logic do not**, so use the port there.

## In the project

**Saved with the project:**
- The editor's state, which the web page keeps in the browser.
- The chosen device.

**Loading a project:**
- It reopens that device if it is connected.
- It never sends anything to the Luma-mu. *Send all* or a preset does that when you choose.
- If the DAW loads a project while the window is open, the page reloads to show it.

## How it is built

- **Plugin:** JUCE 8 (AGPLv3, like Luma-1 State and LM-1 FSK Sync). An instrument plugin, so it fits every DAW (Ableton Live has no slot for MIDI-only plugins), with MIDI in and out.
- **Page:** a `WebBrowserComponent`: WebKit on macOS, WebView2 (Edge, linked statically) on Windows.
- **Embedded files:** `editor/index.html`, `editor/luma_midi.js` and `web/juce_host.js`. The two `editor/` files are the firmware's web editor, copied with `tools/sync_editor.sh` (see below).
  - `WebResources.cpp` serves the page with `juce_host_state.js` (the saved state and the ports) and `juce_host.js` added before `luma_midi.js`.
  - `juce_host.js` gives the page `navigator.requestMIDIAccess` and `window.LumaHost` (the project storage) on top of the plugin, so the page itself barely knows it is in a plugin.
- **Threads:**
  - The audio thread only uses lock-free queues.
  - A small thread plays the track's MIDI on the port.
  - Port replies and track MIDI reach the page 60 times a second.
  - The ports are checked for hot-plugging once a second.
- **Windows:** usually only one program can open a MIDI port. If the DAW or Luma.tools holds the Luma-mu, the editor says it could not open it. Use the DAW track, or free the port. The web view keeps its profile in the temp folder.

## Building

macOS, with a local JUCE 8:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR=/Applications/JUCE -DLUMA_COPY_PLUGINS=OFF
cmake --build build
```

- **Output:** `build/LumaMuEditor_artefacts/Release/{AU,VST3,Standalone}`, universal (arm64 + x86_64).
- **Where JUCE comes from:** `-DJUCE_DIR` if given, else a clone in `deps/JUCE` (as the CI makes: `git clone --depth 1 --branch 8.0.17-security https://github.com/juce-framework/JUCE.git deps/JUCE`), else CMake downloads that same version.
- **Installing:** with `LUMA_COPY_PLUGINS=ON` (the default), the build also copies the AU and VST3 into your plug-in folders.
- **Windows:** first install the WebView2 SDK, which JUCE links. This is the same PowerShell step as in the workflow:
  - `Register-PackageSource -ProviderName NuGet -Name nugetRepository -Location https://www.nuget.org/api/v2 -Force -Trusted`
  - `Install-Package Microsoft.Web.WebView2 -Scope CurrentUser -RequiredVersion 1.0.1901.177 -Source nugetRepository -Force`

  Then run the same two `cmake` commands, without `-G Ninja`.

## Releases

The **Build** workflow (`.github/workflows/build.yml`) runs on every push, on macOS (`macos-15-intel`) and Windows (`windows-2022`).
- **Each run:** builds, runs the tests, and uploads the plugins as artifacts. The macOS bundles are ad-hoc signed so Apple Silicon loads them.
- **A tag `v*`** (e.g. `git tag v1.0 && git push origin v1.0`) also publishes a GitHub Release titled *Luma-mu MIDI Editor v1.0*, with `Luma-mu-MIDI-Editor-macOS-v1.0.zip` and `Luma-mu-MIDI-Editor-Windows-v1.0.zip`.

## The editor page

`editor/index.html` and `editor/luma_midi.js` belong to the Luma-mu MIDI firmware, which keeps its parameter tables in step with them (its `test/check_web.sh`). After changing them there, run `tools/sync_editor.sh [path/to/Luma_MIDI_firmware]` here and commit. It copies the two files and says which changed.

## Tests

`build/LumaMuEditorTests_artefacts/Release/LumaMuEditorTests` (or `ctest --test-dir build`) checks:
- **Served page:** the host scripts are added and the files are served; nothing else is.
- **Project state:** saved and restored, the device is chosen again, and loading sends nothing.
- **DAW route:** the editor's messages go out, the track passes through, reply CCs are filtered, and replies and automation reach the editor.
- **External route** (macOS), against a fake Luma-mu on virtual CoreMIDI ports: it is listed as one device, opens, the editor's messages reach it, its replies come back, the track's notes are played on it, and nothing is doubled to the DAW.

`Tests/shim_test.html` checks `juce_host.js` with the real page in a browser and a fake JUCE backend. Serve this folder (`python3 -m http.server`) and open `/Tests/shim_test.html`; the steps are run from the browser console through `window.shim`.

## Licence

AGPLv3 (see `LICENSE` and `COPYING`), as JUCE is used under its AGPLv3 licence. The editor page in `editor/` is also available on its own under the BSD 2-Clause licence, with the Luma-mu MIDI firmware.
