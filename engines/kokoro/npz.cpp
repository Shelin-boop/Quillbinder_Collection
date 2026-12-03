#include "npz.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>

namespace qbkokoro {

namespace {

uint32_t le32(const std::string &b, size_t p) { return uint32_t(uint8_t(b[p])) | uint32_t(uint8_t(b[p + 1])) << 8 | uint32_t(uint8_t(b[p + 2])) << 16 | uint32_t(uint8_t(b[p + 3])) << 24; }
uint16_t le16(const std::string &b, size_t p) { return uint16_t(uint8_t(b[p]) | uint8_t(b[p + 1]) << 8); }

// one .npy array: float32, the product of its shape is a multiple of 256
bool parseNpy(const std::string &name, const std::string &b, size_t start, size_t size, Voice *v, std::string *error)
{
    auto fail = [&](const std::string &why) {
        *error = "voice " + name + ": " + why;
        return false;
    };
    if (size < 12 || b.compare(start, 6, "\x93NUMPY") != 0)
        return fail("not a NumPy array");
    const int major = uint8_t(b[start + 6]);
    size_t headerLen, headerAt;
    if (major == 1) {
        headerLen = le16(b, start + 8);
        headerAt = start + 10;
    } else {
        headerLen = le32(b, start + 8);
        headerAt = start + 12;
    }
    if (headerAt + headerLen > start + size)
        return fail("the array's header is cut off");
    const std::string header = b.substr(headerAt, headerLen);
    if (header.find("'<f4'") == std::string::npos && header.find("\"<f4\"") == std::string::npos)
        return fail("the array is not little-endian float32");
    if (header.find("True") != std::string::npos && header.find("fortran_order") != std::string::npos &&
        header.find("'fortran_order': True") != std::string::npos)
        return fail("a Fortran-ordered array is not supported");
    const size_t sp = header.find("shape");
    const size_t open = sp == std::string::npos ? sp : header.find('(', sp);
    const size_t close = open == std::string::npos ? open : header.find(')', open);
    if (close == std::string::npos)
        return fail("the array has no shape");
    size_t count = 1;
    std::istringstream dims(header.substr(open + 1, close - open - 1));
    std::string d;
    int n = 0;
    while (std::getline(dims, d, ',')) {
        if (d.find_first_of("0123456789") == std::string::npos)
            continue;
        count *= size_t(std::stoul(d));
        ++n;
    }
    if (n == 0 || count == 0 || count % 256 != 0)
        return fail("the array's shape is not rows of 256 values");
    const size_t data = headerAt + headerLen;
    if (data + count * 4 > start + size)
        return fail("the array's data is cut off");
    v->rows.resize(count);
    std::memcpy(v->rows.data(), b.data() + data, count * 4);   // (a little-endian computer: x86-64 and arm64)
    return true;
}

} // namespace

bool readVoicesFromMemory(const std::string &b, std::vector<Voice> *out, std::string *error)
{
    std::string dummy;
    if (!error)
        error = &dummy;
    out->clear();
    // the end of the central directory
    if (b.size() < 22) {
        *error = "the voices file is too small";
        return false;
    }
    size_t eocd = std::string::npos;
    for (size_t p = b.size() - 22; ; --p) {
        if (le32(b, p) == 0x06054B50) {
            eocd = p;
            break;
        }
        if (p == 0 || b.size() - p > 65557)
            break;
    }
    if (eocd == std::string::npos) {
        *error = "the voices file is not a zip file";
        return false;
    }
    const size_t entries = le16(b, eocd + 10);
    size_t pos = le32(b, eocd + 16);
    for (size_t i = 0; i < entries; ++i) {
        if (pos + 46 > b.size() || le32(b, pos) != 0x02014B50) {
            *error = "the voices file's directory is damaged";
            return false;
        }
        const uint16_t method = le16(b, pos + 10);
        const uint32_t csize = le32(b, pos + 20), usize = le32(b, pos + 24);
        const uint16_t nlen = le16(b, pos + 28), xlen = le16(b, pos + 30), clen = le16(b, pos + 32);
        const uint32_t local = le32(b, pos + 42);
        std::string name = b.substr(pos + 46, nlen);
        pos += 46 + nlen + xlen + clen;
        if (name.size() < 5 || name.compare(name.size() - 4, 4, ".npy") != 0)
            continue;
        name.resize(name.size() - 4);
        if (method != 0 || csize != usize) {
            *error = "voice " + name + " is compressed: the engine reads only stored entries (np.savez, not savez_compressed)";
            return false;
        }
        if (size_t(local) + 30 > b.size() || le32(b, local) != 0x04034B50) {
            *error = "voice " + name + ": the entry's header is damaged";
            return false;
        }
        const size_t data = size_t(local) + 30 + le16(b, local + 26) + le16(b, local + 28);
        if (data + usize > b.size()) {
            *error = "voice " + name + ": the entry is cut off";
            return false;
        }
        Voice v;
        v.name = name;
        if (!parseNpy(name, b, data, usize, &v, error))
            return false;
        out->push_back(std::move(v));
    }
    if (out->empty()) {
        *error = "the voices file has no voice";
        return false;
    }
    return true;
}

bool readVoices(const std::string &path, std::vector<Voice> *out, std::string *error)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (error)
            *error = "the voices file cannot be opened: " + path;
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    return readVoicesFromMemory(ss.str(), out, error);
}

} // namespace qbkokoro
