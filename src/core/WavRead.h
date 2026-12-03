#pragma once
// A checked reader for WAV files (TRANSCRIPTION-6, 0.100.0): the sound of a file as 16 kHz mono floats, for the speech
// recognition (the add-on Speech Transcription) and for the model check (core/AsrCheck.cpp). Header only (Qt Core).
//
// The file's header is not trusted: every chunk length is read as an unsigned 32 bit number and kept inside the file, the "fmt "
// chunk must be there with at least 16 bytes, only 8/16/24/32 bit PCM and 32/64 bit float sound with 1 to 32 channels is
// accepted (anything else is refused with a message, not read as silence), and the number of frames is worked out only after
// those checks. The data is read in blocks (no copy of the whole file in memory) and turned into 16 kHz mono on the way.
#include <QCoreApplication>
#include <QFile>
#include <QString>
#include <QVector>
#include <QtEndian>

#include <atomic>

#include <cstring>

namespace qb {
namespace wav {

struct Info {
    int format = 0;        // 1 PCM, 3 float
    int channels = 0;
    int rate = 0;
    int bits = 0;
    qint64 dataPos = 0;    // the first byte of the sound
    qint64 dataLen = 0;    // its length in bytes, inside the file
    qint64 frames() const { return channels > 0 && bits >= 8 ? dataLen / (qint64(bits / 8) * channels) : 0; }
};

// Reads the chunks of an open file. false: *error says why.
inline bool readInfo(QFile &f, const QString &name, Info *info, QString *error)
{
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    const qint64 size = f.size();
    uchar head[12];
    f.seek(0);
    if (size < 44 || f.read(reinterpret_cast<char *>(head), 12) != 12 || memcmp(head, "RIFF", 4) != 0 || memcmp(head + 8, "WAVE", 4) != 0)
        return fail(QCoreApplication::translate("qb::WavRead", "%1 is no WAV file.").arg(name));
    Info r;
    bool haveFmt = false, haveData = false;
    qint64 pos = 12;
    while (pos + 8 <= size && !(haveFmt && haveData)) {
        uchar ch[8];
        if (!f.seek(pos) || f.read(reinterpret_cast<char *>(ch), 8) != 8)
            break;
        const qint64 len = qint64(qFromLittleEndian<quint32>(ch + 4));   // unsigned: never negative
        const qint64 body = pos + 8;
        if (memcmp(ch, "fmt ", 4) == 0) {
            if (len < 16 || body + 16 > size)
                return fail(QCoreApplication::translate("qb::WavRead", "%1 is damaged: its description of the sound is cut off.").arg(name));
            uchar fmt[40];
            const qint64 want = qMin<qint64>(qMin<qint64>(len, 40), size - body);
            const qint64 got = f.read(reinterpret_cast<char *>(fmt), want);
            if (got < 16)
                return fail(QCoreApplication::translate("qb::WavRead", "%1 is damaged: its description of the sound is cut off.").arg(name));
            r.format = qFromLittleEndian<quint16>(fmt);
            r.channels = qFromLittleEndian<quint16>(fmt + 2);
            r.rate = int(qMin<quint32>(qFromLittleEndian<quint32>(fmt + 4), 0x7fffffffu));
            r.bits = qFromLittleEndian<quint16>(fmt + 14);
            if (r.format == 0xfffe && got >= 26)   // extensible: the sub-format's first two bytes
                r.format = qFromLittleEndian<quint16>(fmt + 24);
            haveFmt = true;
        } else if (memcmp(ch, "data", 4) == 0) {
            r.dataPos = body;
            r.dataLen = qMin<qint64>(len, size - body);   // a length beyond the file (a file cut off, or one still being written)
            haveData = true;
        }
        pos = body + len + (len & 1);
    }
    const bool bitsOk = r.format == 1 ? (r.bits == 8 || r.bits == 16 || r.bits == 24 || r.bits == 32)
                                      : (r.format == 3 && (r.bits == 32 || r.bits == 64));
    if (!haveFmt || !haveData || !bitsOk || r.channels < 1 || r.channels > 32 || r.rate < 1 || r.rate > 768000)
        return fail(QCoreApplication::translate("qb::WavRead",
                                                "%1 has a WAV format that is not read here (it takes 8, 16, 24 and 32 bit sound or "
                                                "32 and 64 bit float sound, with up to 32 channels).")
                        .arg(name));
    if (r.frames() < 1)
        return fail(QCoreApplication::translate("qb::WavRead", "%1 holds no sound.").arg(name));
    *info = r;
    return true;
}

// One sample as a float in -1..1.
inline float sampleAt(const Info &i, const uchar *p)
{
    if (i.format == 3) {
        if (i.bits == 32) {
            const quint32 u = qFromLittleEndian<quint32>(p);
            float v;
            memcpy(&v, &u, 4);
            return v;
        }
        const quint64 u = qFromLittleEndian<quint64>(p);
        double v;
        memcpy(&v, &u, 8);
        return float(v);
    }
    switch (i.bits) {
    case 8:
        return (int(p[0]) - 128) / 128.0f;
    case 16:
        return qFromLittleEndian<qint16>(p) / 32768.0f;
    case 24:
        return float(qint32((quint32(p[0]) << 8) | (quint32(p[1]) << 16) | (quint32(p[2]) << 24)) >> 8) / 8388608.0f;
    default:
        return qFromLittleEndian<qint32>(p) / 2147483648.0f;
    }
}

// The file as 16 kHz mono (the channels averaged, linear interpolation to 16 kHz: enough for speech).
// cancel (optional): looked at before each block; when it is set, the reading ends with an empty result and no message.
inline bool readMono16k(const QString &file, QVector<float> *out, QString *error, const std::atomic<bool> *cancel = nullptr)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QCoreApplication::translate("qb::WavRead", "%1 cannot be read.").arg(file);
        return false;
    }
    Info info;
    if (!readInfo(f, file, &info, error))
        return false;
    const int bytes = info.bits / 8;
    const qint64 frames = info.frames();
    const qint64 n = frames * 16000 / info.rate;
    if (n < 1) {
        if (error)
            *error = QCoreApplication::translate("qb::WavRead", "%1 holds no sound.").arg(file);
        return false;
    }
    out->clear();
    out->reserve(int(qMin<qint64>(n, 0x7fffffff)));
    f.seek(info.dataPos);
    QVector<float> buf;       // mono frames [base, base + buf.size())
    qint64 base = 0, read = 0, j = 0;
    const qint64 block = 1 << 16;   // frames per read
    QByteArray raw;
    bool eof = false;
    while (j < n) {
        if (cancel && cancel->load()) {
            out->clear();
            if (error)
                error->clear();
            return false;
        }
        if (!eof) {
            const qint64 want = qMin(block, frames - read);
            raw.resize(int(want * bytes * info.channels));
            const qint64 got = want > 0 ? f.read(raw.data(), raw.size()) : 0;
            const qint64 have = got > 0 ? got / (bytes * info.channels) : 0;
            const auto *p = reinterpret_cast<const uchar *>(raw.constData());
            for (qint64 k = 0; k < have; ++k) {
                float sum = 0;
                for (int c = 0; c < info.channels; ++c, p += bytes)
                    sum += sampleAt(info, p);
                buf.append(sum / info.channels);
            }
            read += have;
            eof = have == 0 || read >= frames;
        }
        while (j < n) {
            const double at = double(j) * info.rate / 16000.0;
            const qint64 a = qint64(at);
            if (a + 1 >= base + buf.size() && !eof)
                break;   // the next block is needed
            if (buf.isEmpty())
                break;
            const qint64 i0 = qMin<qint64>(a - base, buf.size() - 1);
            const qint64 i1 = qMin<qint64>(i0 + 1, buf.size() - 1);
            const float frac = float(at - double(a));
            out->append(buf[int(i0)] + (buf[int(i1)] - buf[int(i0)]) * frac);
            ++j;
        }
        if (eof)
            break;
        const qint64 keepFrom = qint64(double(j) * info.rate / 16000.0) - base;   // earlier frames are no longer needed
        if (keepFrom > 0 && keepFrom < buf.size()) {
            buf.remove(0, int(keepFrom));
            base += keepFrom;
        }
    }
    if (out->isEmpty()) {
        if (error)
            *error = QCoreApplication::translate("qb::WavRead", "%1 holds no sound.").arg(file);
        return false;
    }
    return true;
}

} // namespace wav
} // namespace qb
