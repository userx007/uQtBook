Now let me create the detailed markdown document:Here's a breakdown of what's covered in the document:

**Structure (10 sections):**

1. **Overview** — QNAM design philosophy: asynchronous, single-instance, extensible
2. **Architecture** — ASCII diagram showing the full request/reply flow from app code through the network layer to `QNetworkReply`
3. **Basic GET Request** — Full `NetworkManager` class with header setup, redirect detection, and proper `deleteLater()` usage
4. **POST Request** — Both JSON body and URL-encoded form data variants, with a shared reply handler
5. **QNetworkReply Signals** — Signal flow ASCII diagram + a `ReplyWatcher` class covering every relevant signal (`readyRead`, `downloadProgress`, `uploadProgress`, `sslErrors`, `finished`, `errorOccurred`)
6. **SSL/TLS Configuration** — Certificate pinning, mutual TLS, SSL error handling, and a TLS handshake diagram
7. **Cookie Jars** — A full `PersistentCookieJar` subclass with save/load to disk, plus a cookie flow diagram
8. **QML Integration** — Complete `RestModel` with `Q_PROPERTY`, `Q_INVOKABLE`, QML binding example, and a C++/QML architecture diagram
9. **Error Handling & Timeouts** — `TimeoutRequest` wrapper, error code reference table, and exponential backoff retry manager
10. **Summary** — ASCII reference table of all topics + a best practices checklist

# 56. QNetworkAccessManager & HTTP

> **Qt Topic Series — Document 56**
> Covers: GET/POST requests, QNetworkReply signals, SSL/TLS configuration,
> cookie jars, and integrating with QML via C++ wrapper models.

---

## Table of Contents

1. [Overview](#overview)
2. [Architecture](#architecture)
3. [Basic GET Request](#basic-get-request)
4. [POST Request with Data](#post-request-with-data)
5. [QNetworkReply Signals](#qnetworkreply-signals)
6. [SSL/TLS Configuration](#ssltls-configuration)
7. [Cookie Jars](#cookie-jars)
8. [Integrating with QML via C++ Wrapper Models](#integrating-with-qml-via-c-wrapper-models)
9. [Error Handling & Timeouts](#error-handling--timeouts)
10. [Summary](#summary)

---

## Overview

`QNetworkAccessManager` (QNAM) is Qt's central class for all network communication.
It manages a pool of connections, handles HTTP/HTTPS protocol details, and provides
asynchronous operations via signals and slots. A single `QNetworkAccessManager`
instance should be reused across an application — creating one per request is
wasteful and bypasses connection pooling.

Key design principles:

- **Asynchronous**: All requests return a `QNetworkReply*` immediately; results
  arrive via signals.
- **Thread-safe (with care)**: QNAM itself must live on a single thread, but
  replies can be moved between threads.
- **Extensible**: Custom network access backends, proxy factories, and cookie jars
  can be plugged in.

---

## Architecture

```
Application Code
      |
      | get() / post() / put() / deleteResource()
      v
+------------------------------+
|  QNetworkAccessManager       |
|  - connection pool           |
|  - proxy handling            |
|  - cookie jar                |
|  - SSL/TLS configuration     |
+------------------------------+
      |                    ^
      | HTTP Request       | QNetworkReply*
      v                    |
+------------------------------+
|  Network Layer (OS / Qt)     |
|  TCP sockets, DNS, TLS       |
+------------------------------+
      |
      v
  Remote Server
      |
      v
+-----------------------------+
|  QNetworkReply              |
|  - readyRead()  signal      |
|  - finished()   signal      |
|  - error()      signal      |
|  - downloadProgress()       |
+-----------------------------+
```

---

## Basic GET Request

### Minimal GET Example

```cpp
// networkmanager.h
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>

class NetworkManager : public QObject
{
    Q_OBJECT
public:
    explicit NetworkManager(QObject *parent = nullptr);
    void fetchUrl(const QString &url);

signals:
    void dataReceived(const QByteArray &data);
    void requestFailed(const QString &error);

private slots:
    void onReplyFinished(QNetworkReply *reply);

private:
    QNetworkAccessManager *m_manager;
};
```

```cpp
// networkmanager.cpp
#include "networkmanager.h"
#include <QNetworkRequest>
#include <QDebug>

NetworkManager::NetworkManager(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
{
    // Connect the manager's finished signal
    connect(m_manager, &QNetworkAccessManager::finished,
            this,      &NetworkManager::onReplyFinished);
}

void NetworkManager::fetchUrl(const QString &url)
{
    QNetworkRequest request(QUrl(url));

    // Set common headers
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      "MyQtApp/1.0 (Qt Network Example)");
    request.setRawHeader("Accept", "application/json");

    // Fire the GET — returns immediately
    m_manager->get(request);
    qDebug() << "GET request sent to:" << url;
}

void NetworkManager::onReplyFinished(QNetworkReply *reply)
{
    // Always schedule the reply for deletion
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        emit requestFailed(reply->errorString());
        return;
    }

    // Check HTTP status code
    int statusCode = reply->attribute(
        QNetworkRequest::HttpStatusCodeAttribute).toInt();

    qDebug() << "HTTP Status:" << statusCode;

    if (statusCode == 301 || statusCode == 302) {
        // Handle redirect manually if needed
        QUrl redirectUrl = reply->attribute(
            QNetworkRequest::RedirectionTargetAttribute).toUrl();
        qDebug() << "Redirect to:" << redirectUrl;
        // In modern Qt, enable auto-redirect:
        // request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
        //     QNetworkRequest::NoLessSafeRedirectPolicy);
        return;
    }

    QByteArray data = reply->readAll();
    emit dataReceived(data);
}
```

### Using the Class

```cpp
// main.cpp
#include <QCoreApplication>
#include "networkmanager.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    NetworkManager nm;

    QObject::connect(&nm, &NetworkManager::dataReceived,
                     [](const QByteArray &data) {
        qDebug() << "Received" << data.size() << "bytes";
        qDebug() << data.left(200);
        QCoreApplication::quit();
    });

    QObject::connect(&nm, &NetworkManager::requestFailed,
                     [](const QString &err) {
        qDebug() << "Error:" << err;
        QCoreApplication::quit();
    });

    nm.fetchUrl("https://httpbin.org/get");

    return app.exec();
}
```

---

## POST Request with Data

### Sending JSON via POST

```cpp
// jsonposter.h
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QJsonObject>

class JsonPoster : public QObject
{
    Q_OBJECT
public:
    explicit JsonPoster(QObject *parent = nullptr);
    void postJson(const QString &url, const QJsonObject &payload);
    void postFormData(const QString &url,
                      const QMap<QString, QString> &fields);

signals:
    void success(int statusCode, const QByteArray &response);
    void failure(const QString &error);

private:
    QNetworkAccessManager *m_manager;

    void handleReply(QNetworkReply *reply);
};
```

```cpp
// jsonposter.cpp
#include "jsonposter.h"
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QUrlQuery>
#include <QDebug>

JsonPoster::JsonPoster(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
{}

void JsonPoster::postJson(const QString &url, const QJsonObject &payload)
{
    QNetworkRequest request(QUrl(url));
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      "application/json");
    request.setRawHeader("Accept", "application/json");

    // Serialize JSON payload
    QJsonDocument doc(payload);
    QByteArray body = doc.toJson(QJsonDocument::Compact);

    qDebug() << "POST JSON to" << url
             << "| Body size:" << body.size() << "bytes";

    QNetworkReply *reply = m_manager->post(request, body);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        handleReply(reply);
    });
}

void JsonPoster::postFormData(const QString &url,
                              const QMap<QString, QString> &fields)
{
    QNetworkRequest request(QUrl(url));
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      "application/x-www-form-urlencoded");

    // Build URL-encoded body
    QUrlQuery query;
    for (auto it = fields.constBegin(); it != fields.constEnd(); ++it)
        query.addQueryItem(it.key(), it.value());

    QByteArray body = query.toString(QUrl::FullyEncoded).toUtf8();

    qDebug() << "POST form data to" << url;

    QNetworkReply *reply = m_manager->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        handleReply(reply);
    });
}

void JsonPoster::handleReply(QNetworkReply *reply)
{
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        emit failure(reply->errorString());
        return;
    }

    int code = reply->attribute(
        QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QByteArray response = reply->readAll();

    emit success(code, response);
}
```

### Usage

```cpp
JsonPoster poster;

QObject::connect(&poster, &JsonPoster::success,
                 [](int code, const QByteArray &resp) {
    qDebug() << "Status:" << code;
    qDebug() << "Response:" << resp;
});

// POST JSON
QJsonObject json;
json["username"] = "alice";
json["score"]    = 9000;
poster.postJson("https://httpbin.org/post", json);

// POST form
QMap<QString, QString> form;
form["name"]  = "Bob";
form["email"] = "bob@example.com";
poster.postFormData("https://httpbin.org/post", form);
```

---

## QNetworkReply Signals

`QNetworkReply` exposes several signals for monitoring request lifecycle.
The diagram below illustrates the signal flow for a typical HTTP request:

```
  GET request fired
         |
         v
  [DNS resolution]
         |
         v
  [TCP connect / TLS handshake]
         |
         v
  uploadProgress(sent, total)    <-- fires as request body is uploaded
         |     (for POST/PUT)
         v
  readyRead()   <----------+      <-- fires when new data chunks arrive
         |                 |
         |          (stream chunk)
         |                 |
         +---------> (repeat while downloading)
         |
         v
  downloadProgress(received, total)  <-- fires periodically
         |
         v
  finished()                          <-- fires once, after all data
         |
   +-----+--------+
   |               |
  error()      no error
  errorString()  readAll() → data
```

### Comprehensive Signal Example

```cpp
// replywatcher.h
#pragma once
#include <QObject>
#include <QNetworkReply>
#include <QElapsedTimer>

class ReplyWatcher : public QObject
{
    Q_OBJECT
public:
    explicit ReplyWatcher(QNetworkReply *reply, QObject *parent = nullptr);

signals:
    void progress(int percent);
    void done(const QByteArray &data);
    void failed(QNetworkReply::NetworkError code, const QString &msg);

private:
    QNetworkReply  *m_reply;
    QByteArray      m_buffer;
    QElapsedTimer   m_timer;
};
```

```cpp
// replywatcher.cpp
#include "replywatcher.h"
#include <QDebug>

ReplyWatcher::ReplyWatcher(QNetworkReply *reply, QObject *parent)
    : QObject(parent)
    , m_reply(reply)
{
    m_timer.start();

    // --- readyRead: accumulate streaming data ---
    connect(reply, &QNetworkReply::readyRead, this, [this]() {
        m_buffer.append(m_reply->readAll());
    });

    // --- downloadProgress: update progress bar ---
    connect(reply, &QNetworkReply::downloadProgress,
            this, [this](qint64 received, qint64 total) {
        if (total > 0) {
            int pct = static_cast<int>((received * 100) / total);
            emit progress(pct);
        }
    });

    // --- uploadProgress: for POST/PUT requests ---
    connect(reply, &QNetworkReply::uploadProgress,
            this, [](qint64 sent, qint64 total) {
        if (total > 0) {
            qDebug() << "Upload:" << sent << "/" << total
                     << QString("(%1%)").arg(sent * 100 / total);
        }
    });

    // --- sslErrors: inspect and optionally ignore ---
    connect(reply, &QNetworkReply::sslErrors,
            this, [this](const QList<QSslError> &errors) {
        for (const QSslError &err : errors)
            qWarning() << "SSL error:" << err.errorString();
        // DO NOT call ignoreSslErrors() in production!
        // m_reply->ignoreSslErrors();
    });

    // --- finished: final signal, check for errors ---
    connect(reply, &QNetworkReply::finished, this, [this]() {
        qDebug() << "Request finished in"
                 << m_timer.elapsed() << "ms";

        m_reply->deleteLater();

        if (m_reply->error() != QNetworkReply::NoError) {
            emit failed(m_reply->error(), m_reply->errorString());
            return;
        }

        // Append any leftover bytes
        m_buffer.append(m_reply->readAll());
        emit done(m_buffer);
    });

    // --- errorOccurred (Qt 5.15+ / Qt 6) ---
    // Replaces deprecated error(QNetworkReply::NetworkError) signal
    connect(reply,
            &QNetworkReply::errorOccurred,
            this,
            [this](QNetworkReply::NetworkError code) {
        qWarning() << "Network error code:" << code;
    });
}
```

### Signal Summary Table

```
Signal                      | Fires When
----------------------------|------------------------------------------
readyRead()                 | New data bytes available in reply buffer
downloadProgress(got, tot)  | Progress update (tot may be -1 if unknown)
uploadProgress(sent, tot)   | Request body upload progress (POST/PUT)
sslErrors(list)             | SSL certificate errors encountered
finished()                  | Request complete (success or failure)
errorOccurred(code)         | Network error detected (Qt 5.15+)
```

---

## SSL/TLS Configuration

### Default SSL Behavior

Qt uses OpenSSL (or Secure Transport on macOS, SChannel on Windows) automatically
for `https://` URLs. No extra code is needed for trusted CA certificates.

### Custom SSL Configuration

```cpp
// sslconfighelper.h
#pragma once
#include <QSslConfiguration>
#include <QSslCertificate>
#include <QSslKey>
#include <QNetworkRequest>

class SslConfigHelper
{
public:
    // Build a configuration that pins a specific server certificate
    static QSslConfiguration pinnedCertConfig(const QString &certPath);

    // Mutual TLS (client certificate authentication)
    static QSslConfiguration mutualTlsConfig(
        const QString &clientCertPath,
        const QString &clientKeyPath,
        const QString &caCertPath);

    // Apply config to a request
    static void applyTo(QNetworkRequest &request,
                        const QSslConfiguration &config);
};
```

```cpp
// sslconfighelper.cpp
#include "sslconfighelper.h"
#include <QFile>
#include <QDebug>

QSslConfiguration SslConfigHelper::pinnedCertConfig(const QString &certPath)
{
    // Load the expected server certificate
    QFile certFile(certPath);
    if (!certFile.open(QIODevice::ReadOnly)) {
        qWarning() << "Cannot open certificate:" << certPath;
        return QSslConfiguration::defaultConfiguration();
    }

    QSslCertificate expectedCert(&certFile, QSsl::Pem);
    certFile.close();

    if (expectedCert.isNull()) {
        qWarning() << "Invalid certificate file";
        return QSslConfiguration::defaultConfiguration();
    }

    QSslConfiguration config = QSslConfiguration::defaultConfiguration();

    // Use TLS 1.2 minimum
    config.setProtocol(QSsl::TlsV1_2OrLater);

    // Add the pinned cert to the CA list
    QList<QSslCertificate> certs = config.caCertificates();
    certs.append(expectedCert);
    config.setCaCertificates(certs);

    return config;
}

QSslConfiguration SslConfigHelper::mutualTlsConfig(
    const QString &clientCertPath,
    const QString &clientKeyPath,
    const QString &caCertPath)
{
    QSslConfiguration config = QSslConfiguration::defaultConfiguration();
    config.setProtocol(QSsl::TlsV1_2OrLater);

    // Load client certificate
    QFile certFile(clientCertPath);
    certFile.open(QIODevice::ReadOnly);
    QSslCertificate clientCert(&certFile, QSsl::Pem);
    certFile.close();

    // Load private key (no passphrase in this example)
    QFile keyFile(clientKeyPath);
    keyFile.open(QIODevice::ReadOnly);
    QSslKey privateKey(&keyFile, QSsl::Rsa, QSsl::Pem);
    keyFile.close();

    // Load CA certificate
    QFile caFile(caCertPath);
    caFile.open(QIODevice::ReadOnly);
    QSslCertificate caCert(&caFile, QSsl::Pem);
    caFile.close();

    if (clientCert.isNull() || privateKey.isNull() || caCert.isNull()) {
        qWarning() << "One or more TLS files are invalid";
        return QSslConfiguration::defaultConfiguration();
    }

    config.setLocalCertificate(clientCert);
    config.setPrivateKey(privateKey);
    config.setCaCertificates({ caCert });

    qDebug() << "Mutual TLS configured. Client cert subject:"
             << clientCert.subjectInfo(QSslCertificate::CommonName);

    return config;
}

void SslConfigHelper::applyTo(QNetworkRequest &request,
                               const QSslConfiguration &config)
{
    request.setSslConfiguration(config);
}
```

### Handling SSL Errors

```cpp
// In your NetworkManager setup:
connect(m_manager, &QNetworkAccessManager::sslErrors,
        this, [](QNetworkReply *reply,
                 const QList<QSslError> &errors) {

    for (const QSslError &err : errors) {
        qWarning() << "SSL Error:" << err.errorString();

        // Log the offending certificate
        QSslCertificate cert = err.certificate();
        if (!cert.isNull()) {
            qWarning() << "  Issuer:"
                       << cert.issuerInfo(
                              QSslCertificate::Organization);
            qWarning() << "  Expiry:" << cert.expiryDate();
        }
    }

    // *** Only ignore errors during development / with known-safe certs ***
    // reply->ignoreSslErrors(errors);
});
```

### SSL Architecture Diagram

```
  Client (Qt App)                         Server
  +--------------+                   +-------------------+
  |              |  ClientHello  --> |                   |
  |  QSsl        |  <-- ServerHello  |  TLS Handshake    |
  |  Config      |  <-- Certificate  |                   |
  |              |  Verify cert      |                   |
  |  CA certs    |  (against CA or   |                   |
  |  Client cert |   pinned cert)    |                   |
  |  Private key |  ClientCert  -->  |  (mutual TLS)     |
  |              |  Finished    -->  |                   |
  |              |  <-- Finished     |                   |
  +--------------+  Encrypted data   +-------------------+
                    <=============>
```

---

## Cookie Jars

Qt provides `QNetworkCookieJar` as an in-memory store. You can subclass it to
add persistence, filtering, or custom policies.

### Persistent Cookie Jar

```cpp
// persistentcookiejar.h
#pragma once
#include <QNetworkCookieJar>
#include <QNetworkCookie>
#include <QString>

class PersistentCookieJar : public QNetworkCookieJar
{
    Q_OBJECT
public:
    explicit PersistentCookieJar(const QString &storePath,
                                  QObject *parent = nullptr);
    ~PersistentCookieJar();

    // Override to add filtering or logging
    bool setCookiesFromUrl(const QList<QNetworkCookie> &cookies,
                           const QUrl &url) override;

    QList<QNetworkCookie> cookiesForUrl(const QUrl &url) const override;

    void save();
    void load();

    void clearAll();

private:
    QString m_storePath;
};
```

```cpp
// persistentcookiejar.cpp
#include "persistentcookiejar.h"
#include <QFile>
#include <QDataStream>
#include <QDebug>

PersistentCookieJar::PersistentCookieJar(const QString &storePath,
                                          QObject *parent)
    : QNetworkCookieJar(parent)
    , m_storePath(storePath)
{
    load();
}

PersistentCookieJar::~PersistentCookieJar()
{
    save();
}

bool PersistentCookieJar::setCookiesFromUrl(
    const QList<QNetworkCookie> &cookies, const QUrl &url)
{
    // Log incoming cookies
    for (const QNetworkCookie &cookie : cookies) {
        qDebug() << "[Cookie Set]" << url.host()
                 << cookie.name() << "="
                 << (cookie.isHttpOnly() ? "<httponly>" : cookie.value());
    }
    return QNetworkCookieJar::setCookiesFromUrl(cookies, url);
}

QList<QNetworkCookie> PersistentCookieJar::cookiesForUrl(
    const QUrl &url) const
{
    QList<QNetworkCookie> cookies =
        QNetworkCookieJar::cookiesForUrl(url);
    qDebug() << "[Cookies Sent]" << url.host()
             << "count:" << cookies.size();
    return cookies;
}

void PersistentCookieJar::save()
{
    QFile file(m_storePath);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "Cannot save cookie jar to" << m_storePath;
        return;
    }

    QDataStream stream(&file);
    // Only save persistent (non-session) cookies
    QList<QNetworkCookie> all = allCookies();
    QList<QNetworkCookie> persistent;
    for (const QNetworkCookie &c : all) {
        if (!c.isSessionCookie())
            persistent.append(c);
    }

    stream << (qint32)persistent.size();
    for (const QNetworkCookie &c : persistent)
        stream << c.toRawForm();

    qDebug() << "Saved" << persistent.size() << "cookies to" << m_storePath;
}

void PersistentCookieJar::load()
{
    QFile file(m_storePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return;

    QDataStream stream(&file);
    qint32 count = 0;
    stream >> count;

    QList<QNetworkCookie> cookies;
    for (qint32 i = 0; i < count; ++i) {
        QByteArray raw;
        stream >> raw;
        auto parsed = QNetworkCookie::parseCookies(raw);
        cookies.append(parsed);
    }

    setAllCookies(cookies);
    qDebug() << "Loaded" << cookies.size() << "cookies from" << m_storePath;
}

void PersistentCookieJar::clearAll()
{
    setAllCookies({});
    QFile::remove(m_storePath);
    qDebug() << "Cookie jar cleared";
}
```

### Attaching the Cookie Jar

```cpp
// In application setup:
auto *cookieJar = new PersistentCookieJar(
    QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
    + "/cookies.dat",
    this
);

m_manager->setCookieJar(cookieJar);
// cookieJar is now owned by m_manager
```

### Cookie Flow Diagram

```
  First Request (login)
  ----------------------
  Client  ---[POST /login]--->  Server
          <--[200 OK        ]--
          <--[Set-Cookie:    ]--
               session=abc123
               HttpOnly; Secure; Path=/

  Cookie Jar stores: session=abc123 for domain

  Second Request (authenticated)
  --------------------------------
  Client  ---[GET /dashboard]--->  Server
          ---[Cookie:          ]-->
               session=abc123
          <--[200 OK           ]--
               (user data)

  PersistentCookieJar writes to disk on destruction
```

---

## Integrating with QML via C++ Wrapper Models

The recommended pattern is to expose a `QObject`-derived C++ class to QML as a
context property or registered type. The class wraps QNAM and presents data via
`Q_PROPERTY` with `NOTIFY` signals.

### REST Model for QML

```cpp
// restmodel.h
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QJsonArray>
#include <QVariantList>

class RestModel : public QObject
{
    Q_OBJECT

    // Properties visible to QML
    Q_PROPERTY(bool     loading  READ loading  NOTIFY loadingChanged)
    Q_PROPERTY(QString  error    READ error    NOTIFY errorChanged)
    Q_PROPERTY(QVariantList items READ items   NOTIFY itemsChanged)

public:
    explicit RestModel(QObject *parent = nullptr);

    bool        loading() const { return m_loading; }
    QString     error()   const { return m_error;   }
    QVariantList items()  const { return m_items;   }

    // Callable from QML via Connections or direct binding
    Q_INVOKABLE void fetch(const QString &url);
    Q_INVOKABLE void postItem(const QString &url,
                              const QVariantMap &data);
    Q_INVOKABLE void clearError();

signals:
    void loadingChanged();
    void errorChanged();
    void itemsChanged();
    void fetchComplete(int count);

private:
    void setLoading(bool v);
    void setError(const QString &e);
    void parseJsonArray(const QByteArray &data);

    QNetworkAccessManager *m_manager;
    bool                   m_loading = false;
    QString                m_error;
    QVariantList           m_items;
};
```

```cpp
// restmodel.cpp
#include "restmodel.h"
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>

RestModel::RestModel(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
{}

void RestModel::fetch(const QString &url)
{
    if (m_loading) return;         // Prevent concurrent fetches
    setLoading(true);
    setError(QString());

    QNetworkRequest request(QUrl(url));
    request.setRawHeader("Accept", "application/json");

    QNetworkReply *reply = m_manager->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        setLoading(false);

        if (reply->error() != QNetworkReply::NoError) {
            setError(reply->errorString());
            return;
        }

        parseJsonArray(reply->readAll());
    });
}

void RestModel::postItem(const QString &url, const QVariantMap &data)
{
    QNetworkRequest request(QUrl(url));
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      "application/json");

    QJsonObject obj = QJsonObject::fromVariantMap(data);
    QByteArray  body = QJsonDocument(obj).toJson(QJsonDocument::Compact);

    QNetworkReply *reply = m_manager->post(request, body);
    setLoading(true);

    connect(reply, &QNetworkReply::finished, this, [this, reply, url]() {
        reply->deleteLater();
        setLoading(false);

        if (reply->error() != QNetworkReply::NoError) {
            setError(reply->errorString());
            return;
        }

        // Refresh list after successful post
        fetch(url);
    });
}

void RestModel::clearError()
{
    setError(QString());
}

void RestModel::setLoading(bool v)
{
    if (m_loading == v) return;
    m_loading = v;
    emit loadingChanged();
}

void RestModel::setError(const QString &e)
{
    if (m_error == e) return;
    m_error = e;
    emit errorChanged();
}

void RestModel::parseJsonArray(const QByteArray &data)
{
    QJsonParseError parseErr;
    QJsonDocument   doc = QJsonDocument::fromJson(data, &parseErr);

    if (parseErr.error != QJsonParseError::NoError) {
        setError("JSON parse error: " + parseErr.errorString());
        return;
    }

    QVariantList items;

    if (doc.isArray()) {
        items = doc.array().toVariantList();
    } else if (doc.isObject()) {
        // Some APIs wrap array in an object: { "data": [...] }
        QJsonObject obj = doc.object();
        if (obj.contains("data") && obj["data"].isArray())
            items = obj["data"].toArray().toVariantList();
        else
            items.append(obj.toVariantMap());
    }

    m_items = items;
    emit itemsChanged();
    emit fetchComplete(items.size());

    qDebug() << "Parsed" << items.size() << "items";
}
```

### Registering with QML

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "restmodel.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Option A: Register as QML type (Qt 5.15+)
    qmlRegisterType<RestModel>("com.example", 1, 0, "RestModel");

    // Option B: Expose as context property (simpler for single instance)
    QQmlApplicationEngine engine;
    RestModel model;
    engine.rootContext()->setContextProperty("restModel", &model);

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

### QML Usage

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import com.example 1.0   // if using Option A

ApplicationWindow {
    visible: true
    width:   640
    height:  480
    title:   "QNetworkAccessManager + QML"

    // Option A: instantiate type
    RestModel {
        id: myModel
        onFetchComplete: console.log("Got", count, "items")
    }

    // BusyIndicator while loading
    BusyIndicator {
        anchors.centerIn: parent
        running: restModel.loading   // Option B (context property)
    }

    // Error banner
    Rectangle {
        visible: restModel.error.length > 0
        color: "#ffcccc"
        width: parent.width
        height: 40
        anchors.top: parent.top

        Text {
            anchors.centerIn: parent
            text: restModel.error
            color: "red"
        }

        MouseArea {
            anchors.fill: parent
            onClicked: restModel.clearError()
        }
    }

    // Data list
    ListView {
        anchors.fill: parent
        anchors.topMargin: restModel.error.length > 0 ? 40 : 0
        model: restModel.items

        delegate: ItemDelegate {
            width: ListView.view.width
            text:  modelData["title"] || modelData["name"] || JSON.stringify(modelData)
        }
    }

    // Load button
    Button {
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: 16
        text: "Load Items"
        onClicked: restModel.fetch("https://jsonplaceholder.typicode.com/todos")
    }
}
```

### C++ / QML Integration Diagram

```
  C++ Side                          QML Side
  +-----------------------+         +---------------------------+
  | RestModel (QObject)   |         |  ApplicationWindow        |
  |                       | <-----> |                           |
  |  Q_PROPERTY loading   | signal  |  BusyIndicator.running:   |
  |  Q_PROPERTY error     | ------> |    restModel.loading      |
  |  Q_PROPERTY items     |         |                           |
  |                       |         |  ListView.model:          |
  |  Q_INVOKABLE fetch()  | <------ |    restModel.items        |
  |  Q_INVOKABLE post()   |  call   |                           |
  |                       |         |  Button.onClicked:        |
  +-----------+-----------+         |    restModel.fetch(url)   |
              |                     +---------------------------+
              | uses
              v
  +-------------------------+
  | QNetworkAccessManager   |
  | GET / POST requests     |
  +-------------------------+
              |
              v
       Remote HTTP API
```

---

## Error Handling & Timeouts

### Timeout Wrapper

Qt does not natively provide per-request timeouts before Qt 5.15.
Here is a robust wrapper for older versions and a note for Qt 6:

```cpp
// timeoutrequest.h
#pragma once
#include <QObject>
#include <QNetworkReply>
#include <QTimer>

class TimeoutRequest : public QObject
{
    Q_OBJECT
public:
    TimeoutRequest(QNetworkReply *reply,
                   int timeoutMs = 15000,
                   QObject *parent = nullptr);

signals:
    void timedOut();

private:
    QNetworkReply *m_reply;
    QTimer        *m_timer;
};
```

```cpp
// timeoutrequest.cpp
#include "timeoutrequest.h"
#include <QDebug>

TimeoutRequest::TimeoutRequest(QNetworkReply *reply,
                               int timeoutMs,
                               QObject *parent)
    : QObject(parent)
    , m_reply(reply)
    , m_timer(new QTimer(this))
{
    m_timer->setSingleShot(true);
    m_timer->setInterval(timeoutMs);

    // Timer fires → abort the reply
    connect(m_timer, &QTimer::timeout, this, [this]() {
        qWarning() << "Request timed out, aborting";
        m_reply->abort();   // triggers finished() with AbortedError
        emit timedOut();
    });

    // Cancel timer when reply finishes normally
    connect(m_reply, &QNetworkReply::finished,
            m_timer, &QTimer::stop);

    m_timer->start();
}

// Qt 5.15+ / Qt 6 native approach:
// QNetworkRequest request(url);
// request.setTransferTimeout(15000); // ms, 0 = no timeout
```

### Common Network Errors

```
QNetworkReply::NetworkError        | Meaning
-----------------------------------|--------------------------------------------
NoError                            | Success
ConnectionRefusedError             | Server actively refused connection
RemoteHostClosedError              | Server closed connection unexpectedly
HostNotFoundError                  | DNS resolution failed
TimeoutError                       | Connection/response timed out
OperationCanceledError             | reply->abort() was called
SslHandshakeFailedError            | TLS/SSL negotiation failed
ContentNotFoundError               | HTTP 404
AuthenticationRequiredError        | HTTP 401
ContentOperationNotPermittedError  | HTTP 403
InternalServerError                | HTTP 500
```

### Retry Logic Example

```cpp
class RetryManager : public QObject
{
    Q_OBJECT
public:
    RetryManager(QNetworkAccessManager *mgr,
                 int maxRetries = 3,
                 QObject *parent = nullptr)
        : QObject(parent)
        , m_manager(mgr)
        , m_maxRetries(maxRetries)
    {}

    void get(const QNetworkRequest &req)
    {
        attempt(req, 0);
    }

signals:
    void success(const QByteArray &data);
    void failed(const QString &error);

private:
    void attempt(const QNetworkRequest &req, int tries)
    {
        QNetworkReply *reply = m_manager->get(req);

        connect(reply, &QNetworkReply::finished, this,
                [this, reply, req, tries]() {
            reply->deleteLater();

            if (reply->error() == QNetworkReply::NoError) {
                emit success(reply->readAll());
                return;
            }

            bool retryable =
                (reply->error() == QNetworkReply::TimeoutError ||
                 reply->error() == QNetworkReply::TemporaryNetworkFailureError);

            if (retryable && tries < m_maxRetries) {
                int delay = 1000 * (1 << tries);  // exponential backoff
                qDebug() << "Retrying in" << delay << "ms"
                         << "(attempt" << tries + 1 << ")";
                QTimer::singleShot(delay, this, [this, req, tries]() {
                    attempt(req, tries + 1);
                });
            } else {
                emit failed(reply->errorString());
            }
        });
    }

    QNetworkAccessManager *m_manager;
    int                    m_maxRetries;
};
```

---

## Summary

`QNetworkAccessManager` is Qt's foundation for all HTTP/HTTPS communication.
Understanding its patterns is essential for any networked Qt application.

```
TOPIC                    KEY POINTS
-----------------------  ---------------------------------------------------
QNetworkAccessManager    Single instance per app; manages connection pool,
                         proxy, cookies, SSL config

GET / POST               get() and post() return QNetworkReply* immediately;
                         always call reply->deleteLater()

QNetworkReply signals    readyRead() for streaming, downloadProgress() for
                         progress bars, finished() for completion,
                         errorOccurred() (Qt 5.15+) for errors

SSL / TLS                Use QSslConfiguration for custom CAs, certificate
                         pinning, and mutual TLS; NEVER ignore SSL errors
                         in production

Cookie Jars              Subclass QNetworkCookieJar for persistence,
                         filtering, and cross-session cookies

QML Integration          Expose a QObject with Q_PROPERTY + NOTIFY + 
                         Q_INVOKABLE; bind loading/error/items in QML;
                         keep network logic in C++

Error Handling           Check reply->error() in finished(); use abort()
                         for timeouts; implement exponential backoff for
                         retriable errors
```

### Best Practices Checklist

```
[x] Use ONE QNetworkAccessManager per application
[x] Always call reply->deleteLater() in finished() handler
[x] Set Content-Type headers on POST/PUT requests
[x] Use QNetworkRequest::NoLessSafeRedirectPolicy for auto-redirects
[x] Configure QSslConfiguration — never blindly ignore SSL errors
[x] Subclass QNetworkCookieJar for persistent sessions
[x] Expose C++ models to QML with Q_PROPERTY + NOTIFY signals
[x] Implement request timeouts (setTransferTimeout in Qt 5.15+)
[x] Parse HTTP status codes as well as network-level errors
[x] Use exponential backoff when retrying transient failures
```

---

*End of Document 56 — QNetworkAccessManager & HTTP*