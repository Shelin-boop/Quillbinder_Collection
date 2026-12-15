#pragma once
// Android 0.106.0 (items 340, 342): what LD_PRELOAD does on Linux and an import table's patch on Windows, for an app: the calls of the app's
// own libraries and Qt's (those in the app's folder, not Android's) to a function of the C library are sent to a function of the test
// instead, by writing its address into their call tables (the PLT's entries and the global offset table's, R_*_JUMP_SLOT and
// R_*_GLOB_DAT). Written for this test only, after the ELF format's own description; no code of other projects.

namespace plthook {

struct Hook {
    const char *name;   // the C library's function ("open")
    void *function;     // the test's function that takes its calls
};

// puts the hooks into every library loaded now; called again after a library was loaded later (dlopen), it does that one too. Returns
// how many call table entries now lead to a hook.
int install(const Hook *hooks, int count);

} // namespace plthook
