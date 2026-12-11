# Starter kit scripts

These scripts build the Campus starter kit (Spec 7): 26 sounds on 8 pads, a mix of trap and boom-bap, synthesised from scratch with numpy (oscillators, noise, envelopes, filters, our own saturation and old-sampler grit). No third-party samples are used, so the kit can be released under CC0.

    pip install numpy
    python render.py OUT_DIR            # kit WAVs + kit README + three demo loops
    python render.py OUT_DIR --no-demos # kit only

- `dsp.py`: the DSP building blocks and the 24-bit WAV writer.
- `kit.py`: one recipe per sound and the `KIT` list (pad, file, label, style). The first entry per pad is the default sound.
- `render.py`: renders the kit, writes the kit README (CC0 notice and sound list) and the demo loops.

Seeds are fixed, so a rebuild gives the same files. Output: 48 kHz, 24-bit WAV, mono except the keys pad; 808s tuned to C2, keys to C4.
