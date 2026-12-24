# The core of Quillbinder Translation Server, for the suite v1100t only

`ServerCore.cpp`, `ServerCore.h` and `Worker.h` are copied unchanged from the Linux line (`translation-server/src`). The server itself, with its
window and its model, is a program of its own and is built there. The suite `v1100t` needs a counterpart to test Quillbinder's side of the
connection (`src/core/translation`): it talks to this core over the loopback interface, with a stand-in for the model.

Copy the three files again when they change there. Nothing of this folder is in the program.
