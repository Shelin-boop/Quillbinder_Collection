#pragma once
/* The C interface of the WAN library libqbwan (1.0, item 164): Live Sync over the internet through iroh 1.x.
 *
 * libqbwan (engines/qbwan, Rust) holds iroh and its own threads. The program has no link-time dependency on it: it opens the
 * library with QLibrary only while WAN sync is switched on (core/WanEngine.h), asks for qbwan_get_api(QBWAN_API_VERSION) and
 * calls through the struct of function pointers it returns. Where the library is: Linux, the part "wan-sync" (engine/lib of
 * its folder); Windows, qbwan.dll beside the program; Android, libqbwan.so in the APK.
 *
 * What it does: an endpoint with the device's iroh key (32 bytes, kept in the key store by the program), reachable through one
 * relay server (the sync server of item 165; no n0 relays, no DNS or pkarr lookup). Connections are opened and accepted by
 * endpoint id (64 lower-case hex digits, the iroh public key) with the ALPN QBWAN_ALPN. Each connection carries one byte stream
 * in both directions; the library tells which path it uses (direct or through the relay). Live Sync puts its own TLS 1.3 link
 * inside that stream, so the relay and iroh see only ciphertext of ciphertext.
 *
 * The relay's certificate: with a pin (64 hex digits, the SHA-256 of the certificate's SubjectPublicKeyInfo, DER, as the install
 * script prints it) exactly the certificate with that public key is taken, for the relay's HTTPS and its QUIC address discovery
 * alike; without a pin the ordinary roots (Mozilla's, compiled in) and the host name decide. The server's secret is sent as
 * "Authorization: Bearer <secret>" on the relay's upgrade request.
 *
 * Versioning as libqbai's (QbAi.h): QBWAN_API_VERSION counts the layouts of struct qbwan_api; a newer library keeps every
 * function at its place and adds new ones at the end; parameter and event structs begin with their own `size`.
 *
 * Threads: every function may be called from any thread, but the program calls them from one (its main thread). The `notify`
 * callback runs on a thread of the library: it only says "events are waiting" (it is called when the queue turns from empty to
 * not empty); keep it short and thread-safe (post a queued call) and do not call into this interface from it. The program then
 * takes the events with poll_event until it returns 0.
 *
 * Streams are edge-triggered: QBWAN_EV_READABLE comes when data (or the end) arrives in an empty receive buffer; read until
 * read() returns QBWAN_WOULD_BLOCK. write() takes what fits into the send buffer (QBWAN_SEND_BUFFER bytes) and returns how much;
 * QBWAN_EV_WRITABLE comes when a full buffer has room again.
 *
 * Texts are UTF-8. Error texts are English and meant for a log or a detail line, not as the writer's message.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define QBWAN_API_VERSION 1
#define QBWAN_LIBRARY_LINUX "libqbwan.so"
#define QBWAN_LIBRARY_WINDOWS "qbwan.dll"
#define QBWAN_LIBRARY_ANDROID "libqbwan.so"
#define QBWAN_ALPN "quillbinder/livesync/1"
/* the relay's UDP port of QUIC address discovery when the server code names none (iroh-relay's default) */
#define QBWAN_DEFAULT_QUIC_PORT 7842
#define QBWAN_SEND_BUFFER (4 * 1024 * 1024)

enum qbwan_status {
    QBWAN_OK = 0,
    QBWAN_ERROR = -1,           /* see last_error() */
    QBWAN_BAD_ARGS = -2,
    QBWAN_WOULD_BLOCK = -3,     /* read: nothing there yet; write: the send buffer is full */
    QBWAN_CLOSED = -4,          /* the stream or connection is closed (read: after the end; write: the peer or we closed) */
    QBWAN_TIMEOUT = -5,
    QBWAN_UNKNOWN = -6,         /* no such connection */
    /* the relay (relay_state, QBWAN_EV_RELAY) */
    QBWAN_RELAY_CONNECTING = -20, /* not connected yet, no failure seen */
    QBWAN_RELAY_PIN = -21,        /* the relay's certificate does not have the pinned public key */
    QBWAN_RELAY_CERT = -22,       /* no pin: the certificate is not valid for the host (ordinary roots) */
    QBWAN_RELAY_NO_SECRET = -23,  /* the server refused this device, and no secret was given */
    QBWAN_RELAY_DENIED = -24,     /* the server refused the secret that was given */
    QBWAN_RELAY_UNREACHABLE = -25,/* no answer, or a network error (the text says which) */
    QBWAN_RELAY_PROTOCOL = -26    /* the server speaks no relay protocol this library knows */
};

/* the path a connection's data takes now */
enum qbwan_path {
    QBWAN_PATH_NONE = 0,        /* no path selected (yet, or any more) */
    QBWAN_PATH_DIRECT = 1,      /* straight between the two devices (UDP over IPv4 or IPv6) */
    QBWAN_PATH_RELAYED = 2      /* through the relay server */
};

enum qbwan_event_kind {
    QBWAN_EV_RELAY = 1,         /* the relay's state changed: status (QBWAN_OK = connected, or a QBWAN_RELAY_* code), text */
    QBWAN_EV_INCOMING = 2,      /* a new connection was accepted and its stream is open: conn, text = the peer's endpoint id */
    QBWAN_EV_CONNECTED = 3,     /* connect() finished: conn, status (QBWAN_OK, or an error with text); on an error conn is gone */
    QBWAN_EV_READABLE = 4,      /* conn: data or the end arrived in its empty receive buffer */
    QBWAN_EV_WRITABLE = 5,      /* conn: its full send buffer has room again */
    QBWAN_EV_PATH = 6,          /* conn: its path changed: path (enum qbwan_path), text = the remote address ("" for none) */
    QBWAN_EV_CLOSED = 7         /* conn: the connection ended (status QBWAN_OK for a clean close, else the reason in text);
                                   read() still gives what was received before; free it with conn_free() */
};

/* test switches (struct qbwan_endpoint_params.test_flags); 0 in the program */
#define QBWAN_TEST_NO_DIRECT 1  /* no IP transports: this endpoint reaches others only through the relay */

typedef struct qbwan_endpoint qbwan_endpoint;

struct qbwan_endpoint_params {
    int size;                   /* sizeof(struct qbwan_endpoint_params) */
    const uint8_t *secret_key;  /* 32 bytes: the device's iroh key (new_secret_key makes one) */
    const char *relay_url;      /* "https://host" or "https://host:port" (IPv6 in brackets) */
    const char *relay_pin;      /* 64 hex digits, or NULL / "" for the ordinary roots */
    const char *relay_secret;   /* the server's secret (the token), or NULL / "" */
    int relay_quic_port;        /* the relay's UDP port of QUIC address discovery: 0 = QBWAN_DEFAULT_QUIC_PORT, -1 = none */
    int test_flags;             /* QBWAN_TEST_* (0) */
    void (*notify)(void *user); /* events are waiting (on a thread of the library); may be NULL (the program polls) */
    void *user;
};

struct qbwan_event {
    int size;                   /* sizeof(struct qbwan_event), set by the caller */
    int kind;                   /* enum qbwan_event_kind */
    uint64_t conn;              /* the connection, 0 for QBWAN_EV_RELAY */
    int status;                 /* enum qbwan_status */
    int path;                   /* enum qbwan_path (QBWAN_EV_PATH) */
    char text[512];             /* see the kinds */
};

/* what the endpoint knows about its own network (for the help window; only what iroh reports) */
struct qbwan_endpoint_info {
    int size;                   /* sizeof(struct qbwan_endpoint_info) */
    char id[65];                /* this endpoint's id */
    int relay_status;           /* QBWAN_OK = connected to the relay, or a QBWAN_RELAY_* code */
    char relay_text[256];
    /* the endpoint's own direct addresses as iroh knows them (local ones and those seen by the relay's QUIC address
       discovery or given by the router's port mapping; iroh 1.x does not say which is which): "ip:port" separated by
       spaces, IPv6 in brackets */
    char addresses[1024];
    int has_public_ipv4;        /* 1: one of them is a public IPv4 address */
    int has_public_ipv6;        /* 1: one of them is a public IPv6 address */
    int port_mapping;           /* 1: the library asks the router for a port mapping (UPnP, PCP, NAT-PMP); whether the
                                   router gave one is not reported by iroh 1.x */
};

struct qbwan_api {
    int version;                /* QBWAN_API_VERSION of the library */
    int size;                   /* sizeof(struct qbwan_api) of the library */
    const char *(*library_version)(void);           /* "qbwan 1.0.0 (iroh 1.6.0)" */
    /* a new random device key */
    int (*new_secret_key)(uint8_t out[32]);
    /* the endpoint id (64 hex digits and the end) of a device key */
    int (*endpoint_id_of)(const uint8_t key[32], char out[65]);

    /* starts an endpoint (binds its sockets, starts to connect to the relay); *out is valid until endpoint_free */
    int (*endpoint_new)(const struct qbwan_endpoint_params *params, qbwan_endpoint **out);
    /* closes every connection (gracefully, at most about 1 s) and frees the endpoint; no notify after it returns */
    void (*endpoint_free)(qbwan_endpoint *ep);
    int (*endpoint_info)(qbwan_endpoint *ep, struct qbwan_endpoint_info *info);
    /* 1 and the event, or 0 when the queue is empty */
    int (*poll_event)(qbwan_endpoint *ep, struct qbwan_event *ev);
    /* the last error of a call on this endpoint (its thread-safe copy) */
    const char *(*last_error)(qbwan_endpoint *ep);

    /* starts a connection to the endpoint `peer_id` through the relay (the relay finds the direct path); *conn at once,
       QBWAN_EV_CONNECTED later */
    int (*connect)(qbwan_endpoint *ep, const char *peer_id, uint64_t *conn);
    /* reads at most len bytes: the count (> 0), QBWAN_WOULD_BLOCK, QBWAN_CLOSED (the end, after everything was read),
       QBWAN_UNKNOWN */
    int64_t (*read)(qbwan_endpoint *ep, uint64_t conn, uint8_t *buf, int64_t len);
    /* queues bytes to send: the count taken (possibly fewer than len), QBWAN_WOULD_BLOCK, QBWAN_CLOSED, QBWAN_UNKNOWN */
    int64_t (*write)(qbwan_endpoint *ep, uint64_t conn, const uint8_t *data, int64_t len);
    /* bytes taken by write() and not yet handed to the network */
    int64_t (*pending)(qbwan_endpoint *ep, uint64_t conn);
    /* ends the stream after what was written (the peer reads the end), then closes the connection */
    int (*close)(qbwan_endpoint *ep, uint64_t conn);
    /* the path now (enum qbwan_path), and the remote address into addr (may be NULL) */
    int (*path)(qbwan_endpoint *ep, uint64_t conn, char *addr, int addr_len);
    /* the peer's endpoint id */
    int (*peer_id)(qbwan_endpoint *ep, uint64_t conn, char out[65]);
    /* forgets the connection (closes it first when it is still open); its id is never used again */
    void (*conn_free)(qbwan_endpoint *ep, uint64_t conn);
};

typedef const struct qbwan_api *(*qbwan_get_api_fn)(int version);
/* exported by the library: the table for any 1 <= version <= QBWAN_API_VERSION of the library, NULL above it */
const struct qbwan_api *qbwan_get_api(int version);

#ifdef __cplusplus
}
#endif
