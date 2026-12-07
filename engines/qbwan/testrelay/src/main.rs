//! qbwan-testrelay: the relay of libqbwan's checks (1.0, item 164). iroh-relay's own server (the same code as the sync server of
//! item 165) with a self-signed certificate, a secret (shared token) and the sync server's limits; QUIC address discovery on.
//!
//!   qbwan-testrelay --secret <secret> [--bind 127.0.0.1] [--advertise <host>] [--control-port 0] [--info-file <path>]
//!
//! It prints one JSON line and writes it to --info-file: {"url", "pin", "secret", "quic_port", "control_port"}. "url" names
//! --advertise as the host (the emulator reaches the runner's 127.0.0.1 as 10.0.2.2); "pin" is the SHA-256 of the
//! certificate's SubjectPublicKeyInfo, as the install script prints it. The control port takes one command per line:
//! "stop" (the relay goes away, its ports are free), "start" (it comes back on the same ports), "info", "quit".
//! Never for the program: only the suites start it.

use std::{
    net::{IpAddr, Ipv4Addr, SocketAddr},
    num::NonZeroU32,
    sync::Arc,
};

use iroh_relay::server::{
    Access, AccessControl, CertConfig, ClientRateLimit, ClientRequest, Limits, QuicConfig, RelayConfig, Server,
    ServerConfig, TlsConfig,
};
use tokio::{
    io::{AsyncBufReadExt, AsyncWriteExt, BufReader},
    net::TcpListener,
    sync::Mutex,
};

#[derive(Debug)]
struct SharedToken(String);

impl AccessControl for SharedToken {
    async fn on_connect(&self, request: &ClientRequest) -> Access {
        match request.auth_token() {
            Some(token) if token == self.0 => Access::Allow,
            _ => Access::Deny { reason: None },
        }
    }
}

struct Setup {
    secret: String,
    cert: Vec<rustls::pki_types::CertificateDer<'static>>,
    key_der: Vec<u8>,
    https: SocketAddr,
    http: SocketAddr,
    quic: SocketAddr,
}

fn server_config(setup: &Setup) -> rustls::ServerConfig {
    let key = rustls::pki_types::PrivateKeyDer::from(rustls::pki_types::PrivatePkcs8KeyDer::from(setup.key_der.clone()));
    rustls::ServerConfig::builder_with_provider(iroh_relay::tls::default_provider())
        .with_safe_default_protocol_versions()
        .expect("TLS versions")
        .with_no_client_auth()
        .with_single_cert(setup.cert.clone(), key)
        .expect("the certificate")
}

async fn start(setup: &Setup) -> Result<Server, String> {
    // the sync server's limits (packaging/server/install-relay.sh, item 165)
    let mut limits = Limits::default();
    let mut rx = ClientRateLimit::new(NonZeroU32::new(16384).unwrap());
    rx.max_burst_bytes = NonZeroU32::new(262144);
    limits.client_rx = Some(rx);
    limits.accept_conn_limit = Some(5.0);
    limits.accept_conn_burst = Some(20);

    let mut relay = RelayConfig::new(setup.http);
    relay.tls = Some(TlsConfig::new(setup.https, CertConfig::Manual { server_config: server_config(setup) }));
    relay.limits = limits;
    relay.access = Arc::new(SharedToken(setup.secret.clone()));
    let mut quic = QuicConfig::new(setup.quic);
    quic.server_config = Some(server_config(setup));
    let mut config = ServerConfig::default();
    config.relay = Some(relay);
    config.quic = Some(quic);
    Server::spawn(config).await.map_err(|e| e.to_string())
}

fn arg(args: &[String], name: &str) -> Option<String> {
    args.iter().position(|a| a == name).and_then(|i| args.get(i + 1)).cloned()
}

#[tokio::main(flavor = "multi_thread", worker_threads = 2)]
async fn main() {
    let args: Vec<String> = std::env::args().collect();
    let Some(secret) = arg(&args, "--secret") else {
        eprintln!("usage: qbwan-testrelay --secret <secret> [--bind 127.0.0.1] [--advertise <host>] [--control-port 0] [--info-file <path>]");
        std::process::exit(2);
    };
    let bind: IpAddr = arg(&args, "--bind").and_then(|s| s.parse().ok()).unwrap_or(IpAddr::V4(Ipv4Addr::LOCALHOST));
    let advertise = arg(&args, "--advertise").unwrap_or_else(|| bind.to_string());
    let control_port: u16 = arg(&args, "--control-port").and_then(|s| s.parse().ok()).unwrap_or(0);

    let names = vec!["localhost".to_string(), "127.0.0.1".to_string(), "10.0.2.2".to_string(), "::1".to_string(), advertise.clone()];
    let cert = rcgen::generate_simple_self_signed(names).expect("a self-signed certificate");
    let pin = ring::digest::digest(&ring::digest::SHA256, &rcgen::PublicKeyData::subject_public_key_info(&cert.signing_key));
    let pin: String = pin.as_ref().iter().map(|b| format!("{b:02x}")).collect();

    let mut setup = Setup {
        secret: secret.clone(),
        cert: vec![cert.cert.der().clone()],
        key_der: cert.signing_key.serialize_der(),
        https: SocketAddr::new(bind, 0),
        http: SocketAddr::new(bind, 0),
        quic: SocketAddr::new(bind, 0),
    };
    let server = match start(&setup).await {
        Ok(s) => s,
        Err(e) => {
            eprintln!("the relay did not start: {e}");
            std::process::exit(1);
        }
    };
    setup.https = server.https_addr().expect("the HTTPS address");
    setup.http = server.http_addr().expect("the HTTP address");
    setup.quic = server.quic_addr().expect("the QUIC address");

    let control = TcpListener::bind(SocketAddr::new(bind, control_port)).await.expect("the control port");
    let host = if advertise.contains(':') { format!("[{advertise}]") } else { advertise.clone() };
    let info = format!(
        "{{\"url\":\"https://{}:{}\",\"pin\":\"{}\",\"secret\":\"{}\",\"quic_port\":{},\"control_port\":{}}}",
        host,
        setup.https.port(),
        pin,
        secret,
        setup.quic.port(),
        control.local_addr().expect("the control address").port()
    );
    println!("{info}");
    if let Some(f) = arg(&args, "--info-file") {
        std::fs::write(&f, format!("{info}\n")).expect("the info file");
    }

    let setup = Arc::new(setup);
    let server = Arc::new(Mutex::new(Some(server)));
    loop {
        let Ok((sock, _)) = control.accept().await else { continue };
        let (setup, server, info) = (setup.clone(), server.clone(), info.clone());
        tokio::spawn(async move {
            let (r, mut w) = sock.into_split();
            let mut lines = BufReader::new(r).lines();
            while let Ok(Some(line)) = lines.next_line().await {
                let answer = match line.trim() {
                    "stop" => {
                        let s = server.lock().await.take();
                        if let Some(s) = s {
                            let _ = s.shutdown().await;
                        }
                        "stopped".to_string()
                    }
                    "start" => {
                        let mut g = server.lock().await;
                        if g.is_none() {
                            match start(&setup).await {
                                Ok(s) => {
                                    *g = Some(s);
                                    "started".to_string()
                                }
                                Err(e) => format!("error: {e}"),
                            }
                        } else {
                            "started".to_string()
                        }
                    }
                    "info" => info.clone(),
                    "quit" => {
                        let _ = w.write_all(b"bye\n").await;
                        std::process::exit(0);
                    }
                    other => format!("error: unknown command {other}"),
                };
                if w.write_all(format!("{answer}\n").as_bytes()).await.is_err() {
                    break;
                }
            }
        });
    }
}
