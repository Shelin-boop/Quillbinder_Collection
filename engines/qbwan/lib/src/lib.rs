//! libqbwan (1.0, item 164): Quillbinder's WAN library. Live Sync's byte streams over iroh 1.x, found through one relay
//! server (the sync server of item 165). The C interface and its rules are in `src/tools/QbWan.h` of the Quillbinder source;
//! this file is its only implementation.
//!
//! One tokio runtime (two worker threads) serves every endpoint of the process. Each endpoint keeps its events in a queue
//! that the program empties with `poll_event`; `notify` is called when the queue turns from empty to not empty. Every
//! function of the table catches a panic and answers QBWAN_ERROR, so a fault in here never unwinds into the program.

use std::{
    collections::{HashMap, VecDeque},
    ffi::{c_char, c_int, c_void, CStr, CString},
    net::IpAddr,
    panic::{catch_unwind, AssertUnwindSafe},
    str::FromStr,
    sync::{
        atomic::{AtomicBool, AtomicI32, AtomicI64, AtomicU64, Ordering},
        Arc, Mutex, MutexGuard, OnceLock,
    },
    time::Duration,
};

use iroh::{
    endpoint::{presets, Connection, PortmapperConfig, RecvStream, SendStream},
    tls::CaTlsConfig,
    Endpoint, EndpointAddr, EndpointId, RelayConfig, RelayMap, RelayMode, RelayUrl, SecretKey, TransportAddr, Watcher,
};
use n0_future::StreamExt;
use rustls::{
    client::danger::{HandshakeSignatureValid, ServerCertVerified, ServerCertVerifier},
    crypto::CryptoProvider,
    pki_types::{CertificateDer, ServerName, UnixTime},
    DigitallySignedStruct, SignatureScheme,
};
use tokio::sync::{mpsc, Notify};

// ---- the constants of QbWan.h

const API_VERSION: c_int = 1;
const ALPN: &[u8] = b"quillbinder/livesync/1";
const DEFAULT_QUIC_PORT: u16 = 7842;
const SEND_BUFFER: i64 = 4 * 1024 * 1024;
const RECV_BUFFER: usize = 4 * 1024 * 1024;
/// The first bytes of every stream: the side that connects writes them, so that the other side sees the stream at once
/// (a QUIC stream is announced by its first data) and knows it is one of ours.
const MAGIC: &[u8; 4] = b"QBW1";
const CONNECT_TIMEOUT: Duration = Duration::from_secs(30);

const OK: c_int = 0;
const ERROR: c_int = -1;
const BAD_ARGS: c_int = -2;
const WOULD_BLOCK: c_int = -3;
const CLOSED: c_int = -4;
const TIMEOUT: c_int = -5;
const UNKNOWN: c_int = -6;
const RELAY_CONNECTING: c_int = -20;
const RELAY_PIN: c_int = -21;
const RELAY_CERT: c_int = -22;
const RELAY_NO_SECRET: c_int = -23;
const RELAY_DENIED: c_int = -24;
const RELAY_UNREACHABLE: c_int = -25;
const RELAY_PROTOCOL: c_int = -26;

const PATH_NONE: c_int = 0;
const PATH_DIRECT: c_int = 1;
const PATH_RELAYED: c_int = 2;

const EV_RELAY: c_int = 1;
const EV_INCOMING: c_int = 2;
const EV_CONNECTED: c_int = 3;
const EV_READABLE: c_int = 4;
const EV_WRITABLE: c_int = 5;
const EV_PATH: c_int = 6;
const EV_CLOSED: c_int = 7;

const TEST_NO_DIRECT: c_int = 1;

// ---- the C structs (the same layout as QbWan.h)

#[repr(C)]
pub struct EndpointParams {
    size: c_int,
    secret_key: *const u8,
    relay_url: *const c_char,
    relay_pin: *const c_char,
    relay_secret: *const c_char,
    relay_quic_port: c_int,
    test_flags: c_int,
    notify: Option<extern "C" fn(*mut c_void)>,
    user: *mut c_void,
}

#[repr(C)]
pub struct Event {
    size: c_int,
    kind: c_int,
    conn: u64,
    status: c_int,
    path: c_int,
    text: [c_char; 512],
}

#[repr(C)]
pub struct EndpointInfo {
    size: c_int,
    id: [c_char; 65],
    relay_status: c_int,
    relay_text: [c_char; 256],
    addresses: [c_char; 1024],
    has_public_ipv4: c_int,
    has_public_ipv6: c_int,
    port_mapping: c_int,
}

#[repr(C)]
pub struct Api {
    version: c_int,
    size: c_int,
    library_version: extern "C" fn() -> *const c_char,
    new_secret_key: extern "C" fn(*mut u8) -> c_int,
    endpoint_id_of: extern "C" fn(*const u8, *mut c_char) -> c_int,
    endpoint_new: extern "C" fn(*const EndpointParams, *mut *mut QbEndpoint) -> c_int,
    endpoint_free: extern "C" fn(*mut QbEndpoint),
    endpoint_info: extern "C" fn(*mut QbEndpoint, *mut EndpointInfo) -> c_int,
    poll_event: extern "C" fn(*mut QbEndpoint, *mut Event) -> c_int,
    last_error: extern "C" fn(*mut QbEndpoint) -> *const c_char,
    connect: extern "C" fn(*mut QbEndpoint, *const c_char, *mut u64) -> c_int,
    read: extern "C" fn(*mut QbEndpoint, u64, *mut u8, i64) -> i64,
    write: extern "C" fn(*mut QbEndpoint, u64, *const u8, i64) -> i64,
    pending: extern "C" fn(*mut QbEndpoint, u64) -> i64,
    close: extern "C" fn(*mut QbEndpoint, u64) -> c_int,
    path: extern "C" fn(*mut QbEndpoint, u64, *mut c_char, c_int) -> c_int,
    peer_id: extern "C" fn(*mut QbEndpoint, u64, *mut c_char) -> c_int,
    conn_free: extern "C" fn(*mut QbEndpoint, u64),
}

static API: Api = Api {
    version: API_VERSION,
    size: std::mem::size_of::<Api>() as c_int,
    library_version,
    new_secret_key,
    endpoint_id_of,
    endpoint_new,
    endpoint_free,
    endpoint_info,
    poll_event,
    last_error,
    connect,
    read,
    write,
    pending,
    close,
    path,
    peer_id,
    conn_free,
};

/// Android: the app's Java VM and its Context (a global reference that lives as long as the app), given once before the first
/// endpoint. iroh's DNS resolver (n0-dns-resolver) and its list of network interfaces (netdev) ask Android through them; without
/// them a worker thread panicked ("android context was not initialized") and the system's DNS servers were not read. A second call
/// changes nothing. Returns 0, or -1 for a null argument. (Not in the table, so a program built for the older table runs on.)
#[cfg(target_os = "android")]
#[no_mangle]
pub unsafe extern "C" fn qbwan_android_init(java_vm: *mut c_void, context: *mut c_void) -> c_int {
    static DONE: std::sync::Once = std::sync::Once::new();
    if java_vm.is_null() || context.is_null() {
        return -1;
    }
    DONE.call_once(|| unsafe { ndk_context::initialize_android_context(java_vm, context) });
    0
}

/// The table for any 1 <= version <= API_VERSION, NULL above it.
#[no_mangle]
pub extern "C" fn qbwan_get_api(version: c_int) -> *const Api {
    if (1..=API_VERSION).contains(&version) {
        &API
    } else {
        std::ptr::null()
    }
}

// ---- small helpers

fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}

fn runtime() -> &'static tokio::runtime::Runtime {
    static RT: OnceLock<tokio::runtime::Runtime> = OnceLock::new();
    RT.get_or_init(|| {
        tokio::runtime::Builder::new_multi_thread()
            .worker_threads(2)
            .thread_name("qbwan")
            .enable_all()
            .build()
            .expect("the runtime of libqbwan")
    })
}

/// A C string argument; None for NULL, "" or text that is not UTF-8.
unsafe fn arg_str<'a>(p: *const c_char) -> Option<&'a str> {
    if p.is_null() {
        return None;
    }
    CStr::from_ptr(p).to_str().ok().filter(|s| !s.is_empty())
}

/// Copies `s` into a fixed C buffer, cut at a character boundary, with the terminating 0.
fn put_text(dst: &mut [c_char], s: &str) {
    if dst.is_empty() {
        return;
    }
    let mut n = s.len().min(dst.len() - 1);
    while n > 0 && !s.is_char_boundary(n) {
        n -= 1;
    }
    for (d, b) in dst.iter_mut().zip(s.as_bytes()[..n].iter()) {
        *d = *b as c_char;
    }
    dst[n] = 0;
}

fn guard<R>(fallback: R, f: impl FnOnce() -> R) -> R {
    catch_unwind(AssertUnwindSafe(f)).unwrap_or(fallback)
}

#[cfg(test)]
fn hex_of(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

fn parse_pin(s: &str) -> Option<[u8; 32]> {
    let s = s.trim();
    if s.len() != 64 || !s.bytes().all(|b| b.is_ascii_hexdigit()) {
        return None;
    }
    let mut out = [0u8; 32];
    for (i, o) in out.iter_mut().enumerate() {
        *o = u8::from_str_radix(&s[2 * i..2 * i + 2], 16).ok()?;
    }
    Some(out)
}

fn is_public(ip: &IpAddr) -> bool {
    match ip {
        IpAddr::V4(a) => {
            let o = a.octets();
            !(a.is_private()
                || a.is_loopback()
                || a.is_link_local()
                || a.is_unspecified()
                || a.is_broadcast()
                || a.is_documentation()
                || a.is_multicast()
                || o[0] == 100 && (o[1] & 0xc0) == 64 // 100.64.0.0/10, the carriers' shared address space (CGNAT)
                || o[0] == 0
                || o[0] >= 240)
        }
        IpAddr::V6(a) => {
            let s = a.segments();
            (s[0] & 0xe000) == 0x2000 && !(s[0] == 0x2001 && s[1] == 0x0db8) // global unicast 2000::/3, not documentation
        }
    }
}

// ---- the relay's certificate: the pin

/// Takes exactly the certificate whose public key (SubjectPublicKeyInfo, DER) has the pinned SHA-256; the host name, the
/// dates and the issuer do not count (the install script makes a self-signed certificate for a server reached by IP). The
/// handshake signatures are checked with the crypto provider as usual. iroh hands the same check to the relay's HTTPS
/// connection, to its latency probe and to the QUIC address discovery (CaTlsConfig -> the endpoint's client config).
#[derive(Debug)]
struct PinVerifier {
    pin: [u8; 32],
    provider: Arc<CryptoProvider>,
    failed: Arc<AtomicBool>,
}

impl ServerCertVerifier for PinVerifier {
    fn verify_server_cert(
        &self,
        end_entity: &CertificateDer<'_>,
        _intermediates: &[CertificateDer<'_>],
        _server_name: &ServerName<'_>,
        _ocsp_response: &[u8],
        _now: UnixTime,
    ) -> Result<ServerCertVerified, rustls::Error> {
        let cert = webpki::EndEntityCert::try_from(end_entity)
            .map_err(|_| rustls::Error::InvalidCertificate(rustls::CertificateError::BadEncoding))?;
        let spki = cert.subject_public_key_info();
        let digest = ring::digest::digest(&ring::digest::SHA256, spki.as_ref());
        if digest.as_ref() == self.pin {
            Ok(ServerCertVerified::assertion())
        } else {
            self.failed.store(true, Ordering::SeqCst);
            Err(rustls::Error::InvalidCertificate(rustls::CertificateError::ApplicationVerificationFailure))
        }
    }

    fn verify_tls12_signature(
        &self,
        message: &[u8],
        cert: &CertificateDer<'_>,
        dss: &DigitallySignedStruct,
    ) -> Result<HandshakeSignatureValid, rustls::Error> {
        rustls::crypto::verify_tls12_signature(message, cert, dss, &self.provider.signature_verification_algorithms)
    }

    fn verify_tls13_signature(
        &self,
        message: &[u8],
        cert: &CertificateDer<'_>,
        dss: &DigitallySignedStruct,
    ) -> Result<HandshakeSignatureValid, rustls::Error> {
        rustls::crypto::verify_tls13_signature(message, cert, dss, &self.provider.signature_verification_algorithms)
    }

    fn supported_verify_schemes(&self) -> Vec<SignatureScheme> {
        self.provider.signature_verification_algorithms.supported_schemes()
    }
}

/// Without a pin: the compiled-in roots (Mozilla's) as iroh's default does, but a failure is noted for the relay's state.
#[derive(Debug)]
struct RootsVerifier {
    inner: Arc<dyn ServerCertVerifier>,
    failed: Arc<AtomicBool>,
}

impl ServerCertVerifier for RootsVerifier {
    fn verify_server_cert(
        &self,
        end_entity: &CertificateDer<'_>,
        intermediates: &[CertificateDer<'_>],
        server_name: &ServerName<'_>,
        ocsp_response: &[u8],
        now: UnixTime,
    ) -> Result<ServerCertVerified, rustls::Error> {
        let r = self.inner.verify_server_cert(end_entity, intermediates, server_name, ocsp_response, now);
        if r.is_err() {
            self.failed.store(true, Ordering::SeqCst);
        }
        r
    }

    fn verify_tls12_signature(
        &self,
        message: &[u8],
        cert: &CertificateDer<'_>,
        dss: &DigitallySignedStruct,
    ) -> Result<HandshakeSignatureValid, rustls::Error> {
        self.inner.verify_tls12_signature(message, cert, dss)
    }

    fn verify_tls13_signature(
        &self,
        message: &[u8],
        cert: &CertificateDer<'_>,
        dss: &DigitallySignedStruct,
    ) -> Result<HandshakeSignatureValid, rustls::Error> {
        self.inner.verify_tls13_signature(message, cert, dss)
    }

    fn supported_verify_schemes(&self) -> Vec<SignatureScheme> {
        self.inner.supported_verify_schemes()
    }
}

// ---- an endpoint and its connections

struct Ev {
    kind: c_int,
    conn: u64,
    status: c_int,
    path: c_int,
    text: String,
}

struct NotifyFn {
    f: extern "C" fn(*mut c_void),
    user: usize,
}

struct Shared {
    events: Mutex<VecDeque<Ev>>,
    notify: Mutex<Option<NotifyFn>>,
    conns: Mutex<HashMap<u64, Arc<Conn>>>,
    next_id: AtomicU64,
    closing: AtomicBool,
    has_secret: bool,
    pinned: bool,
    cert_failed: Arc<AtomicBool>,
    relay: Mutex<(c_int, String)>,
}

impl Shared {
    fn push(&self, kind: c_int, conn: u64, status: c_int, path: c_int, text: String) {
        if self.closing.load(Ordering::SeqCst) {
            return;
        }
        let was_empty = {
            let mut q = lock(&self.events);
            let e = q.is_empty();
            q.push_back(Ev { kind, conn, status, path, text });
            e
        };
        if was_empty {
            let n = lock(&self.notify);
            if let Some(n) = n.as_ref() {
                (n.f)(n.user as *mut c_void);
            }
        }
    }

    fn conn(&self, id: u64) -> Option<Arc<Conn>> {
        lock(&self.conns).get(&id).cloned()
    }
}

struct InBuf {
    data: VecDeque<u8>,
    eof: bool,
}

enum Out {
    Data(Vec<u8>),
    Finish,
}

struct Conn {
    id: u64,
    peer: Mutex<Option<EndpointId>>,
    conn: Mutex<Option<Connection>>,
    inbuf: Mutex<InBuf>,
    room: Notify,
    out: Mutex<Option<mpsc::UnboundedSender<Out>>>,
    pending: AtomicI64,
    want_writable: AtomicBool,
    path: AtomicI32,
    remote: Mutex<String>,
    closed: AtomicBool,
    write_closed: AtomicBool,
    /// the peer ended its stream cleanly (its finish arrived after all its data)
    fin_received: AtomicBool,
}

impl Conn {
    fn new(id: u64) -> Arc<Self> {
        Arc::new(Conn {
            id,
            peer: Mutex::new(None),
            conn: Mutex::new(None),
            inbuf: Mutex::new(InBuf { data: VecDeque::new(), eof: false }),
            room: Notify::new(),
            out: Mutex::new(None),
            pending: AtomicI64::new(0),
            want_writable: AtomicBool::new(false),
            path: AtomicI32::new(PATH_NONE),
            remote: Mutex::new(String::new()),
            closed: AtomicBool::new(false),
            write_closed: AtomicBool::new(false),
            fin_received: AtomicBool::new(false),
        })
    }
}

pub struct QbEndpoint {
    ep: Endpoint,
    relay_url: RelayUrl,
    shared: Arc<Shared>,
    tasks: Vec<tokio::task::JoinHandle<()>>,
    last_error: Mutex<CString>,
}

impl QbEndpoint {
    fn fail(&self, code: c_int, text: impl Into<String>) -> c_int {
        let t = text.into().replace('\0', " ");
        *lock(&self.last_error) = CString::new(t).unwrap_or_default();
        code
    }
}

fn selected_path(conn: &Connection) -> (c_int, String) {
    let list = conn.paths();
    for p in list.iter() {
        if p.is_selected() {
            let addr = match p.remote_addr() {
                TransportAddr::Ip(a) => a.to_string(),
                TransportAddr::Relay(u) => u.to_string(),
                other => format!("{other:?}"),
            };
            let kind = if p.is_ip() {
                PATH_DIRECT
            } else if p.is_relay() {
                PATH_RELAYED
            } else {
                PATH_NONE
            };
            return (kind, addr);
        }
    }
    (PATH_NONE, String::new())
}

/// Hands a connection with its open stream to the program's side: the reader, the writer, the path watch and the end.
fn attach(shared: &Arc<Shared>, c: &Arc<Conn>, conn: Connection, send: SendStream, recv: RecvStream) {
    *lock(&c.peer) = Some(conn.remote_id());
    *lock(&c.conn) = Some(conn.clone());
    let (p, addr) = selected_path(&conn);
    c.path.store(p, Ordering::SeqCst);
    *lock(&c.remote) = addr;
    let (tx, rx) = mpsc::unbounded_channel();
    *lock(&c.out) = Some(tx);
    let rt = runtime();
    rt.spawn(reader(shared.clone(), c.clone(), recv));
    rt.spawn(writer(shared.clone(), c.clone(), send, rx));
    rt.spawn(watch_paths(shared.clone(), c.clone(), conn.clone()));
    rt.spawn(watch_end(shared.clone(), c.clone(), conn));
}

async fn reader(shared: Arc<Shared>, c: Arc<Conn>, mut recv: RecvStream) {
    let mut buf = vec![0u8; 64 * 1024];
    loop {
        loop {
            let room = c.room.notified();
            if lock(&c.inbuf).data.len() < RECV_BUFFER {
                break;
            }
            room.await;
        }
        let got = recv.read(&mut buf).await;
        let (was_empty, done) = {
            let mut b = lock(&c.inbuf);
            let was_empty = b.data.is_empty() && !b.eof;
            match got {
                Ok(Some(n)) => {
                    b.data.extend(&buf[..n]);
                    (was_empty && n > 0, false)
                }
                Ok(None) => {
                    b.eof = true;
                    c.fin_received.store(true, Ordering::SeqCst);
                    (was_empty, true)
                }
                Err(_) => {
                    b.eof = true;
                    (was_empty, true)
                }
            }
        };
        if was_empty {
            shared.push(EV_READABLE, c.id, OK, PATH_NONE, String::new());
        }
        if done {
            break;
        }
    }
}

async fn writer(shared: Arc<Shared>, c: Arc<Conn>, mut send: SendStream, mut rx: mpsc::UnboundedReceiver<Out>) {
    while let Some(m) = rx.recv().await {
        match m {
            Out::Data(v) => {
                let n = v.len() as i64;
                if send.write_all(&v).await.is_err() {
                    c.write_closed.store(true, Ordering::SeqCst);
                    c.pending.store(0, Ordering::SeqCst);
                    break;
                }
                let now = c.pending.fetch_sub(n, Ordering::SeqCst) - n;
                if now <= SEND_BUFFER / 2 && c.want_writable.swap(false, Ordering::SeqCst) {
                    shared.push(EV_WRITABLE, c.id, OK, PATH_NONE, String::new());
                }
            }
            Out::Finish => {
                let _ = send.finish();
                // the peer has everything (or stopped reading) before the connection is closed, and its own end comes
                // first when it closes too (Live Sync's close: the other side closes when it reads ours), at most 5 s
                let _ = tokio::time::timeout(Duration::from_secs(10), send.stopped()).await;
                for _ in 0..100 {
                    if c.fin_received.load(Ordering::SeqCst) || c.closed.load(Ordering::SeqCst) {
                        break;
                    }
                    tokio::time::sleep(Duration::from_millis(50)).await;
                }
                let conn = lock(&c.conn).clone();
                if let Some(conn) = conn {
                    conn.close(0u32.into(), b"done");
                }
                break;
            }
        }
    }
}

async fn watch_paths(shared: Arc<Shared>, c: Arc<Conn>, conn: Connection) {
    let mut stream = conn.paths_stream();
    while stream.next().await.is_some() {
        let (p, addr) = selected_path(&conn);
        let changed = {
            let mut r = lock(&c.remote);
            let changed = c.path.swap(p, Ordering::SeqCst) != p || *r != addr;
            *r = addr.clone();
            changed
        };
        if changed && !c.closed.load(Ordering::SeqCst) {
            shared.push(EV_PATH, c.id, OK, p, addr);
        }
    }
}

async fn watch_end(shared: Arc<Shared>, c: Arc<Conn>, conn: Connection) {
    let reason = conn.closed().await;
    c.closed.store(true, Ordering::SeqCst);
    c.write_closed.store(true, Ordering::SeqCst);
    c.path.store(PATH_NONE, Ordering::SeqCst);
    let text = reason.to_string();
    // clean: closed by us, closed by the peer without an error, or ended in any way after the peer's stream had ended
    // cleanly (the peer's close can be lost, and its endpoint then answers the next packet with a reset)
    let clean = matches!(&reason, iroh::endpoint::ConnectionError::LocallyClosed)
        || matches!(&reason, iroh::endpoint::ConnectionError::ApplicationClosed(a) if a.error_code == 0u32.into())
        || c.fin_received.load(Ordering::SeqCst);
    {
        // the reader ends by itself; a reader still waiting for room is woken
        let mut b = lock(&c.inbuf);
        let was_empty = b.data.is_empty() && !b.eof;
        b.eof = true;
        drop(b);
        if was_empty {
            shared.push(EV_READABLE, c.id, OK, PATH_NONE, String::new());
        }
    }
    c.room.notify_waiters();
    shared.push(EV_CLOSED, c.id, if clean { OK } else { ERROR }, PATH_NONE, if clean { String::new() } else { text });
}

async fn accept_loop(ep: Endpoint, shared: Arc<Shared>) {
    while let Some(incoming) = ep.accept().await {
        let shared = shared.clone();
        runtime().spawn(async move {
            let opened = tokio::time::timeout(CONNECT_TIMEOUT, async {
                let accepting = incoming.accept().map_err(|e| e.to_string())?;
                let conn = accepting.await.map_err(|e| e.to_string())?;
                let (send, mut recv) = conn.accept_bi().await.map_err(|e| e.to_string())?;
                let mut m = [0u8; 4];
                recv.read_exact(&mut m).await.map_err(|e| e.to_string())?;
                if &m != MAGIC {
                    conn.close(1u32.into(), b"not a Live Sync stream");
                    return Err("not a Live Sync stream".to_string());
                }
                Ok::<_, String>((conn, send, recv))
            })
            .await;
            if let Ok(Ok((conn, send, recv))) = opened {
                if shared.closing.load(Ordering::SeqCst) {
                    conn.close(0u32.into(), b"closing");
                    return;
                }
                let id = shared.next_id.fetch_add(1, Ordering::SeqCst);
                let c = Conn::new(id);
                let peer = conn.remote_id().to_string();
                lock(&shared.conns).insert(id, c.clone());
                attach(&shared, &c, conn, send, recv);
                shared.push(EV_INCOMING, id, OK, c.path.load(Ordering::SeqCst), peer);
            }
        });
    }
}

fn relay_state(shared: &Shared, list: &[iroh::endpoint::RelayStatus]) -> (c_int, String) {
    let cert = shared.cert_failed.load(Ordering::SeqCst);
    for s in list {
        if s.is_connected() {
            return (OK, String::new());
        }
    }
    for s in list {
        if let Some(reason) = s.auth_denied_reason() {
            let code = if shared.has_secret { RELAY_DENIED } else { RELAY_NO_SECRET };
            return (code, format!("the server refused this device: {reason}"));
        }
        if s.is_protocol_incompatible() {
            return (RELAY_PROTOCOL, "the server speaks no relay protocol this library knows".into());
        }
    }
    if cert {
        return if shared.pinned {
            (RELAY_PIN, "the server's certificate does not have the pinned public key".into())
        } else {
            (RELAY_CERT, "the server's certificate is not valid for its name".into())
        };
    }
    for s in list {
        if let Some(e) = s.last_error() {
            return (RELAY_UNREACHABLE, e.to_string());
        }
    }
    (RELAY_CONNECTING, String::new())
}

async fn watch_relay(ep: Endpoint, shared: Arc<Shared>) {
    let mut w = ep.home_relay_status();
    let mut tick = tokio::time::interval(Duration::from_millis(500));
    loop {
        let list = w.get();
        let (mut code, mut text) = relay_state(&shared, &list);
        let changed = {
            let mut r = lock(&shared.relay);
            // a failure stays the state while the relay is tried again ("connecting" in between would flicker)
            if code == RELAY_CONNECTING && r.0 <= RELAY_PIN && r.0 >= RELAY_PROTOCOL {
                code = r.0;
                text = r.1.clone();
            }
            let changed = r.0 != code || r.1 != text;
            *r = (code, text.clone());
            changed
        };
        if changed {
            shared.push(EV_RELAY, 0, code, PATH_NONE, text);
        }
        // a certificate refused in the latency probe or the address discovery leaves the relay's own state unchanged:
        // look again every half second as well
        tokio::select! {
            r = w.updated() => if r.is_err() { break; },
            _ = tick.tick() => {}
        }
    }
}

// ---- the table's functions

extern "C" fn library_version() -> *const c_char {
    static V: OnceLock<CString> = OnceLock::new();
    V.get_or_init(|| CString::new(format!("qbwan {} (iroh 1.6.0)", env!("CARGO_PKG_VERSION"))).unwrap_or_default())
        .as_ptr()
}

extern "C" fn new_secret_key(out: *mut u8) -> c_int {
    guard(ERROR, || {
        if out.is_null() {
            return BAD_ARGS;
        }
        let mut b = [0u8; 32];
        if ring::rand::SecureRandom::fill(&ring::rand::SystemRandom::new(), &mut b).is_err() {
            return ERROR;
        }
        unsafe { std::ptr::copy_nonoverlapping(b.as_ptr(), out, 32) };
        OK
    })
}

extern "C" fn endpoint_id_of(key: *const u8, out: *mut c_char) -> c_int {
    guard(ERROR, || {
        if key.is_null() || out.is_null() {
            return BAD_ARGS;
        }
        let mut b = [0u8; 32];
        unsafe { std::ptr::copy_nonoverlapping(key, b.as_mut_ptr(), 32) };
        let id = SecretKey::from_bytes(&b).public().to_string();
        let dst = unsafe { std::slice::from_raw_parts_mut(out, 65) };
        put_text(dst, &id);
        OK
    })
}

extern "C" fn endpoint_new(params: *const EndpointParams, out: *mut *mut QbEndpoint) -> c_int {
    guard(ERROR, || {
        if params.is_null() || out.is_null() {
            return BAD_ARGS;
        }
        let p = unsafe { &*params };
        if (p.size as usize) < std::mem::size_of::<EndpointParams>() || p.secret_key.is_null() {
            return BAD_ARGS;
        }
        let mut key = [0u8; 32];
        unsafe { std::ptr::copy_nonoverlapping(p.secret_key, key.as_mut_ptr(), 32) };
        let secret_key = SecretKey::from_bytes(&key);
        let Some(url) = (unsafe { arg_str(p.relay_url) }) else { return BAD_ARGS };
        let Ok(relay_url) = RelayUrl::from_str(url) else { return BAD_ARGS };
        let pin = match unsafe { arg_str(p.relay_pin) } {
            Some(s) => match parse_pin(s) {
                Some(pin) => Some(pin),
                None => return BAD_ARGS,
            },
            None => None,
        };
        let token = unsafe { arg_str(p.relay_secret) }.map(str::to_owned);
        let quic = match p.relay_quic_port {
            0 => Some(DEFAULT_QUIC_PORT),
            n if (1..=65535).contains(&n) => Some(n as u16),
            _ => None,
        };
        let mut relay = RelayConfig::new(relay_url.clone(), quic.map(iroh_relay::RelayQuicConfig::new));
        if let Some(t) = &token {
            relay = relay.with_auth_token(t.clone());
        }

        let cert_failed = Arc::new(AtomicBool::new(false));
        let ca = {
            let failed = cert_failed.clone();
            match pin {
                Some(pin) => CaTlsConfig::custom_server_cert_verifier(Arc::new(move |provider| {
                    Ok(Arc::new(PinVerifier { pin, provider, failed: failed.clone() }) as Arc<dyn ServerCertVerifier>)
                })),
                None => CaTlsConfig::custom_server_cert_verifier(Arc::new(move |provider| {
                    let inner = CaTlsConfig::embedded().server_cert_verifier(provider)?;
                    Ok(Arc::new(RootsVerifier { inner, failed: failed.clone() }) as Arc<dyn ServerCertVerifier>)
                })),
            }
        };

        let shared = Arc::new(Shared {
            events: Mutex::new(VecDeque::new()),
            notify: Mutex::new(p.notify.map(|f| NotifyFn { f, user: p.user as usize })),
            conns: Mutex::new(HashMap::new()),
            next_id: AtomicU64::new(1),
            closing: AtomicBool::new(false),
            has_secret: token.is_some(),
            pinned: pin.is_some(),
            cert_failed,
            relay: Mutex::new((RELAY_CONNECTING, String::new())),
        });

        // no n0 relays, no DNS or pkarr lookup: the Minimal preset (only the crypto provider) and the one relay
        let mut b = Endpoint::builder(presets::Minimal)
            .secret_key(secret_key)
            .alpns(vec![ALPN.to_vec()])
            .relay_mode(RelayMode::Custom(RelayMap::from(relay)))
            .ca_tls_config(ca)
            .portmapper_config(PortmapperConfig::default());
        if p.test_flags & TEST_NO_DIRECT != 0 {
            b = b.clear_ip_transports();
        }
        let ep = match runtime().block_on(async { tokio::time::timeout(Duration::from_secs(20), b.bind()).await }) {
            Ok(Ok(ep)) => ep,
            Ok(Err(e)) => {
                set_global_error(&format!("the endpoint could not start: {e}"));
                return ERROR;
            }
            Err(_) => {
                set_global_error("the endpoint did not start within 20 s");
                return TIMEOUT;
            }
        };
        let tasks = vec![
            runtime().spawn(accept_loop(ep.clone(), shared.clone())),
            runtime().spawn(watch_relay(ep.clone(), shared.clone())),
        ];
        let qe = Box::new(QbEndpoint { ep, relay_url, shared, tasks, last_error: Mutex::new(CString::default()) });
        unsafe { *out = Box::into_raw(qe) };
        OK
    })
}

fn set_global_error(text: &str) {
    *lock(global_error()) = CString::new(text.replace('\0', " ")).unwrap_or_default();
}

fn global_error() -> &'static Mutex<CString> {
    static E: OnceLock<Mutex<CString>> = OnceLock::new();
    E.get_or_init(|| Mutex::new(CString::default()))
}

extern "C" fn endpoint_free(ep: *mut QbEndpoint) {
    guard((), || {
        if ep.is_null() {
            return;
        }
        let qe = unsafe { Box::from_raw(ep) };
        qe.shared.closing.store(true, Ordering::SeqCst);
        *lock(&qe.shared.notify) = None; // (taken under the lock: no notify runs after this line)
        for t in &qe.tasks {
            t.abort();
        }
        let conns: Vec<Arc<Conn>> = lock(&qe.shared.conns).drain().map(|(_, c)| c).collect();
        for c in &conns {
            if let Some(conn) = lock(&c.conn).take() {
                conn.close(0u32.into(), b"closing");
            }
            *lock(&c.out) = None;
            c.room.notify_waiters();
        }
        let e = qe.ep.clone();
        let _ = runtime().block_on(async move { tokio::time::timeout(Duration::from_millis(1500), e.close()).await });
    })
}

extern "C" fn endpoint_info(ep: *mut QbEndpoint, info: *mut EndpointInfo) -> c_int {
    guard(ERROR, || {
        if ep.is_null() || info.is_null() {
            return BAD_ARGS;
        }
        let qe = unsafe { &*ep };
        let i = unsafe { &mut *info };
        if (i.size as usize) < std::mem::size_of::<EndpointInfo>() {
            return BAD_ARGS;
        }
        put_text(&mut i.id, &qe.ep.id().to_string());
        let (code, text) = lock(&qe.shared.relay).clone();
        i.relay_status = code;
        put_text(&mut i.relay_text, &text);
        let addr = qe.ep.addr();
        let mut list = Vec::new();
        let (mut v4, mut v6) = (false, false);
        for a in addr.ip_addrs() {
            list.push(a.to_string());
            if is_public(&a.ip()) {
                if a.is_ipv4() {
                    v4 = true;
                } else {
                    v6 = true;
                }
            }
        }
        put_text(&mut i.addresses, &list.join(" "));
        i.has_public_ipv4 = v4 as c_int;
        i.has_public_ipv6 = v6 as c_int;
        i.port_mapping = 1;
        OK
    })
}

extern "C" fn poll_event(ep: *mut QbEndpoint, ev: *mut Event) -> c_int {
    guard(0, || {
        if ep.is_null() || ev.is_null() {
            return 0;
        }
        let qe = unsafe { &*ep };
        let e = unsafe { &mut *ev };
        if (e.size as usize) < std::mem::size_of::<Event>() {
            return 0;
        }
        let Some(x) = lock(&qe.shared.events).pop_front() else { return 0 };
        e.kind = x.kind;
        e.conn = x.conn;
        e.status = x.status;
        e.path = x.path;
        put_text(&mut e.text, &x.text);
        1
    })
}

extern "C" fn last_error(ep: *mut QbEndpoint) -> *const c_char {
    if ep.is_null() {
        return lock(global_error()).as_ptr();
    }
    let qe = unsafe { &*ep };
    lock(&qe.last_error).as_ptr()
}

extern "C" fn connect(ep: *mut QbEndpoint, peer: *const c_char, out: *mut u64) -> c_int {
    guard(ERROR, || {
        if ep.is_null() || out.is_null() {
            return BAD_ARGS;
        }
        let qe = unsafe { &*ep };
        let Some(peer) = (unsafe { arg_str(peer) }) else { return qe.fail(BAD_ARGS, "no endpoint id") };
        let Ok(id) = EndpointId::from_str(peer.trim()) else { return qe.fail(BAD_ARGS, "not an endpoint id") };
        let cid = qe.shared.next_id.fetch_add(1, Ordering::SeqCst);
        let c = Conn::new(cid);
        *lock(&c.peer) = Some(id);
        lock(&qe.shared.conns).insert(cid, c.clone());
        unsafe { *out = cid };
        let ep2 = qe.ep.clone();
        let shared = qe.shared.clone();
        let url = qe.relay_url.clone();
        runtime().spawn(async move {
            let opened = tokio::time::timeout(CONNECT_TIMEOUT, async {
                let addr = EndpointAddr::new(id).with_relay_url(url);
                let conn = ep2.connect(addr, ALPN).await.map_err(|e| e.to_string())?;
                let (mut send, recv) = conn.open_bi().await.map_err(|e| e.to_string())?;
                send.write_all(MAGIC).await.map_err(|e| e.to_string())?;
                Ok::<_, String>((conn, send, recv))
            })
            .await;
            let still_wanted = shared.conn(cid).is_some() && !shared.closing.load(Ordering::SeqCst);
            match opened {
                Ok(Ok((conn, send, recv))) if still_wanted => {
                    attach(&shared, &c, conn, send, recv);
                    shared.push(EV_CONNECTED, cid, OK, c.path.load(Ordering::SeqCst), String::new());
                }
                Ok(Ok((conn, _, _))) => conn.close(0u32.into(), b"not wanted"),
                Ok(Err(e)) => {
                    lock(&shared.conns).remove(&cid);
                    shared.push(EV_CONNECTED, cid, ERROR, PATH_NONE, e);
                }
                Err(_) => {
                    lock(&shared.conns).remove(&cid);
                    shared.push(EV_CONNECTED, cid, TIMEOUT, PATH_NONE, "no connection within 30 s".into());
                }
            }
        });
        OK
    })
}

extern "C" fn read(ep: *mut QbEndpoint, conn: u64, buf: *mut u8, len: i64) -> i64 {
    guard(ERROR as i64, || {
        if ep.is_null() || (buf.is_null() && len > 0) || len < 0 {
            return BAD_ARGS as i64;
        }
        let qe = unsafe { &*ep };
        let Some(c) = qe.shared.conn(conn) else { return UNKNOWN as i64 };
        let mut b = lock(&c.inbuf);
        if b.data.is_empty() {
            return if b.eof { CLOSED as i64 } else { WOULD_BLOCK as i64 };
        }
        let n = b.data.len().min(len as usize);
        let dst = unsafe { std::slice::from_raw_parts_mut(buf, n) };
        for (d, s) in dst.iter_mut().zip(b.data.drain(..n)) {
            *d = s;
        }
        let was_full = b.data.len() + n >= RECV_BUFFER;
        drop(b);
        if was_full {
            c.room.notify_waiters();
        }
        n as i64
    })
}

extern "C" fn write(ep: *mut QbEndpoint, conn: u64, data: *const u8, len: i64) -> i64 {
    guard(ERROR as i64, || {
        if ep.is_null() || (data.is_null() && len > 0) || len < 0 {
            return BAD_ARGS as i64;
        }
        let qe = unsafe { &*ep };
        let Some(c) = qe.shared.conn(conn) else { return UNKNOWN as i64 };
        if c.write_closed.load(Ordering::SeqCst) {
            return CLOSED as i64;
        }
        let out = lock(&c.out);
        let Some(tx) = out.as_ref() else { return WOULD_BLOCK as i64 }; // (still connecting)
        let room = SEND_BUFFER - c.pending.load(Ordering::SeqCst);
        if room <= 0 {
            c.want_writable.store(true, Ordering::SeqCst);
            return WOULD_BLOCK as i64;
        }
        let n = room.min(len);
        if n == 0 {
            return 0;
        }
        let v = unsafe { std::slice::from_raw_parts(data, n as usize) }.to_vec();
        c.pending.fetch_add(n, Ordering::SeqCst);
        if tx.send(Out::Data(v)).is_err() {
            c.pending.fetch_sub(n, Ordering::SeqCst);
            return CLOSED as i64;
        }
        if n < len {
            c.want_writable.store(true, Ordering::SeqCst);
        }
        n
    })
}

extern "C" fn pending(ep: *mut QbEndpoint, conn: u64) -> i64 {
    guard(ERROR as i64, || {
        if ep.is_null() {
            return BAD_ARGS as i64;
        }
        let qe = unsafe { &*ep };
        match qe.shared.conn(conn) {
            Some(c) => c.pending.load(Ordering::SeqCst).max(0),
            None => UNKNOWN as i64,
        }
    })
}

extern "C" fn close(ep: *mut QbEndpoint, conn: u64) -> c_int {
    guard(ERROR, || {
        if ep.is_null() {
            return BAD_ARGS;
        }
        let qe = unsafe { &*ep };
        let Some(c) = qe.shared.conn(conn) else { return UNKNOWN };
        if c.write_closed.swap(true, Ordering::SeqCst) {
            return OK;
        }
        let out = lock(&c.out).take();
        match out {
            Some(tx) => {
                let _ = tx.send(Out::Finish);
            }
            None => {
                // still connecting: the connection is dropped when it comes
                lock(&qe.shared.conns).remove(&conn);
            }
        }
        OK
    })
}

extern "C" fn path(ep: *mut QbEndpoint, conn: u64, addr: *mut c_char, addr_len: c_int) -> c_int {
    guard(ERROR, || {
        if ep.is_null() {
            return BAD_ARGS;
        }
        let qe = unsafe { &*ep };
        let Some(c) = qe.shared.conn(conn) else { return UNKNOWN };
        if !addr.is_null() && addr_len > 0 {
            let dst = unsafe { std::slice::from_raw_parts_mut(addr, addr_len as usize) };
            put_text(dst, &lock(&c.remote));
        }
        c.path.load(Ordering::SeqCst)
    })
}

extern "C" fn peer_id(ep: *mut QbEndpoint, conn: u64, out: *mut c_char) -> c_int {
    guard(ERROR, || {
        if ep.is_null() || out.is_null() {
            return BAD_ARGS;
        }
        let qe = unsafe { &*ep };
        let Some(c) = qe.shared.conn(conn) else { return UNKNOWN };
        let id = lock(&c.peer).map(|p| p.to_string()).unwrap_or_default();
        put_text(unsafe { std::slice::from_raw_parts_mut(out, 65) }, &id);
        OK
    })
}

extern "C" fn conn_free(ep: *mut QbEndpoint, conn: u64) {
    guard((), || {
        if ep.is_null() {
            return;
        }
        let qe = unsafe { &*ep };
        let Some(c) = lock(&qe.shared.conns).remove(&conn) else { return };
        *lock(&c.out) = None;
        if let Some(cn) = lock(&c.conn).take() {
            if !c.closed.load(Ordering::SeqCst) {
                cn.close(0u32.into(), b"freed");
            }
        }
        c.room.notify_waiters();
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn pins_and_addresses() {
        assert!(parse_pin(&"ab".repeat(32)).is_some());
        assert!(parse_pin("abc").is_none());
        assert!(is_public(&"8.8.8.8".parse().unwrap()));
        assert!(!is_public(&"192.168.1.2".parse().unwrap()));
        assert!(!is_public(&"100.64.1.2".parse().unwrap()));
        assert!(is_public(&"2a00:1450::1".parse().unwrap()));
        assert!(!is_public(&"fe80::1".parse().unwrap()));
        assert_eq!(hex_of(&[0xab, 0x01]), "ab01");
    }
}
