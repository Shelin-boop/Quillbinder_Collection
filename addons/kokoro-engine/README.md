# The package "Kokoro Engine" (0.100.0, item 141)

`libqbkokoro` (`engines/kokoro`, interface `src/tools/QbKokoro.h`) with espeak-ng (GPL-3.0-or-later, built static into it by
`tools/get-espeak.sh`, English and German data only: `engine/espeak-ng-data`) and **its own copy of ONNX Runtime** (the same pack as the
Handwriting Engine, `tools/get-onnxruntime.sh`). Installed from the settings page of Read Aloud, never by default. The program opens
`engine/lib/libqbkokoro.so.1` with QLibrary (`core/KokoroEngine.h`); there is no link-time dependency.

Why a package of its own and not the Handwriting Engine: that package holds ONNX Runtime alone and is the engine of another function;
Kokoro needs a wrapper of ours, espeak-ng and its data, and must install without the handwriting function. The cost is one more copy of
ONNX Runtime (about 20 MB) for a writer who uses both; libqbkokoro falls back to the Handwriting Engine's copy when its own is not
there (`ai::kokoroOnnxRuntime()`).

`stage.sh` leaves the package out with a message while libqbkokoro (built when the static espeak-ng is there at configure time) or
ONNX Runtime is missing. `tools/check-engine-package.py` checks a finished package.
