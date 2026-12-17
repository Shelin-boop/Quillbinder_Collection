#pragma once
// 1.0 (card N4, item 164): the join code, the link and the QR code that bring a new device into a shared project over the
// internet. The host's invitation (Service::invite) makes one line that holds everything the other device needs:
//     qbjoin1~<server host>~<server fingerprint or ->~<server secret or ->~<host's endpoint id>~<one-time secret>~<project id>
// the first four parts as in a server code (qbserver1~..., WanNode.h), then the host's iroh endpoint id (64 hex digits), the
// invitation's one-time pairing secret (32 random bytes, base64url without padding: 43 characters) and the project's id.
// A test relay with other ports adds ~<https port>~<quic port>. The link carries the same line:
//     quillbinder://join?code=<the line>
// and the QR code shows the link. The secret is good for 10 minutes and for one device; the host's writer is asked to let
// the named device in. A link never joins by itself: it opens the Join window filled in, and the writer confirms.
#include "core/collab/WanNode.h"

#include <QByteArray>
#include <QString>

namespace qb {
namespace collab {

// how long an invitation's code is good (and it is good for one device)
constexpr qint64 kJoinCodeMs = 10 * 60 * 1000;

struct JoinCode {
    WanServer server;      // the sync server (host, pin, secret; ports only for a test relay)
    QString endpoint;      // the host's endpoint id (64 lowercase hex digits)
    QByteArray secret;     // the one-time pairing secret (32 bytes)
    QString uuid;          // the project
    bool isValid() const { return server.isSet() && endpoint.size() == 64 && secret.size() == 32 && !uuid.isEmpty(); }
    QString text() const;  // the one line
    QString link() const;  // quillbinder://join?code=...
};

// the scheme of the link
inline QString joinScheme() { return QStringLiteral("quillbinder"); }
// takes the one line or the link (white space around it and inside it is dropped, as a pasted code may be wrapped); false with
// a sentence for the writer
bool parseJoinCode(const QString &textOrLink, JoinCode *out, QString *why = nullptr);
// does this look like a join link (quillbinder://join?...)
bool isJoinLink(const QString &text);

} // namespace collab
} // namespace qb
