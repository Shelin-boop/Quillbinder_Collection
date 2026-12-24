#pragma once
// 0.110.0: what a device and the writer's own translation server say to each other. The server is a program of its own
// (translation-server/): a strong computer runs the translation model for devices that are too weak for it.
//
// The connection is Live Sync's (core/collab/net): TLS 1.3 with a throwaway certificate on each side, inside it both sides prove
// their device key; the server talks only to devices that its writer allowed (a pairing, core/collab/net/Pairing.h: the server shows
// the device's name and asks). There is no way to use the server without that: a connection that is no TLS, or whose device is not
// paired, ends before a message is read.
//
// Messages: JSON frames (Frames.h) with "t":
//   device -> server
//     TS_HELLO {v}                                         first; the server gets its model ready
//     TS_ASK   {n, text, begin, banned, max, lines, choices}   one question to the model (tools/QbAi.h, qbai_answer_params)
//     TS_STOP  {n}                                         the answer is not wanted any more
//     TS_PING  {}                                          is the server still there (while an answer is awaited)
//   server -> device
//     TS_STATE {v, name, model, prompt, state, port, addrs}   after TS_HELLO and when it changes; state: see State below; addrs:
//                                                          the server's addresses (its network's, a VPN's), for the next time
//     TS_ANSWER {n, answers}                               the answers, the likeliest first
//     TS_FAIL  {n, code}                                   no answer: a code of the ones below (a stopped question gets none)
//     TS_PONG  {}
// `n` is the device's own number for the question. What is asked and answered is kept nowhere, on neither side: the server holds it
// in memory until the answer is sent.
#include <QHostAddress>
#include <QString>
#include <QtGlobal>

namespace qb {
namespace translation {

constexpr quint16 kServerPort = 50574;   // (Live Sync's is 50573)
constexpr int kWireVersion = 1;

constexpr int kMaxTextBytes = 128 * 1024;   // of a question, in UTF-8
constexpr int kMaxBanned = 16;
constexpr int kMaxPieces = 8192;
constexpr int kMaxChoices = 8;
constexpr int kMaxWaiting = 32;             // questions of one device that wait at the server

// the server's state as TS_STATE tells it
namespace state {
inline QString ready() { return QStringLiteral("ready"); }       // the model is loaded
inline QString loading() { return QStringLiteral("loading"); }   // it is being loaded; questions wait
inline QString resting() { return QStringLiteral("resting"); }   // it is loaded with the next question
inline QString noModel() { return QStringLiteral("nomodel"); }   // none is downloaded at the server
inline QString problem() { return QStringLiteral("problem"); }   // it could not be loaded
} // namespace state

// the codes of TS_FAIL
namespace fail {
inline QString noModel() { return QStringLiteral("NO_MODEL"); }
inline QString engine() { return QStringLiteral("ENGINE"); }     // the model could not be loaded or stopped with an error
inline QString tooLong() { return QStringLiteral("TOO_LONG"); }
inline QString busy() { return QStringLiteral("BUSY"); }         // too many questions of this device wait
inline QString bad() { return QStringLiteral("BAD_ASK"); }
} // namespace fail

// An address of the local network (or a private one, as a VPN of the writer's gives it): the server answers no other.
inline bool isLocalAddress(const QHostAddress &address)
{
    bool v4 = false;
    const quint32 a = address.toIPv4Address(&v4);
    if (v4)
        return (a >> 24) == 127 || (a >> 24) == 10 || (a >> 20) == 0xAC1 || (a >> 16) == 0xC0A8 || (a >> 16) == 0xA9FE
               || (a >> 22) == (0x64400000u >> 22);   // 127/8, 10/8, 172.16/12, 192.168/16, 169.254/16, 100.64/10
    return address.isLoopback() || address.isLinkLocal() || address.isUniqueLocalUnicast();
}

} // namespace translation
} // namespace qb
