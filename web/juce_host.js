// Luma-mu MIDI Editor plugin: what the editor page (editor/index.html) gets from the
// browser on the web, provided by the plugin instead.
//
//   navigator.requestMIDIAccess  the plugin's devices: the computer's MIDI
//                                ports, plus "Luma-mu via DAW track" (the
//                                plugin's own MIDI in / out on the DAW track)
//   window.LumaHost              the editor's state, saved in the DAW project
//
// Bridge (JUCE WebBrowserComponent native integration):
//   page -> plugin   lumaSend {id, data}, lumaListen {id}, lumaSaveState {json}
//   plugin -> page   lumaMidiIn [[bytes], ...], lumaPorts [{id, name}], lumaStatus {selected, error}
(function () {
  'use strict';
  const init = window.LumaHostInit || { state: null, ports: [], selected: '', dawPort: 'daw' };
  const backend = window.__JUCE__ && window.__JUCE__.backend;
  if (!backend) return;   // not inside the plugin
  const emit = (name, payload) => backend.emitEvent(name, payload);

  window.LumaHost = {
    isPlugin: true,
    state: init.state,                       // JSON text or null
    save(json) { emit('lumaSaveState', { json }); },
    dawPort: init.dawPort,
    selected: init.selected,                 // the device the project used
  };

  // One output and one input per device, both with the device's id
  let activeInput = null;
  function makeOutput(d) {
    return { id: d.id, name: d.name, type: 'output', send(data) { emit('lumaSend', { id: d.id, data: Array.from(data) }); } };
  }
  function makeInput(d) {
    let handler = null;
    return {
      id: d.id, name: d.name, type: 'input',
      get onmidimessage() { return handler; },
      set onmidimessage(fn) {
        handler = fn;
        if (fn) { activeInput = this; emit('lumaListen', { id: d.id }); }
        else if (activeInput === this) activeInput = null;
      },
    };
  }

  const access = { outputs: new Map(), inputs: new Map(), onstatechange: null, sysexEnabled: false };
  function setPorts(list) {
    const keep = new Set(list.map(d => d.id));
    for (const id of [...access.outputs.keys()]) if (!keep.has(id)) { access.outputs.delete(id); access.inputs.delete(id); }
    for (const d of list) {
      if (!access.outputs.has(d.id)) {
        access.outputs.set(d.id, makeOutput(d));
        access.inputs.set(d.id, makeInput(d));
      }
    }
  }
  setPorts(init.ports || []);

  Object.defineProperty(navigator, 'requestMIDIAccess', {
    configurable: true,
    value: () => Promise.resolve(access),
  });

  backend.addEventListener('lumaMidiIn', (messages) => {
    const h = activeInput && activeInput.onmidimessage;
    if (!h) return;
    for (const m of messages) h({ data: Uint8Array.from(m), timeStamp: performance.now() });
  });
  backend.addEventListener('lumaPorts', (list) => {
    setPorts(list);
    if (access.onstatechange) access.onstatechange({ port: null });
  });
  backend.addEventListener('lumaStatus', (status) => {
    window.dispatchEvent(new CustomEvent('lumahoststatus', { detail: status }));
  });
})();
