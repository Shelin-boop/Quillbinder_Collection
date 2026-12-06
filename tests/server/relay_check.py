#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Connects to a Quillbinder sync server (iroh-relay) as a device does, for the server script's test (item 165).

    python3 relay_check.py <host> <port> <fingerprint> <secret or ->

TLS with the pinned key (the SHA-256 of the certificate's public key, as the install script prints it), the relay's
WebSocket upgrade with "Authorization: Bearer <secret>" (none for "-"), the server's challenge signed with a new
Ed25519 key, and the server's answer. Prints one line: "allowed <seconds>" or "denied <seconds>: <reason>", the
seconds from the TCP connection to the answer. Exit 0 for either answer, 2 when the key is not the pinned one, 1 for
anything else. iroh-relay checks the secret only after the upgrade, inside its handshake, so a plain HTTP request
cannot tell; this does what iroh's client does (iroh-relay 1.x, protocol "iroh-relay-v2"). Needs the Python packages
cryptography and blake3.
"""
import base64
import hashlib
import os
import socket
import ssl
import struct
import sys
import time

import blake3
from cryptography import x509
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

WS_GUID = b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
CHALLENGE_CONTEXT = "iroh-relay handshake v1 challenge signature"
SERVER_CHALLENGE, CLIENT_AUTH, SERVER_CONFIRMS_AUTH, SERVER_DENIES_AUTH = 0, 1, 2, 3


class Conn:
    def __init__(self, sock):
        self.sock = sock
        self.buf = b""

    def need(self, n):
        while len(self.buf) < n:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise EOFError("the server closed the connection")
            self.buf += chunk
        out, self.buf = self.buf[:n], self.buf[n:]
        return out

    def headers(self):
        while b"\r\n\r\n" not in self.buf:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise EOFError("the server closed the connection before its answer")
            self.buf += chunk
        head, self.buf = self.buf.split(b"\r\n\r\n", 1)
        lines = head.decode("latin-1").split("\r\n")
        fields = {}
        for line in lines[1:]:
            k, _, v = line.partition(":")
            fields[k.strip().lower()] = v.strip()
        return lines[0], fields

    def send(self, payload):
        """One masked binary WebSocket frame."""
        head = bytearray([0x82])
        n = len(payload)
        if n < 126:
            head.append(0x80 | n)
        elif n < 65536:
            head += bytes([0x80 | 126]) + struct.pack(">H", n)
        else:
            head += bytes([0x80 | 127]) + struct.pack(">Q", n)
        mask = os.urandom(4)
        self.sock.sendall(bytes(head) + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(payload)))

    def recv(self):
        """The next binary message, or None when the server closes."""
        while True:
            b0, b1 = self.need(2)
            op, n = b0 & 0x0F, b1 & 0x7F
            if n == 126:
                n = struct.unpack(">H", self.need(2))[0]
            elif n == 127:
                n = struct.unpack(">Q", self.need(8))[0]
            mask = self.need(4) if b1 & 0x80 else None
            data = self.need(n)
            if mask:
                data = bytes(b ^ mask[i % 4] for i, b in enumerate(data))
            if op == 0x8:
                return None
            if op == 0x9:  # ping: answer with a pong
                frame = bytes([0x8A, 0x80 | len(data)]) + b"\0\0\0\0" + data
                self.sock.sendall(frame)
                continue
            if op in (0x1, 0x2):
                return data


def quic_varint(data):
    """(value, length) of a QUIC variable-length integer: the frame type of iroh's handshake."""
    length = 1 << (data[0] >> 6)
    value = data[0] & 0x3F
    for b in data[1:length]:
        value = (value << 8) | b
    return value, length


def leb128(data):
    """(value, length) of postcard's unsigned varint."""
    value = shift = 0
    for i, b in enumerate(data):
        value |= (b & 0x7F) << shift
        if not b & 0x80:
            return value, i + 1
        shift += 7
    raise ValueError("truncated varint")


def spki_sha256(der):
    cert = x509.load_der_x509_certificate(der)
    spki = cert.public_key().public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo)
    return hashlib.sha256(spki).hexdigest()


def main(argv):
    if len(argv) != 4:
        print(__doc__)
        return 64
    host, port, pin, secret = argv[0], int(argv[1]), argv[2].lower(), argv[3]
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.check_hostname = False
    ctx.verify_mode = ssl.CERT_NONE  # the key is checked against the pin below, as Quillbinder does
    started = time.monotonic()
    raw = socket.create_connection((host, port), timeout=15)
    is_ip = all(c in "0123456789.:abcdefABCDEF" for c in host) and ("." in host or ":" in host)
    sock = ctx.wrap_socket(raw, server_hostname=None if is_ip else host)
    got = spki_sha256(sock.getpeercert(binary_form=True))
    if pin != "-" and got != pin:
        print(f"pin mismatch: the server's key is {got}")
        return 2
    conn = Conn(sock)
    key = base64.b64encode(os.urandom(16)).decode()
    host_field = f"[{host}]" if ":" in host else host
    req = (f"GET /relay HTTP/1.1\r\nHost: {host_field}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
           f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Protocol: iroh-relay-v2\r\n")
    if secret != "-":
        req += f"Authorization: Bearer {secret}\r\n"
    sock.sendall((req + "\r\n").encode())
    status, fields = conn.headers()
    if " 101 " not in status + " ":
        print(f"denied {time.monotonic() - started:.2f}: HTTP answer {status}")
        return 0
    want = base64.b64encode(hashlib.sha1(key.encode() + WS_GUID).digest()).decode()
    if fields.get("sec-websocket-accept") != want:
        print("error: the WebSocket answer is wrong")
        return 1
    frame = conn.recv()
    if frame is None:
        print(f"denied {time.monotonic() - started:.2f}: closed before the challenge")
        return 0
    tag, n = quic_varint(frame)
    if tag != SERVER_CHALLENGE or len(frame) < n + 16:
        print(f"error: expected the server's challenge, got frame type {tag}")
        return 1
    challenge = frame[n:n + 16]
    signing_key = Ed25519PrivateKey.generate()
    public = signing_key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
    message = blake3.blake3(challenge, derive_key_context=CHALLENGE_CONTEXT).digest()
    signature = signing_key.sign(message)
    conn.send(bytes([CLIENT_AUTH]) + public + bytes([64]) + signature)
    answer = conn.recv()
    took = time.monotonic() - started
    if answer is None:
        print(f"denied {took:.2f}: closed without an answer")
        return 0
    tag, n = quic_varint(answer)
    if tag == SERVER_CONFIRMS_AUTH:
        print(f"allowed {took:.2f}")
        sock.close()
        return 0
    if tag == SERVER_DENIES_AUTH:
        length, m = leb128(answer[n:])
        reason = answer[n + m:n + m + length].decode("utf-8", "replace")
        print(f"denied {took:.2f}: {reason or 'no reason given'}")
        return 0
    print(f"error: unexpected answer, frame type {tag}")
    return 1


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except (OSError, EOFError, ValueError) as e:
        print(f"error: {e}")
        sys.exit(1)
