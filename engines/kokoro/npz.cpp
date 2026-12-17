#include "npz.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <utility>

namespace qbkokoro {

namespace {

// limits of a voices file (the English file has 54 voices in 28 MB): a larger or more crowded file is refused, not loaded
constexpr size_t kMaxFileBytes = size_t(64) << 20;
constexpr size_t kMaxEntries = 512;
constexpr size_t kMaxVoiceValues = kMaxFileBytes / 4;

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
    // the shape by hand: digits only (a trailing "L" of an old NumPy is allowed), each size at most 1 << 20, the product checked
    size_t count = 1;
    std::istringstream dims(header.substr(open + 1, close - open - 1));
    std::string d;
    int n = 0;
    while (std::getline(dims, d, ',')) {
        size_t a = 0, e = d.size();
        while (a < e && (d[a] == ' ' || d[a] == '\t'))
            ++a;
        while (e > a && (d[e - 1] == ' ' || d[e - 1] == '\t' || d[e - 1] == 'L'))
            --e;
        if (a == e)
            continue;
        size_t dim = 0;
        for (size_t k = a; k < e; ++k) {
            if (d[k] < '0' || d[k] > '9' || dim > (size_t(1) << 20))
                return fail("the array's shape is not numbers");
            dim = dim * 10 + size_t(d[k] - '0');
        }
        if (dim > (size_t(1) << 20))
            return fail("the array's shape is too large");
        if (dim != 0 && count > kMaxVoiceValues / dim)
            return fail("the array's shape is too large");
        count *= dim;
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
    if (entries > kMaxEntries) {
        *error = "the voices file has too many entries";
        return false;
    }
    std::vector<std::pair<size_t, size_t>> ranges;   // the data of each voice: they must not share or overlap
    size_t total = 0;
    for (size_t i = 0; i < entries; ++i) {
        if (pos + 46 > b.size() || le32(b, pos) != 0x02014B50) {
            *error = "the voices file's directory is damaged";
            return false;
        }
        const uint16_t method = le16(b, pos + 10);
        const uint32_t csize = le32(b, pos + 20), usize = le32(b, pos + 24);
        const uint16_t nlen = le16(b, pos + 28), xlen = le16(b, pos + 30), clen = le16(b, pos + 32);
        const uint32_t local = le32(b, pos + 42);
        if (pos + 46 + size_t(nlen) > b.size()) {
            *error = "the voices file's directory is damaged";
            return false;
        }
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
        total += usize;
        if (total > kMaxFileBytes) {
            *error = "the voices file holds too much data";
            return false;
        }
        for (const auto &r : ranges)
            if (data < r.first + r.second && r.first < data + usize) {
                *error = "voice " + name + ": the entry shares its data with another one";
                return false;
            }
        ranges.emplace_back(data, usize);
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
    f.seekg(0, std::ios::end);
    const std::streamoff size = f.tellg();
    if (size < 0 || size_t(size) > kMaxFileBytes) {
        if (error)
            *error = "the voices file is larger than 64 MB: " + path;
        return false;
    }
    f.seekg(0, std::ios::beg);
    std::string bytes;
    try {
        bytes.resize(size_t(size));
    } catch (...) {
        if (error)
            *error = "out of memory for the voices file";
        return false;
    }
    if (size > 0 && !f.read(&bytes[0], size)) {
        if (error)
            *error = "the voices file cannot be read: " + path;
        return false;
    }
    return readVoicesFromMemory(bytes, out, error);
}

} // namespace qbkokoro
