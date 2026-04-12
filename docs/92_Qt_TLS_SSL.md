# 92. Qt TLS / SSL — QSslSocket & QSslConfiguration

- **Architecture** — ASCII diagrams showing the class stack (QSslSocket → backend → TCP) and the TLS handshake sequence
- **QSslConfiguration** — protocol selection, cipher filtering, CA trust stores, and loading client certs/keys for mTLS
- **QSslSocket** — both client mode (`connectToHostEncrypted`) and server mode (`startServerEncryption` via `incomingConnection`)
- **Certificate Pinning** — both SHA-256 fingerprint pinning and the more renewal-resilient SPKI hash method
- **Peer Certificate Verification** — the four verify modes, manual cert inspection, and a chain-depth diagram
- **Backend Selection** — runtime query and switching between OpenSSL, Schannel, and SecureTransport, with a feature comparison table
- **SSL Error Handling** — strict production handling, selective dev-mode ignoring, and a decision-flow diagram
- **Complete client and server examples** — production-quality code with mTLS, pinning, and proper signal wiring
- **Summary table** — quick reference covering classes, best practices, and common mistakes

---

## Table of Contents

1. [Introduction](#introduction)
2. [TLS/SSL Architecture Overview](#architecture)
3. [QSslConfiguration — The Central Control Object](#qsslconfiguration)
4. [QSslSocket — Encrypted TCP Communication](#qsslsocket)
5. [Certificate Pinning](#certificate-pinning)
6. [Verifying Peer Certificates](#verifying-peer-certificates)
7. [Choosing a TLS Backend](#choosing-a-tls-backend)
8. [Handling SSL Errors](#handling-ssl-errors)
9. [Complete Client Example](#complete-client-example)
10. [Complete Server Example](#complete-server-example)
11. [Summary](#summary)

---

## 1. Introduction <a name="introduction"></a>

Qt's TLS/SSL support allows Qt applications to establish encrypted, authenticated network
connections. The two primary classes are:

- **`QSslSocket`** — a `QTcpSocket` subclass that wraps a TCP socket with TLS/SSL encryption.
- **`QSslConfiguration`** — a value class holding all TLS parameters: certificates, keys,
  ciphers, protocols, and backend options.

Additional supporting classes include `QSslCertificate`, `QSslKey`, `QSslCipher`,
`QSslError`, and `QSslEllipticCurve`.

**Required module in .pro / CMakeLists.txt:**

```qmake
# qmake
QT += network
```

```cmake
# CMake
find_package(Qt6 REQUIRED COMPONENTS Network)
target_link_libraries(MyApp PRIVATE Qt6::Network)
```

---

## 2. TLS/SSL Architecture Overview <a name="architecture"></a>

```
  Application Layer
  ┌──────────────────────────────────────────────────────────┐
  │              QSslSocket  (client or server mode)         │
  │                                                          │
  │  ┌─────────────────────────────────────────────────┐     │
  │  │           QSslConfiguration                     │     │
  │  │  ┌──────────────┐  ┌──────────────────────┐     │     │
  │  │  │  Protocol    │  │  Certificates / Keys │     │     │
  │  │  │  TLS 1.2/1.3 │  │  QSslCertificate     │     │     │
  │  │  └──────────────┘  │  QSslKey             │     │     │
  │  │  ┌──────────────┐  └──────────────────────┘     │     │
  │  │  │  Ciphers     │  ┌──────────────────────┐     │     │
  │  │  │  QSslCipher  │  │  CA Certificate Store│     │     │
  │  │  └──────────────┘  └──────────────────────┘     │     │
  │  └─────────────────────────────────────────────────┘     │
  │                                                          │
  │  Signals: encrypted() / sslErrors() / readyRead()        │
  └──────────────────────────────────────────────────────────┘
           │
           ▼
  ┌─────────────────────────────────┐
  │   TLS Backend (plugin layer)    │
  │  ┌──────────┐ ┌──────────────┐  │
  │  │ OpenSSL  │ │  Schannel    │  │
  │  │(Linux/   │ │  (Windows)   │  │
  │  │ macOS/   │ └──────────────┘  │
  │  │ Windows) │ ┌──────────────┐  │
  │  └──────────┘ │SecureTransp. │  │
  │               │  (macOS/iOS) │  │
  │               └──────────────┘  │
  └─────────────────────────────────┘
           │
           ▼
  ┌─────────────────────────────────┐
  │       TCP Layer  (QTcpSocket)   │
  └─────────────────────────────────┘
           │
           ▼
  ┌─────────────────────────────────┐
  │    Network  (IP / Ethernet)     │
  └─────────────────────────────────┘
```

### TLS Handshake Flow

```
  Client                                 Server
    │                                       │
    │──── ClientHello (versions, ciphers) ─►│
    │◄─── ServerHello + Certificate ────────│
    │◄─── (optional) CertificateRequest ────│
    │◄─── ServerHelloDone ──────────────────│
    │                                       │
    │  [Client verifies server certificate] │
    │  [Optional: client sends its cert]    │
    │                                       │
    │──── ClientKeyExchange ───────────────►│
    │──── ChangeCipherSpec ────────────────►│
    │──── Finished ────────────────────────►│
    │◄─── ChangeCipherSpec ─────────────────│
    │◄─── Finished ─────────────────────────│
    │                                       │
    │  ====== Encrypted data exchange ====  │
    │◄════════════════════════════════════► │
```

---

## 3. QSslConfiguration — The Central Control Object <a name="qsslconfiguration"></a>

`QSslConfiguration` is a **value type** (implicitly shared) that bundles all TLS settings.
It is passed to `QSslSocket` before the handshake.

### 3.1 Creating a Default Configuration

```cpp
#include <QSslConfiguration>
#include <QSslSocket>

// Start from the system default (recommended)
QSslConfiguration config = QSslConfiguration::defaultConfiguration();

// Or start from an empty slate
QSslConfiguration config2;
config2.setProtocol(QSsl::TlsV1_3);
```

### 3.2 Setting the Protocol Version

```cpp
// Allow only TLS 1.2 and above (secure minimum for production)
config.setProtocol(QSsl::TlsV1_2OrLater);

// Prefer TLS 1.3 exclusively
config.setProtocol(QSsl::TlsV1_3);

// Accept TLS 1.2 or TLS 1.3
config.setProtocol(QSsl::TlsV1_2OrLater);

// INSECURE — only for testing legacy systems
// config.setProtocol(QSsl::AnyProtocol);
```

| Enum Value                  | Meaning                                   |
|-----------------------------|-------------------------------------------|
| `QSsl::TlsV1_2`             | Exactly TLS 1.2                           |
| `QSsl::TlsV1_2OrLater`      | TLS 1.2 or any newer version (recommended)|
| `QSsl::TlsV1_3`             | Exactly TLS 1.3                           |
| `QSsl::TlsV1_3OrLater`      | TLS 1.3 or newer                          |
| `QSsl::SecureProtocols`     | Qt-defined "safe" protocols               |
| `QSsl::AnyProtocol`         | Allows everything — **insecure**          |

### 3.3 Ciphers

```cpp
// Use only a strong cipher suite (TLS 1.3 names)
QList<QSslCipher> ciphers = QSslConfiguration::supportedCiphers();

// Filter to only ECDHE + AES-GCM or ChaCha20
QList<QSslCipher> strong;
for (const QSslCipher &c : ciphers) {
    if (c.name().contains("ECDHE") &&
       (c.name().contains("AES128-GCM") || c.name().contains("CHACHA20"))) {
        strong.append(c);
    }
}
config.setCiphers(strong);
```

### 3.4 Loading CA Certificates (Trust Store)

```cpp
// Add a custom CA certificate (e.g., internal corporate CA)
QSslCertificate caCert;
QList<QSslCertificate> caCerts =
    QSslCertificate::fromPath(":/certs/corporate_ca.pem", QSsl::Pem);

if (caCerts.isEmpty()) {
    qWarning() << "Failed to load CA certificate!";
} else {
    // Merge with system CAs
    QList<QSslCertificate> all = config.caCertificates();
    all.append(caCerts);
    config.setCaCertificates(all);
}

// Alternatively, replace the trust store entirely (strict mode)
config.setCaCertificates(caCerts);
```

### 3.5 Loading Client Certificate and Key (Mutual TLS / mTLS)

```cpp
// Load the client certificate
QList<QSslCertificate> clientCerts =
    QSslCertificate::fromPath(":/certs/client.pem", QSsl::Pem);
if (!clientCerts.isEmpty())
    config.setLocalCertificate(clientCerts.first());

// Load the private key (password-protected or plain)
QFile keyFile(":/certs/client_key.pem");
keyFile.open(QIODevice::ReadOnly);
QSslKey privateKey(&keyFile, QSsl::Rsa, QSsl::Pem,
                   QSsl::PrivateKey, "keypassword");
if (privateKey.isNull()) {
    qWarning() << "Failed to load private key!";
} else {
    config.setPrivateKey(privateKey);
}
```

---

## 4. QSslSocket — Encrypted TCP Communication <a name="qsslsocket"></a>

`QSslSocket` can operate in **client** mode (connecting to a server) or **server** mode
(accepting an incoming connection and upgrading it to TLS).

### 4.1 Client Mode — Connect with TLS

```cpp
#include <QSslSocket>
#include <QSslConfiguration>

class TlsClient : public QObject
{
    Q_OBJECT
public:
    explicit TlsClient(QObject *parent = nullptr) : QObject(parent)
    {
        m_socket = new QSslSocket(this);

        // Configure TLS
        QSslConfiguration config = QSslConfiguration::defaultConfiguration();
        config.setProtocol(QSsl::TlsV1_2OrLater);
        m_socket->setSslConfiguration(config);

        // Wire up signals
        connect(m_socket, &QSslSocket::encrypted,
                this,     &TlsClient::onEncrypted);
        connect(m_socket, &QSslSocket::readyRead,
                this,     &TlsClient::onReadyRead);
        connect(m_socket, QOverload<const QList<QSslError>&>::of(&QSslSocket::sslErrors),
                this,     &TlsClient::onSslErrors);
        connect(m_socket, &QSslSocket::disconnected,
                this,     &TlsClient::onDisconnected);
    }

    void connectToHost(const QString &host, quint16 port)
    {
        // connectToHostEncrypted starts TLS immediately after TCP connect
        m_socket->connectToHostEncrypted(host, port);
    }

private slots:
    void onEncrypted()
    {
        qDebug() << "TLS handshake complete. Cipher:"
                 << m_socket->sessionCipher().name();

        // Now safe to send data
        m_socket->write("GET / HTTP/1.1\r\nHost: example.com\r\n\r\n");
    }

    void onReadyRead()
    {
        QByteArray data = m_socket->readAll();
        qDebug() << "Received:" << data.left(200);
    }

    void onSslErrors(const QList<QSslError> &errors)
    {
        for (const QSslError &e : errors)
            qWarning() << "SSL Error:" << e.errorString();
        // Do NOT call ignoreSslErrors() in production unless you handle them!
    }

    void onDisconnected()
    {
        qDebug() << "Disconnected.";
    }

private:
    QSslSocket *m_socket;
};
```

### 4.2 Server Mode — Upgrade an Incoming TCP Connection to TLS

```cpp
#include <QTcpServer>
#include <QSslSocket>
#include <QSslKey>

class TlsServer : public QTcpServer
{
    Q_OBJECT
public:
    explicit TlsServer(QObject *parent = nullptr) : QTcpServer(parent)
    {
        // Load server certificate chain
        m_serverCert = QSslCertificate::fromPath(":/certs/server.pem",
                                                  QSsl::Pem).first();

        // Load server private key
        QFile keyFile(":/certs/server_key.pem");
        keyFile.open(QIODevice::ReadOnly);
        m_serverKey = QSslKey(&keyFile, QSsl::Rsa, QSsl::Pem,
                               QSsl::PrivateKey);
    }

protected:
    // Override incomingConnection to use QSslSocket instead of QTcpSocket
    void incomingConnection(qintptr socketDescriptor) override
    {
        QSslSocket *sslSocket = new QSslSocket(this);

        // Configure TLS parameters
        QSslConfiguration config = QSslConfiguration::defaultConfiguration();
        config.setProtocol(QSsl::TlsV1_2OrLater);
        config.setLocalCertificate(m_serverCert);
        config.setPrivateKey(m_serverKey);

        // Optional: require client certificate (mTLS)
        config.setPeerVerifyMode(QSslSocket::VerifyPeer);

        sslSocket->setSslConfiguration(config);

        // Assign the incoming raw TCP descriptor
        if (!sslSocket->setSocketDescriptor(socketDescriptor)) {
            delete sslSocket;
            return;
        }

        connect(sslSocket, &QSslSocket::encrypted,
                this, [sslSocket]() {
                    qDebug() << "Client connected and encrypted.";
                    sslSocket->write("220 Welcome\r\n");
                });

        connect(sslSocket, QOverload<const QList<QSslError>&>::of(
                    &QSslSocket::sslErrors),
                this, [sslSocket](const QList<QSslError> &errors) {
                    for (const QSslError &e : errors)
                        qWarning() << "Server SSL Error:" << e.errorString();
                    sslSocket->disconnectFromHost();
                });

        // Start the TLS handshake (server-side)
        sslSocket->startServerEncryption();
    }

private:
    QSslCertificate m_serverCert;
    QSslKey         m_serverKey;
};
```

---

## 5. Certificate Pinning <a name="certificate-pinning"></a>

Certificate pinning means your application **rejects** any server certificate not matching
a known, expected certificate — even if the certificate is signed by a trusted CA. This
guards against compromised CAs or man-in-the-middle attacks.

```
  Certificate Pinning Decision Tree
  ──────────────────────────────────

  Connection request arrives
           │
           ▼
  TLS handshake: server sends cert
           │
           ▼
  ┌────────────────────────────┐
  │  Does cert match pin?      │
  │  (Compare fingerprint or   │
  │   public key hash)         │
  └────────────┬───────────────┘
               │
       ┌───────┴────────┐
      YES               NO
       │                │
       ▼                ▼
  Allow            Reject — emit sslErrors
  connection       or call abort()
```

### 5.1 Pin by Certificate Fingerprint (SHA-256)

```cpp
void TlsClient::onEncrypted()
{
    // ── Step 1: obtain the peer's certificate ──
    QSslCertificate peerCert = m_socket->peerCertificate();

    if (peerCert.isNull()) {
        qWarning() << "No peer certificate presented — aborting!";
        m_socket->abort();
        return;
    }

    // ── Step 2: compute its SHA-256 fingerprint ──
    QByteArray fingerprint =
        peerCert.digest(QCryptographicHash::Sha256).toHex();

    // ── Step 3: compare to the pinned value (stored at build time) ──
    const QByteArray pinnedFingerprint =
        "3a9b2f4c1d8e6f7a0b5c4d3e2f1a0b9c"
        "8d7e6f5a4b3c2d1e0f9a8b7c6d5e4f3a";  // example

    if (fingerprint != pinnedFingerprint) {
        qCritical() << "Certificate pinning FAILED!"
                    << "Expected:" << pinnedFingerprint
                    << "Got:"      << fingerprint;
        m_socket->abort();
        return;
    }

    qDebug() << "Certificate pin verified — connection trusted.";
    m_socket->write("GET / HTTP/1.1\r\nHost: api.example.com\r\n\r\n");
}
```

### 5.2 Pin by Public Key Hash (More Resilient to Certificate Renewal)

```cpp
void verifyPublicKeyPin(QSslSocket *socket)
{
    QSslCertificate cert = socket->peerCertificate();

    // Extract the DER-encoded SubjectPublicKeyInfo blob
    QByteArray spki = cert.publicKey().toDer();

    // Hash it with SHA-256
    QByteArray spkiHash =
        QCryptographicHash::hash(spki, QCryptographicHash::Sha256).toBase64();

    // Known good SPKI hash for api.example.com (like HPKP)
    const QByteArray pinnedSpki = "abc123...base64encodedSHA256hash...==";

    if (spkiHash != pinnedSpki) {
        qCritical() << "SPKI pin mismatch — aborting!";
        socket->abort();
    }
}
```

---

## 6. Verifying Peer Certificates <a name="verifying-peer-certificates"></a>

Qt provides both automatic (CA-based) and manual peer certificate verification.

### 6.1 Peer Verify Modes

```cpp
// Full verification — verify peer cert is valid and signed by a known CA (default for clients)
config.setPeerVerifyMode(QSslSocket::VerifyPeer);

// No verification — INSECURE, only for testing
config.setPeerVerifyMode(QSslSocket::VerifyNone);

// Query mode — errors are emitted but connection proceeds
config.setPeerVerifyMode(QSslSocket::QueryPeer);

// AutoVerifyPeer — VerifyPeer for clients, QueryPeer for servers (Qt default)
config.setPeerVerifyMode(QSslSocket::AutoVerifyPeer);
```

### 6.2 Manual Certificate Inspection

```cpp
void inspectPeerCertificate(QSslSocket *socket)
{
    QSslCertificate cert = socket->peerCertificate();

    qDebug() << "Subject CN  :" << cert.subjectInfo(QSslCertificate::CommonName);
    qDebug() << "Issuer  CN  :" << cert.issuerInfo(QSslCertificate::CommonName);
    qDebug() << "Valid From  :" << cert.effectiveDate().toString();
    qDebug() << "Valid Until :" << cert.expiryDate().toString();
    qDebug() << "Serial No   :" << cert.serialNumber();
    qDebug() << "Is valid?   :" << !cert.isNull();
    qDebug() << "Expired?    :" << (cert.expiryDate() < QDateTime::currentDateTimeUtc());

    // Check Subject Alternative Names (SAN) — important for HTTPS
    QStringList sanDns = cert.subjectAlternativeNames().values(QSsl::DnsEntry);
    qDebug() << "SAN DNS     :" << sanDns;

    // Walk the certificate chain
    QList<QSslCertificate> chain = socket->peerCertificateChain();
    qDebug() << "Chain depth :" << chain.size();
    for (int i = 0; i < chain.size(); ++i) {
        qDebug() << QString("  [%1] %2").arg(i)
                        .arg(chain[i].subjectInfo(QSslCertificate::CommonName).join(", "));
    }
}
```

### 6.3 Certificate Validity Diagram

```
  Certificate Chain Verification
  ────────────────────────────────

  ┌─────────────────────────┐
  │  Root CA (self-signed)  │  ◄── Trusted anchor (in OS / Qt CA store)
  │  e.g. DigiCert Root G5  │
  └────────────┬────────────┘
               │ signs
               ▼
  ┌─────────────────────────┐
  │  Intermediate CA        │  ◄── Optional; improves revocation
  │  e.g. DigiCert TLS CA   │
  └────────────┬────────────┘
               │ signs
               ▼
  ┌─────────────────────────┐
  │  Leaf Certificate       │  ◄── Sent by server in TLS handshake
  │  CN=api.example.com     │
  │  SAN=api.example.com    │
  │  Valid: 2024-01 to      │
  │         2025-01         │
  └─────────────────────────┘

  Qt checks:
  [✓] Chain builds to a trusted root
  [✓] Each certificate has not expired
  [✓] Hostname matches CN or SAN
  [✓] No certificate is revoked (if OCSP/CRL enabled)
```

---

## 7. Choosing a TLS Backend <a name="choosing-a-tls-backend"></a>

Qt 6.1+ provides a pluggable TLS backend system. The backend is a Qt plugin loaded at runtime.

```
  Qt TLS Backend Selection

  Platform           │  Available Backends          │  Default
  ───────────────────┼──────────────────────────────┼──────────────────
  Linux              │  OpenSSL                     │  OpenSSL
  macOS              │  OpenSSL, SecureTransport    │  OpenSSL (if avail)
  iOS                │  SecureTransport             │  SecureTransport
  Windows            │  OpenSSL, Schannel           │  Schannel (Qt 6.1+)
  Android            │  OpenSSL                     │  OpenSSL
```

### 7.1 Querying Available and Active Backends

```cpp
#include <QSslSocket>
#include <QTlsBackend>

void checkBackend()
{
    // List all backends compiled/available as plugins
    const QStringList backends = QTlsBackend::availableBackendNames();
    qDebug() << "Available TLS backends:" << backends;

    // The currently active backend name
    qDebug() << "Active backend:"
             << QSslSocket::activeBackend();

    // Check if TLS is supported at all
    if (!QSslSocket::supportsSsl()) {
        qCritical() << "No TLS support available on this platform!";
        return;
    }

    qDebug() << "SSL Library Version:"
             << QSslSocket::sslLibraryVersionString();
    qDebug() << "SSL Library Build:"
             << QSslSocket::sslLibraryBuildVersionString();
}
```

### 7.2 Selecting a Specific Backend at Runtime

```cpp
// Must be called BEFORE any QSslSocket or QSslConfiguration is used
// (i.e., before the event loop starts, in main())

bool ok = QSslSocket::setActiveBackend("openssl");
if (!ok)
    qWarning() << "Could not switch to OpenSSL backend";

// Or use Schannel on Windows
// QSslSocket::setActiveBackend("schannel");

// Or use SecureTransport on macOS/iOS
// QSslSocket::setActiveBackend("securetransport");
```

### 7.3 Backend Feature Differences

```
  Feature                 │ OpenSSL │ Schannel │ SecureTransport
  ────────────────────────┼─────────┼──────────┼────────────────
  TLS 1.3                 │  Yes    │  Yes*    │  Yes
  Custom cipher suites    │  Yes    │  Limited │  Limited
  Certificate pinning     │  Yes    │  Yes     │  Yes
  OCSP stapling           │  Yes    │  Yes     │  Yes
  PKCS#11 (HSM)           │  Yes    │  No      │  No
  DTLS (UDP)              │  Yes    │  No      │  No
  Client cert auth (mTLS) │  Yes    │  Yes     │  Yes
  Platform cert store     │  No     │  Yes     │  Yes

  * Windows 11 / Server 2022+
```

---

## 8. Handling SSL Errors <a name="handling-ssl-errors"></a>

The `sslErrors()` signal is emitted before the handshake completes if Qt detects certificate
or protocol problems. You must **either** fix the configuration or explicitly ignore errors.

### 8.1 Common SSL Error Types

```
  QSslError::NoError                        — No error
  QSslError::CertificateExpired             — Cert past expiry date
  QSslError::SelfSignedCertificate          — Cert not signed by trusted CA
  QSslError::SelfSignedCertificateInChain   — Chain has self-signed root not in store
  QSslError::HostNameMismatch               — CN/SAN doesn't match hostname
  QSslError::CertificateUntrusted           — CA not in trust store
  QSslError::UnableToGetLocalIssuerCert     — Intermediate CA cert missing
  QSslError::InvalidCaCertificate           — CA cert is invalid
  QSslError::CertificateRevoked             — Cert on CRL
  QSslError::NoPeerCertificate              — No cert presented
```

### 8.2 Strict Error Handling (Production)

```cpp
connect(m_socket,
        QOverload<const QList<QSslError>&>::of(&QSslSocket::sslErrors),
        this,
        [this](const QList<QSslError> &errors) {
            qCritical() << "SSL handshake failed with" << errors.size() << "error(s):";
            for (const QSslError &err : errors) {
                qCritical() << " -" << err.errorString();
                qCritical() << "   Certificate:"
                            << err.certificate().subjectInfo(
                               QSslCertificate::CommonName);
            }
            // Abort — do NOT proceed with an untrusted connection
            m_socket->abort();
            emit connectionFailed("TLS handshake error");
        });
```

### 8.3 Selective Error Ignoring (e.g., Self-Signed Cert in Dev/Test)

```cpp
connect(m_socket,
        QOverload<const QList<QSslError>&>::of(&QSslSocket::sslErrors),
        this,
        [this](const QList<QSslError> &errors) {
            QList<QSslError> ignored;
            QList<QSslError> fatal;

            for (const QSslError &err : errors) {
                switch (err.error()) {
                // Only ignore these in controlled dev/test environments
                case QSslError::SelfSignedCertificate:
                case QSslError::SelfSignedCertificateInChain:
                    qWarning() << "[DEV] Ignoring self-signed cert error";
                    ignored.append(err);
                    break;
                default:
                    fatal.append(err);
                    break;
                }
            }

            if (!fatal.isEmpty()) {
                qCritical() << "Fatal SSL errors — aborting!";
                m_socket->abort();
                return;
            }

            if (!ignored.isEmpty()) {
                // Tell Qt to proceed despite these specific errors
                m_socket->ignoreSslErrors(ignored);
            }
        });
```

### 8.4 Pre-ignoring Known Errors Before Connect

```cpp
// If you know in advance you're connecting to a host with a self-signed cert:
QList<QSslError> expectedErrors;
expectedErrors << QSslError(QSslError::SelfSignedCertificate);

// Pre-authorize only these specific errors
m_socket->ignoreSslErrors(expectedErrors);

// Then connect — the pre-specified errors won't abort the handshake
m_socket->connectToHostEncrypted("dev-server.local", 8443);
```

### 8.5 Error Handling Flow

```
  sslErrors() signal emitted
           │
           ▼
  ┌─────────────────────────────────────────┐
  │  Inspect each QSslError                 │
  │                                         │
  │  for (const QSslError &e : errors) {    │
  │      e.error()       // error code      │
  │      e.errorString() // human text      │
  │      e.certificate() // which cert      │
  │  }                                      │
  └──────────────┬──────────────────────────┘
                 │
        ┌────────┴───────────┐
        │                    │
        ▼                    ▼
  All errors            Any fatal errors
  are acceptable        present?
  (e.g. dev cert)            │
        │                    ▼
        ▼               socket->abort()
  ignoreSslErrors(list) ──────────────►  Connection refused
        │
        ▼
  Handshake continues
        │
        ▼
  encrypted() signal ──► Safe to read/write
```

---

## 9. Complete Client Example <a name="complete-client-example"></a>

This example demonstrates a production-quality TLS client with certificate pinning,
peer verification, and robust error handling.

```cpp
// tlsclient.h
#pragma once
#include <QObject>
#include <QSslSocket>
#include <QSslConfiguration>

class TlsClient : public QObject
{
    Q_OBJECT
public:
    explicit TlsClient(QObject *parent = nullptr);

    void connectSecure(const QString &host, quint16 port);

signals:
    void dataReceived(const QByteArray &data);
    void connectionFailed(const QString &reason);
    void connected();

private slots:
    void onEncrypted();
    void onReadyRead();
    void onSslErrors(const QList<QSslError> &errors);
    void onDisconnected();
    void onError(QAbstractSocket::SocketError error);

private:
    bool verifyPinning();

    QSslSocket *m_socket    = nullptr;
    QString     m_host;

    // SHA-256 fingerprint of the expected server certificate
    // Obtain with: openssl x509 -fingerprint -sha256 -in server.pem
    static constexpr const char *PinnedFingerprint =
        "aa:bb:cc:dd:ee:ff:00:11:22:33:44:55:66:77:88:99:"
        "aa:bb:cc:dd:ee:ff:00:11:22:33:44:55:66:77:88:99";
};
```

```cpp
// tlsclient.cpp
#include "tlsclient.h"
#include <QSslCertificate>
#include <QSslKey>
#include <QFile>
#include <QDebug>

TlsClient::TlsClient(QObject *parent) : QObject(parent)
{
    m_socket = new QSslSocket(this);

    connect(m_socket, &QSslSocket::encrypted,
            this,     &TlsClient::onEncrypted);
    connect(m_socket, &QSslSocket::readyRead,
            this,     &TlsClient::onReadyRead);
    connect(m_socket, QOverload<const QList<QSslError>&>::of(
                &QSslSocket::sslErrors),
            this, &TlsClient::onSslErrors);
    connect(m_socket, &QSslSocket::disconnected,
            this,     &TlsClient::onDisconnected);
    connect(m_socket, QOverload<QAbstractSocket::SocketError>::of(
                &QAbstractSocket::errorOccurred),
            this, &TlsClient::onError);
}

void TlsClient::connectSecure(const QString &host, quint16 port)
{
    m_host = host;

    // Build TLS configuration
    QSslConfiguration config = QSslConfiguration::defaultConfiguration();
    config.setProtocol(QSsl::TlsV1_2OrLater);

    // Load custom CA if using private PKI
    QList<QSslCertificate> caCerts =
        QSslCertificate::fromPath(":/certs/ca_bundle.pem", QSsl::Pem);
    if (!caCerts.isEmpty()) {
        auto all = config.caCertificates();
        all.append(caCerts);
        config.setCaCertificates(all);
    }

    // Enforce peer verification
    config.setPeerVerifyMode(QSslSocket::VerifyPeer);

    m_socket->setSslConfiguration(config);
    m_socket->connectToHostEncrypted(host, port);
}

void TlsClient::onEncrypted()
{
    // ── Certificate pinning check ──────────────────────────────
    QSslCertificate cert = m_socket->peerCertificate();
    if (cert.isNull()) {
        qCritical() << "No peer certificate — aborting";
        m_socket->abort();
        emit connectionFailed("No peer certificate");
        return;
    }

    // Format: "AA:BB:CC:..." upper-case hex with colons
    QString fingerprint =
        cert.digest(QCryptographicHash::Sha256)
            .toHex(':').toUpper();

    if (fingerprint != QString(PinnedFingerprint).toUpper()) {
        qCritical() << "Certificate pin FAILED";
        qCritical() << "  Expected:" << PinnedFingerprint;
        qCritical() << "  Got:     " << fingerprint;
        m_socket->abort();
        emit connectionFailed("Certificate pin mismatch");
        return;
    }

    qDebug() << "Connected & encrypted to" << m_host;
    qDebug() << "Cipher:" << m_socket->sessionCipher().name();
    qDebug() << "Protocol:" << m_socket->sessionProtocol();
    emit connected();
}

void TlsClient::onReadyRead()
{
    emit dataReceived(m_socket->readAll());
}

void TlsClient::onSslErrors(const QList<QSslError> &errors)
{
    for (const QSslError &e : errors)
        qCritical() << "SSL Error:" << e.errorString();

    // Abort on any SSL error in production
    m_socket->abort();
    emit connectionFailed("SSL error during handshake");
}

void TlsClient::onDisconnected()
{
    qDebug() << "Disconnected from" << m_host;
}

void TlsClient::onError(QAbstractSocket::SocketError error)
{
    qWarning() << "Socket error:" << error << m_socket->errorString();
    emit connectionFailed(m_socket->errorString());
}
```

---

## 10. Complete Server Example <a name="complete-server-example"></a>

A minimal TLS echo server with mutual TLS (mTLS) client authentication.

```cpp
// tlsserver.h
#pragma once
#include <QTcpServer>
#include <QSslCertificate>
#include <QSslKey>

class TlsServer : public QTcpServer
{
    Q_OBJECT
public:
    explicit TlsServer(QObject *parent = nullptr);
    bool startListening(quint16 port);

protected:
    void incomingConnection(qintptr descriptor) override;

private:
    QSslCertificate m_serverCert;
    QSslKey         m_serverKey;
    QList<QSslCertificate> m_caCerts;
};
```

```cpp
// tlsserver.cpp
#include "tlsserver.h"
#include <QSslSocket>
#include <QSslConfiguration>
#include <QFile>
#include <QDebug>

TlsServer::TlsServer(QObject *parent) : QTcpServer(parent)
{
    // Load server certificate
    auto certs = QSslCertificate::fromPath(":/certs/server.pem", QSsl::Pem);
    if (certs.isEmpty()) {
        qFatal("Cannot load server certificate");
    }
    m_serverCert = certs.first();

    // Load server private key
    QFile kf(":/certs/server_key.pem");
    kf.open(QIODevice::ReadOnly);
    m_serverKey = QSslKey(&kf, QSsl::Rsa);
    if (m_serverKey.isNull()) {
        qFatal("Cannot load server private key");
    }

    // Load CA used to verify clients (for mTLS)
    m_caCerts = QSslCertificate::fromPath(":/certs/client_ca.pem", QSsl::Pem);
}

bool TlsServer::startListening(quint16 port)
{
    if (!listen(QHostAddress::Any, port)) {
        qCritical() << "Server failed to listen:" << errorString();
        return false;
    }
    qDebug() << "TLS server listening on port" << port;
    return true;
}

void TlsServer::incomingConnection(qintptr descriptor)
{
    QSslSocket *sock = new QSslSocket(this);

    // Configure TLS for this connection
    QSslConfiguration config = QSslConfiguration::defaultConfiguration();
    config.setProtocol(QSsl::TlsV1_2OrLater);
    config.setLocalCertificate(m_serverCert);
    config.setPrivateKey(m_serverKey);

    // ── mTLS: require the client to present a valid certificate ──
    config.setPeerVerifyMode(QSslSocket::VerifyPeer);
    if (!m_caCerts.isEmpty())
        config.setCaCertificates(m_caCerts);

    sock->setSslConfiguration(config);

    // Handle events for this socket
    connect(sock, &QSslSocket::encrypted, this, [sock]() {
        QSslCertificate clientCert = sock->peerCertificate();
        qDebug() << "Client authenticated as:"
                 << clientCert.subjectInfo(QSslCertificate::CommonName);
        sock->write("Hello from TLS server!\r\n");
    });

    connect(sock, &QSslSocket::readyRead, this, [sock]() {
        QByteArray data = sock->readAll();
        qDebug() << "Echo:" << data.trimmed();
        sock->write(data);  // echo
    });

    connect(sock, QOverload<const QList<QSslError>&>::of(&QSslSocket::sslErrors),
            this, [sock](const QList<QSslError> &errors) {
                for (const QSslError &e : errors)
                    qWarning() << "Client SSL error:" << e.errorString();
                sock->disconnectFromHost();
            });

    connect(sock, &QSslSocket::disconnected, sock, &QObject::deleteLater);

    if (!sock->setSocketDescriptor(descriptor)) {
        qWarning() << "setSocketDescriptor failed:" << sock->errorString();
        delete sock;
        return;
    }

    // Begin the TLS handshake
    sock->startServerEncryption();
}
```

---

## 11. Summary <a name="summary"></a>

```
  ┌──────────────────────────────────────────────────────────────────┐
  │                  Qt TLS/SSL — Quick Reference                    │
  ├──────────────────────┬───────────────────────────────────────────┤
  │  Class               │  Purpose                                  │
  ├──────────────────────┼───────────────────────────────────────────┤
  │  QSslSocket          │  Encrypted TCP socket (client & server)   │
  │  QSslConfiguration   │  All TLS parameters (cert, key, protocol) │
  │  QSslCertificate     │  X.509 certificate                        │
  │  QSslKey             │  RSA / EC private or public key           │
  │  QSslCipher          │  Single cipher suite descriptor           │
  │  QSslError           │  TLS error code + associated certificate  │
  │  QTlsBackend         │  Plugin API for selecting TLS library     │
  ├──────────────────────┼───────────────────────────────────────────┤
  │  Topic               │  Key Points                               │
  ├──────────────────────┼───────────────────────────────────────────┤
  │  Protocol            │  Use TlsV1_2OrLater minimum in production │
  │  Certificate store   │  setCaCertificates() or use system store  │
  │  Peer verification   │  VerifyPeer = on by default for clients   │
  │  Certificate pinning │  Check digest() in onEncrypted() slot     │
  │  mTLS                │  Load client cert + key in config         │
  │  SSL errors          │  Handle sslErrors() signal, abort if bad  │
  │  Backend selection   │  setActiveBackend() before first use      │
  │  Backend query       │  availableBackendNames(), activeBackend() │
  ├──────────────────────┼───────────────────────────────────────────┤
  │  Platform defaults   │  Linux/Android → OpenSSL                  │
  │                      │  Windows → Schannel (Qt 6.1+)             │
  │                      │  macOS/iOS → SecureTransport              │
  ├──────────────────────┼───────────────────────────────────────────┤
  │  Common mistakes     │  ✗ Calling ignoreSslErrors() blindly      │
  │                      │  ✗ Using QSsl::AnyProtocol in production  │
  │                      │  ✗ Skipping peer verify (VerifyNone)      │
  │                      │  ✗ Not checking for null peerCertificate  │
  │                      │  ✗ Forgetting to wire up sslErrors signal │
  ├──────────────────────┼───────────────────────────────────────────┤
  │  Best practices      │  ✓ TLS 1.2+ minimum, prefer TLS 1.3       │
  │                      │  ✓ Pin certificates in high-value apps    │
  │                      │  ✓ Use mTLS for machine-to-machine auth   │
  │                      │  ✓ Verify SAN matches hostname            │
  │                      │  ✓ Log all SSL errors even if ignored     │
  │                      │  ✓ Test with expired/revoked/wrong certs  │
  └──────────────────────┴───────────────────────────────────────────┘
```

Qt's TLS support through `QSslSocket` and `QSslConfiguration` provides a comprehensive,
cross-platform API for securing network communication. The layered architecture cleanly
separates protocol configuration from socket I/O. Key areas to master are: building a
correct `QSslConfiguration` with the right certificates and protocol version; handling the
`sslErrors()` signal decisively; implementing certificate pinning for sensitive connections;
and selecting the appropriate TLS backend for the target platform. With these building
blocks, Qt applications can establish secure, authenticated channels suitable for both
enterprise and consumer deployment.

---

*Document: Qt TLS/SSL (QSslSocket & QSslConfiguration) — Part of the Qt Networking Series*