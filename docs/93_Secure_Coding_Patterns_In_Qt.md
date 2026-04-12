# 93. Secure Coding Patterns in Qt

**1 · Input Validation with QRegularExpression** — anchored vs unanchored patterns, named capture groups for safe extraction, `QRegularExpressionValidator` for live widget feedback, and path-traversal prevention with canonical path checking.

**2 · SQL Injection Prevention** — side-by-side comparison of vulnerable string concatenation vs `QSqlQuery::prepare()` / `bindValue()`, batch inserts with `execBatch()`, safe use of `QSqlTableModel::setFilter()` with white-listing, and a least-privilege database architecture diagram.

**3 · Safe IPC on QLocalSocket** — a full challenge–response HMAC handshake implemented across a `SecureIpcServer` and `SecureIpcClient` class, authentication timeouts, `UserAccessOption` for OS-level socket restriction, and a platform comparison diagram.

**4 · QtWebEngine Sandboxing** — renderer sandbox architecture, `QWebEngineSettings` hardening checklist, a `QWebEngineUrlRequestInterceptor` allow-list, secure `QWebChannel` slot validation, and a `Content-Security-Policy` injector with a CSP enforcement flow diagram.

All architecture diagrams are in ASCII art as requested.

---

## Table of Contents

1. [Introduction](#introduction)
2. [Input Validation with QRegularExpression](#1-input-validation-with-qregularexpression)
3. [Avoiding SQL Injection with Prepared Statements](#2-avoiding-sql-injection-with-prepared-statements)
4. [Safe IPC with Authentication Tokens on QLocalSocket](#3-safe-ipc-with-authentication-tokens-on-qlocalsocket)
5. [Sandboxing QtWebEngine](#4-sandboxing-qtwebengine)
6. [Summary](#summary)

---

## Introduction

Security in Qt applications is not a feature to add at the end — it is a discipline woven into
every layer of a program's architecture. Qt's rich API surface provides both opportunities and
pitfalls: the same convenience that makes Qt productive can introduce vulnerabilities if used
carelessly.

This chapter covers four core secure-coding patterns that every Qt developer should master:

- **Input validation** using `QRegularExpression` to sanitise user-supplied data
- **SQL injection prevention** through Qt's prepared-statement API
- **Safe inter-process communication (IPC)** by authenticating peers on `QLocalSocket`
- **Web content sandboxing** using QtWebEngine's security settings

Each pattern is illustrated with realistic C++ code examples and ASCII architecture diagrams
that show the security boundaries involved.

---

## 1. Input Validation with QRegularExpression

### 1.1 Why Input Validation Matters

Unvalidated input is the root cause of an enormous class of vulnerabilities: buffer overflows,
path traversal, command injection, cross-site scripting, and more. In Qt applications, input
arrives from text fields, network sockets, files, environment variables, and IPC channels.
Every one of these sources must be treated as hostile until proven otherwise.

```
  User / External Source
         │
         ▼
  ┌─────────────────────────────────────────────────────────┐
  │              VALIDATION LAYER (Qt app)                  │
  │                                                         │
  │   Raw Input ──► QRegularExpression::match() ──► valid?  │
  │                                                         │
  │         NO ──► Reject / Error message                   │
  │        YES ──► Safe, typed value ──► Business Logic     │
  └─────────────────────────────────────────────────────────┘
```

### 1.2 QRegularExpression Basics

`QRegularExpression` is Qt's Perl-Compatible Regular Expression (PCRE2) wrapper.  It is
Unicode-aware, thread-safe (patterns are compiled once and shared), and supports named
capture groups that make extraction self-documenting.

```cpp
#include <QRegularExpression>
#include <QString>
#include <QDebug>

// Compile once – reuse many times (pattern compilation is expensive)
static const QRegularExpression reEmail(
    QStringLiteral(R"(^[a-zA-Z0-9._%+\-]+@[a-zA-Z0-9.\-]+\.[a-zA-Z]{2,}$)"),
    QRegularExpression::CaseInsensitiveOption
);

bool isValidEmail(const QString &input)
{
    // anchoredPattern() adds \A and \z anchors – no partial matches possible
    return reEmail.match(input).hasMatch();
}
```

### 1.3 Anchoring Patterns

A common mistake is forgetting to anchor patterns, allowing a regex that matches only *part*
of a malicious string to pass validation:

```cpp
// WRONG – matches "good@ok.com <script>..." because pattern can match a sub-string
QRegularExpression bad(QStringLiteral(R"([a-z]+@[a-z]+\.[a-z]+)"));

// CORRECT – anchors force a full-string match
QRegularExpression good(
    QRegularExpression::anchoredPattern(
        QStringLiteral(R"([a-z]+@[a-z]+\.[a-z]+)")),
    QRegularExpression::CaseInsensitiveOption
);
```

`QRegularExpression::anchoredPattern()` prepends `\A` and appends `\z`, both of which
are immune to multiline mode overrides that can defeat `^` and `$`.

### 1.4 Named Capture Groups for Safe Extraction

Named groups make intent explicit and prevent off-by-one errors when pulling data out of
a validated string:

```cpp
#include <QRegularExpression>
#include <QDate>

static const QRegularExpression reDate(
    QRegularExpression::anchoredPattern(
        QStringLiteral(
            R"((?P<year>\d{4})-(?P<month>0[1-9]|1[0-2])-(?P<day>0[1-9]|[12]\d|3[01]))"
        )
    )
);

QDate parseDate(const QString &input)
{
    const QRegularExpressionMatch m = reDate.match(input);
    if (!m.hasMatch())
        return {};   // Invalid – caller must handle this

    int year  = m.captured(QStringLiteral("year")).toInt();
    int month = m.captured(QStringLiteral("month")).toInt();
    int day   = m.captured(QStringLiteral("day")).toInt();

    QDate date(year, month, day);
    return date.isValid() ? date : QDate{};
    // Note: regex alone cannot catch Feb-30; QDate::isValid() closes the gap
}
```

### 1.5 Integrating Validation with QValidator

For `QLineEdit` widgets, plug a `QRegularExpressionValidator` directly into the field so
that invalid characters are rejected at the keyboard level — providing immediate feedback
without extra code:

```cpp
#include <QLineEdit>
#include <QRegularExpressionValidator>

void setupPhoneField(QLineEdit *lineEdit)
{
    // German landline / mobile: +49 followed by 3-15 digits
    QRegularExpression re(
        QRegularExpression::anchoredPattern(
            QStringLiteral(R"(\+49[1-9]\d{2,14})")));

    auto *validator = new QRegularExpressionValidator(re, lineEdit);
    lineEdit->setValidator(validator);
    lineEdit->setPlaceholderText(QStringLiteral("+49..."));
    lineEdit->setMaxLength(18);   // Belt-and-suspenders length cap
}
```

```
  QLineEdit
  ┌──────────────────────────────────────┐
  │  +49 [  ][ ][ ][ ][ ][ ][ ][ ][ ]  │
  └──────────────────────────────────────┘
         │
         │ keystroke
         ▼
  QRegularExpressionValidator::validate()
         │
    ┌────┴────┐
    │ Invalid │──► QValidator::Invalid  ──► character blocked
    │ Interm. │──► QValidator::Intermediate ──► accepted (typing in progress)
    │ Valid   │──► QValidator::Acceptable   ──► form can be submitted
    └─────────┘
```

### 1.6 Sanitising File Paths

Path traversal (`../../etc/passwd`) is easy to overlook. Always resolve the canonical path
and check it is still inside the expected base directory:

```cpp
#include <QFileInfo>
#include <QDir>

bool isSafeSubPath(const QString &baseDir, const QString &userInput)
{
    // Reject any path containing null bytes (common obfuscation trick)
    if (userInput.contains(QChar('\0')))
        return false;

    // Resolve symlinks and ".." components
    const QString canonical = QFileInfo(baseDir + QDir::separator() + userInput)
                                  .canonicalFilePath();

    // The resolved path must still start with the base directory
    return canonical.startsWith(QFileInfo(baseDir).canonicalFilePath());
}
```

---

## 2. Avoiding SQL Injection with Prepared Statements

### 2.1 The SQL Injection Threat

SQL injection occurs when attacker-controlled strings are concatenated directly into SQL
queries, letting the attacker change the query's structure.

```
  VULNERABLE FLOW
  ═══════════════
  User input: "admin' OR '1'='1"
                    │
                    ▼
  "SELECT * FROM users WHERE name='" + input + "'"
                    │
                    ▼
  SELECT * FROM users WHERE name='admin' OR '1'='1'
                    │
                    ▼
            Returns ALL rows!  ← security breach

  SAFE FLOW (Prepared Statement)
  ══════════════════════════════
  User input: "admin' OR '1'='1"
                    │
                    ▼
  QSqlQuery::prepare("SELECT * FROM users WHERE name = :name")
  query.bindValue(":name", input)
                    │
                    ▼
  Database driver escapes / parameterises
                    │
                    ▼
            Returns 0 rows  ← correct behaviour
```

### 2.2 Always Use QSqlQuery::prepare()

```cpp
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QVariant>
#include <QDebug>

// ── WRONG: String concatenation ──────────────────────────────────────────
QSqlQuery unsafeLogin(QSqlDatabase &db, const QString &user, const QString &pass)
{
    // NEVER do this
    QString sql = "SELECT id FROM users WHERE username='" + user +
                  "' AND password='" + pass + "'";
    QSqlQuery q(db);
    q.exec(sql);   // Vulnerable to injection
    return q;
}

// ── CORRECT: Prepared statement with named placeholders ──────────────────
bool safeLogin(QSqlDatabase &db, const QString &user, const QString &passHash,
               int &outUserId)
{
    QSqlQuery q(db);

    // Prepare once, bind separately
    if (!q.prepare(QStringLiteral(
            "SELECT id FROM users "
            "WHERE username = :user AND password_hash = :phash")))
    {
        qWarning() << "Prepare failed:" << q.lastError().text();
        return false;
    }

    q.bindValue(QStringLiteral(":user"),  user);
    q.bindValue(QStringLiteral(":phash"), passHash);

    if (!q.exec()) {
        qWarning() << "Exec failed:" << q.lastError().text();
        return false;
    }

    if (q.next()) {
        outUserId = q.value(0).toInt();
        return true;
    }
    return false;   // No match
}
```

### 2.3 Batch Inserts with Prepared Statements

Prepared statements also improve performance for bulk operations while keeping them safe:

```cpp
#include <QSqlQuery>
#include <QVariantList>

bool insertLogEntries(QSqlDatabase &db, const QList<QPair<QString,QString>> &entries)
{
    QSqlQuery q(db);
    if (!q.prepare(QStringLiteral(
            "INSERT INTO audit_log (username, event) VALUES (:user, :event)")))
        return false;

    QVariantList users, events;
    for (const auto &[user, event] : entries) {
        users  << user;
        events << event;
    }

    q.bindValue(QStringLiteral(":user"),  users);
    q.bindValue(QStringLiteral(":event"), events);

    // execBatch sends all rows in a single prepared round-trip
    return q.execBatch();
}
```

### 2.4 Using QSqlTableModel and QSqlRelationalTableModel

High-level Qt SQL models always use prepared statements internally, making them safe by
default — but you still must avoid injecting raw strings into their `filter()` calls:

```cpp
#include <QSqlTableModel>

void loadUserTable(QSqlTableModel *model, const QString &role)
{
    // WRONG – injects role directly into the WHERE clause
    // model->setFilter("role = '" + role + "'");

    // CORRECT – use a QSqlQuery with binding to obtain the filtered rows,
    // or escape the value through the database driver
    // For QSqlTableModel::setFilter(), sanitise manually since it does not
    // support binding; prefer to white-list the allowed role names:
    static const QRegularExpression reRole(
        QRegularExpression::anchoredPattern(QStringLiteral("[a-z]{3,20}")));

    if (!reRole.match(role).hasMatch()) {
        qWarning() << "Rejected invalid role:" << role;
        return;
    }
    // Now safe to embed because it is alphanumeric only
    model->setFilter(QStringLiteral("role = '%1'").arg(role));
    model->select();
}
```

### 2.5 Least-Privilege Database Connections

Architecture-level defence: the database account used at runtime should have only the
minimum permissions the application actually requires.

```
  Qt Application
  ┌──────────────────────────────────────────────────────────────────┐
  │                                                                  │
  │  Read-only operations ──► db_reader  (SELECT only)              │
  │  Write operations     ──► db_writer  (INSERT, UPDATE on own tbl) │
  │  Schema migrations    ──► db_admin   (DDL) – only during deploy  │
  │                                                                  │
  │  NEVER use db_admin credentials in production runtime code       │
  └──────────────────────────────────────────────────────────────────┘
```

---

## 3. Safe IPC with Authentication Tokens on QLocalSocket

### 3.1 IPC Threat Model

`QLocalSocket` / `QLocalServer` provide fast, named-pipe IPC on all platforms.  However,
any process on the same machine can attempt to connect to a named server.  Without
authentication, a malicious process can inject commands or steal data by simply connecting.

```
  WITHOUT AUTHENTICATION
  ══════════════════════
  Process A (server)         Process B (malicious)
  ┌────────────────┐         ┌────────────────────┐
  │ QLocalServer   │◄────────│ QLocalSocket        │
  │ "myapp-ipc"    │ connect │ connects to         │
  │                │         │ "myapp-ipc"         │
  │ Accepts blindly│         │ sends fake commands │
  └────────────────┘         └────────────────────┘

  WITH TOKEN AUTHENTICATION
  ═════════════════════════
  Server                     Trusted Client       Malicious Client
  ┌────────────────┐         ┌──────────────┐     ┌──────────────┐
  │ QLocalServer   │◄────────│ Sends token  │     │ No token /   │
  │ Waits for      │  HMAC   │ (shared key) │     │ wrong token  │
  │ challenge resp.│         │              │     │              │
  │ Timer: 3 s     │         │ Authenticated│     │ Disconnected │
  └────────────────┘         └──────────────┘     └──────────────┘
```

### 3.2 Generating a Shared Secret

```cpp
#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QByteArray>

// Generate a cryptographically random 256-bit token
QByteArray generateSecret()
{
    QByteArray secret(32, Qt::Uninitialized);
    // QRandomGenerator::system() uses the OS entropy source (e.g. /dev/urandom)
    QRandomGenerator::system()->fillRange(
        reinterpret_cast<quint32 *>(secret.data()),
        static_cast<qsizetype>(secret.size() / sizeof(quint32))
    );
    return secret;
}

// HMAC-SHA256 of a challenge with a shared secret
QByteArray computeHmac(const QByteArray &secret, const QByteArray &challenge)
{
    // Qt does not expose HMAC directly; use OpenSSL via QSslKey or roll a
    // simple HMAC manually using the HMAC construction: H(K XOR opad || H(K XOR ipad || m))
    // For production, prefer QCryptographicHash::hash() with a derived key,
    // or link against OpenSSL's HMAC() function.

    // Simplified keyed hash (illustrative):
    QByteArray key = QCryptographicHash::hash(secret, QCryptographicHash::Sha256);
    QByteArray data = key + challenge;
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256);
}
```

### 3.3 Server-Side: Challenge–Response Handshake

```cpp
#include <QLocalServer>
#include <QLocalSocket>
#include <QTimer>
#include <QDataStream>
#include <QRandomGenerator>

class SecureIpcServer : public QObject
{
    Q_OBJECT
public:
    explicit SecureIpcServer(const QByteArray &secret, QObject *parent = nullptr)
        : QObject(parent), m_secret(secret)
    {
        m_server = new QLocalServer(this);
        m_server->setSocketOptions(QLocalServer::UserAccessOption); // Restrict to owner
        connect(m_server, &QLocalServer::newConnection,
                this,     &SecureIpcServer::onNewConnection);
        m_server->listen(QStringLiteral("myapp-ipc"));
    }

private slots:
    void onNewConnection()
    {
        QLocalSocket *sock = m_server->nextPendingConnection();

        // Generate a fresh 128-bit challenge
        QByteArray challenge(16, Qt::Uninitialized);
        QRandomGenerator::system()->fillRange(
            reinterpret_cast<quint32 *>(challenge.data()), 4);

        // Send challenge to client
        sock->write(challenge);
        sock->flush();

        // Set a strict timeout so a slow / absent client does not hold resources
        QTimer *timer = new QTimer(sock);
        timer->setSingleShot(true);
        timer->start(3000);   // 3-second authentication window
        connect(timer, &QTimer::timeout, sock, &QLocalSocket::disconnectFromServer);

        // Wait for client's response
        connect(sock, &QLocalSocket::readyRead, this, [=]() {
            timer->stop();
            QByteArray response = sock->readAll();
            QByteArray expected = computeHmac(m_secret, challenge);

            if (response != expected) {
                qWarning() << "IPC auth failed – disconnecting";
                sock->disconnectFromServer();
                return;
            }
            // Authentication succeeded – promote socket to normal handler
            connect(sock, &QLocalSocket::readyRead,
                    this, [sock, this]() { handleMessage(sock); });
        });
    }

    void handleMessage(QLocalSocket *sock)
    {
        QDataStream ds(sock);
        ds.setVersion(QDataStream::Qt_6_0);
        QString command;
        ds >> command;
        qDebug() << "Authenticated command received:" << command;
        // dispatch command safely ...
    }

private:
    QLocalServer *m_server;
    QByteArray    m_secret;
};
```

### 3.4 Client-Side: Responding to the Challenge

```cpp
#include <QLocalSocket>

class SecureIpcClient : public QObject
{
    Q_OBJECT
public:
    explicit SecureIpcClient(const QByteArray &secret, QObject *parent = nullptr)
        : QObject(parent), m_secret(secret)
    {
        m_socket = new QLocalSocket(this);
        connect(m_socket, &QLocalSocket::connected,   this, &SecureIpcClient::onConnected);
        connect(m_socket, &QLocalSocket::readyRead,   this, &SecureIpcClient::onReadyRead);
        connect(m_socket, &QLocalSocket::errorOccurred, this, [](QLocalSocket::LocalSocketError e) {
            qWarning() << "IPC socket error:" << e;
        });
        m_socket->connectToServer(QStringLiteral("myapp-ipc"));
    }

    void sendCommand(const QString &cmd)
    {
        if (!m_authenticated) {
            qWarning() << "Cannot send – not authenticated yet";
            return;
        }
        QDataStream ds(m_socket);
        ds.setVersion(QDataStream::Qt_6_0);
        ds << cmd;
        m_socket->flush();
    }

private slots:
    void onConnected() { /* wait for server challenge via readyRead */ }

    void onReadyRead()
    {
        if (!m_authenticated) {
            // First read is the challenge
            QByteArray challenge = m_socket->readAll();
            if (challenge.size() != 16) {
                m_socket->disconnectFromServer();
                return;
            }
            QByteArray response = computeHmac(m_secret, challenge);
            m_socket->write(response);
            m_socket->flush();
            m_authenticated = true;
            emit authenticated();
        } else {
            // Normal message handling after auth
        }
    }

signals:
    void authenticated();

private:
    QLocalSocket *m_socket;
    QByteArray    m_secret;
    bool          m_authenticated = false;
};
```

### 3.5 Platform-Specific Hardening

```
  Linux                     Windows                   macOS
  ─────                     ───────                   ─────
  Abstract sockets hidden   Named pipes: DACL limits  UNIX socket: file perms
  from filesystem           access to creator SID     chmod 0600
                                                       placed in ~/Library/...

  Qt helper:
  QLocalServer::setSocketOptions(QLocalServer::UserAccessOption)
  ──── applies the appropriate restriction on each platform ────
```

---

## 4. Sandboxing QtWebEngine

### 4.1 The Risk Surface of an Embedded Browser

QtWebEngine embeds Chromium, which is a sophisticated rendering engine capable of executing
JavaScript, loading remote resources, spawning worker threads, accessing local files, and
communicating with native code via the Qt WebChannel API.  Each capability is a potential
attack surface.

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                     Qt Application Process                      │
  │                                                                 │
  │  ┌──────────────────────────────────────────────────────────┐  │
  │  │                 QWebEngineView                           │  │
  │  │                                                          │  │
  │  │   ┌──────────────────────────────────────────────────┐  │  │
  │  │   │         Renderer Process (sandboxed)             │  │  │
  │  │   │                                                  │  │  │
  │  │   │  HTML + CSS + JS ──► Blink ──► painted pixels   │  │  │
  │  │   │                                                  │  │  │
  │  │   │  ╔══════════════════╗                            │  │  │
  │  │   │  ║  SANDBOX WALL   ║  no direct file / net IO   │  │  │
  │  │   │  ╚══════════════════╝                            │  │  │
  │  │   └──────────────────────────────────────────────────┘  │  │
  │  │         │ IPC (Mojo)                                      │  │
  │  │   Browser Process ──► grants / denies resource requests   │  │
  │  └──────────────────────────────────────────────────────────┘  │
  └─────────────────────────────────────────────────────────────────┘
```

### 4.2 Enabling the Renderer Sandbox

The sandbox is active by default in release builds of QtWebEngine but can be accidentally
disabled.  Verify it is enabled:

```cpp
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QApplication>

int main(int argc, char *argv[])
{
    // MUST be set before QApplication for renderer sandbox to take effect
    // (on Linux, the sandbox needs the setuid sandbox helper or namespace sandbox)
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--enable-sandbox");

    QApplication app(argc, argv);
    // ...
}
```

### 4.3 Locking Down QWebEngineSettings

Every feature that is not needed should be explicitly disabled:

```cpp
#include <QWebEngineView>
#include <QWebEngineSettings>
#include <QWebEngineProfile>

void hardenWebView(QWebEngineView *view)
{
    QWebEngineSettings *s = view->settings();

    // Disable capabilities the application does not use
    s->setAttribute(QWebEngineSettings::JavascriptEnabled,              false); // if JS not needed
    s->setAttribute(QWebEngineSettings::LocalStorageEnabled,            false);
    s->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls,  false);
    s->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls,false);
    s->setAttribute(QWebEngineSettings::AllowRunningInsecureContent,    false);
    s->setAttribute(QWebEngineSettings::AllowGeolocationOnInsecureOrigins, false);
    s->setAttribute(QWebEngineSettings::ScreenCaptureEnabled,           false);
    s->setAttribute(QWebEngineSettings::WebGLEnabled,                   false); // reduces GPU attack surface
    s->setAttribute(QWebEngineSettings::PdfViewerEnabled,               false);
    s->setAttribute(QWebEngineSettings::PluginsEnabled,                 false);
    s->setAttribute(QWebEngineSettings::AutoLoadImages,                 true);  // keep images

    // Force HTTPS-only navigation in production
    // (handled via request interceptor – see below)
}
```

### 4.4 Request Interception and URL Allow-Listing

Use `QWebEngineUrlRequestInterceptor` to enforce an allow-list of permitted origins, blocking
requests to unexpected hosts:

```cpp
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlRequestInfo>
#include <QSet>
#include <QUrl>

class AllowListInterceptor : public QWebEngineUrlRequestInterceptor
{
    Q_OBJECT
public:
    explicit AllowListInterceptor(const QSet<QString> &allowedHosts,
                                  QObject *parent = nullptr)
        : QWebEngineUrlRequestInterceptor(parent)
        , m_allowedHosts(allowedHosts)
    {}

    void interceptRequest(QWebEngineUrlRequestInfo &info) override
    {
        const QUrl url = info.requestUrl();

        // Always permit local / data / blob resources
        if (url.scheme() == QLatin1String("qrc")   ||
            url.scheme() == QLatin1String("data")  ||
            url.scheme() == QLatin1String("blob"))
            return;

        // Block plain HTTP
        if (url.scheme() == QLatin1String("http")) {
            qWarning() << "Blocked plain-HTTP request:" << url;
            info.block(true);
            return;
        }

        // Enforce host allow-list for HTTPS
        if (!m_allowedHosts.contains(url.host().toLower())) {
            qWarning() << "Blocked request to unlisted host:" << url.host();
            info.block(true);
        }
    }

private:
    QSet<QString> m_allowedHosts;
};
```

Usage:

```cpp
#include <QWebEngineProfile>

void setupSecureProfile(QWebEngineProfile *profile, QWebEngineView *view)
{
    const QSet<QString> allowed = {
        QStringLiteral("cdn.mycompany.com"),
        QStringLiteral("api.mycompany.com")
    };

    auto *interceptor = new AllowListInterceptor(allowed, profile);
    profile->setUrlRequestInterceptor(interceptor);

    // Use an off-the-record (private) profile so no cookies, cache, or
    // browsing history are persisted to disk
    Q_ASSERT(profile->isOffTheRecord());   // ensure ephemeral profile
}
```

### 4.5 Secure Qt WebChannel Communication

When native C++ objects are exposed to JavaScript via `QWebChannel`, ensure that every
method that receives JavaScript-controlled data validates its inputs:

```cpp
#include <QObject>
#include <QWebChannel>
#include <QRegularExpression>

class NativeApi : public QObject
{
    Q_OBJECT
public:
    explicit NativeApi(QObject *parent = nullptr) : QObject(parent) {}

public slots:
    // This slot is callable from JavaScript – treat all arguments as hostile
    QString processUserQuery(const QString &query)
    {
        // 1. Length cap
        if (query.size() > 512)
            return QStringLiteral("Error: query too long");

        // 2. Allow-list character set
        static const QRegularExpression reQuery(
            QRegularExpression::anchoredPattern(
                QStringLiteral(R"([\w\s\.\,\!\?]{1,512})")));

        if (!reQuery.match(query).hasMatch())
            return QStringLiteral("Error: invalid characters");

        // 3. Only now perform the actual work
        return performSearch(query);
    }

private:
    QString performSearch(const QString &safeQuery);
};

// Registering the API:
void exposeNativeApi(QWebEngineView *view)
{
    auto *channel = new QWebChannel(view->page());
    auto *api     = new NativeApi(channel);
    channel->registerObject(QStringLiteral("native"), api);
    view->page()->setWebChannel(channel);
}
```

### 4.6 Content Security Policy Injection

Add a `Content-Security-Policy` header to pages you serve, restricting which origins can
supply scripts, styles, and media:

```cpp
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlRequestInfo>

class CspInjector : public QWebEngineUrlRequestInterceptor
{
    Q_OBJECT
public:
    using QWebEngineUrlRequestInterceptor::QWebEngineUrlRequestInterceptor;

    void interceptRequest(QWebEngineUrlRequestInfo &info) override
    {
        // Inject CSP as a custom response header on navigation requests
        if (info.resourceType() == QWebEngineUrlRequestInfo::ResourceTypeMainFrame) {
            info.setHttpHeader(
                "Content-Security-Policy",
                "default-src 'self'; "
                "script-src 'self' https://cdn.mycompany.com; "
                "style-src  'self' 'unsafe-inline'; "   // tighten if possible
                "img-src    'self' data:; "
                "connect-src https://api.mycompany.com; "
                "frame-ancestors 'none'; "              // prevents click-jacking
                "object-src 'none'"
            );
        }
    }
};
```

```
  Browser Page Loading Sequence (with CSP)
  ═════════════════════════════════════════

  QWebEngineView                CspInjector              Remote Server
       │                             │                         │
       │── navigate("https://...")──►│                         │
       │                             │── interceptRequest() ──►│
       │                             │   (sets CSP header)     │
       │◄── page HTML ───────────────│◄────────────────────────│
       │                             │                         │
       │  Renderer enforces CSP:                               │
       │  ┌───────────────────────────────────────────────┐    │
       │  │ script from evil.com?  ──► BLOCKED by CSP     │    │
       │  │ script from cdn.myco? ──► ALLOWED by CSP      │    │
       │  └───────────────────────────────────────────────┘    │
```

---

## Summary

Secure Qt programming requires a defence-in-depth approach.  The four patterns covered
here address distinct but complementary attack surfaces:

```
  ╔═══════════════════════════════════════════════════════════════════════════╗
  ║              SECURE CODING PATTERNS IN Qt – SUMMARY                     ║
  ╠═══════════════╦══════════════════════════╦═══════════════════════════════╣
  ║ Pattern       ║ Primary Threat           ║ Qt API / Technique            ║
  ╠═══════════════╬══════════════════════════╬═══════════════════════════════╣
  ║ Input         ║ Injection, path          ║ QRegularExpression            ║
  ║ Validation    ║ traversal, buffer        ║ anchoredPattern()             ║
  ║               ║ overflows                ║ QRegularExpressionValidator   ║
  ╠═══════════════╬══════════════════════════╬═══════════════════════════════╣
  ║ Prepared      ║ SQL injection,           ║ QSqlQuery::prepare()          ║
  ║ Statements    ║ data exfiltration,       ║ bindValue()                   ║
  ║               ║ privilege escalation     ║ execBatch()                   ║
  ╠═══════════════╬══════════════════════════╬═══════════════════════════════╣
  ║ Safe IPC      ║ Unauthorised process     ║ QLocalServer                  ║
  ║ (QLocalSocket)║ access, command          ║ UserAccessOption              ║
  ║               ║ injection over IPC       ║ Challenge / HMAC handshake    ║
  ╠═══════════════╬══════════════════════════╬═══════════════════════════════╣
  ║ WebEngine     ║ XSS, CSRF, renderer      ║ QWebEngineSettings            ║
  ║ Sandboxing    ║ exploit, data theft      ║ QWebEngineUrlRequestInterceptor║
  ║               ║ via embedded browser     ║ QWebChannel + validation      ║
  ║               ║                          ║ Content-Security-Policy       ║
  ╚═══════════════╩══════════════════════════╩═══════════════════════════════╝
```

**Key principles to internalise:**

- **Validate at every boundary.** Regex validation must use anchored patterns; structural
  validation (e.g. QDate::isValid()) must complement format validation.

- **Never concatenate user data into queries.** Use `QSqlQuery::prepare()` / `bindValue()`
  without exception, and pair this with least-privilege database accounts.

- **Authenticate IPC peers before any message exchange.** A challenge–response handshake
  based on a shared secret and a cryptographic hash prevents impersonation with minimal
  overhead.

- **Treat the embedded browser as a sandbox, not a trusted subsystem.** Disable every
  QtWebEngine feature that is not required, enforce an origin allow-list, inject a strict
  Content Security Policy, and validate all data arriving via QWebChannel slots as
  rigorously as data arriving from the network.

Applying these four patterns consistently results in a Qt application that is resilient
against the most common categories of security vulnerabilities found in desktop, embedded,
and networked software.

---

*Document: 93_Secure_Coding_Patterns_In_Qt.md*
*Qt 6.x / C++17 — PCRE2, QtSql, QtNetwork, QtWebEngine*