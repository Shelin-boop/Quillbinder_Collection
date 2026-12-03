#pragma once
// Reads the voices of Kokoro: a NumPy .npz file (a zip whose entries are stored, not compressed, one <name>.npy per voice).
// Each array is float32 and holds N rows of 256 values (kokoro-onnx's files: 510 x 1 x 256).
#include <string>
#include <vector>

namespace qbkokoro {

struct Voice {
    std::string name;
    std::vector<float> rows;   // N * 256
    int count() const { return int(rows.size() / 256); }
};

// false with *error set; a compressed entry or a dtype other than little-endian float32 is refused
bool readVoices(const std::string &path, std::vector<Voice> *out, std::string *error);

// the same from memory (the checks)
bool readVoicesFromMemory(const std::string &bytes, std::vector<Voice> *out, std::string *error);

} // namespace qbkokoro
