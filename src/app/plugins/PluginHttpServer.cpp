#include "PluginHttpServer.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QMap>
#include <QNetworkInterface>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace {

constexpr qint64 kMaxHeaderBytes = 64 * 1024;
constexpr int kIdleTimeoutMs = 45000;
constexpr int kPendingTimeoutMs = 20000;
constexpr qint64 kMaxWsMessageBytes = 16LL * 1024 * 1024;
constexpr qint64 kMaxHttpSendBytes = 64LL * 1024 * 1024;
const char* kWsGuid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

QString statusReason(int code) {
    switch (code) {
        case 200: return QStringLiteral("OK");
        case 201: return QStringLiteral("Created");
        case 204: return QStringLiteral("No Content");
        case 206: return QStringLiteral("Partial Content");
        case 301: return QStringLiteral("Moved Permanently");
        case 304: return QStringLiteral("Not Modified");
        case 400: return QStringLiteral("Bad Request");
        case 401: return QStringLiteral("Unauthorized");
        case 403: return QStringLiteral("Forbidden");
        case 404: return QStringLiteral("Not Found");
        case 405: return QStringLiteral("Method Not Allowed");
        case 413: return QStringLiteral("Payload Too Large");
        case 500: return QStringLiteral("Internal Server Error");
        case 501: return QStringLiteral("Not Implemented");
        case 504: return QStringLiteral("Gateway Timeout");
        default: return code >= 200 && code < 600 ? QStringLiteral("OK") : QStringLiteral("OK");
    }
}

QString mimeTypeFor(const QString& filePath) {
    const QString ext = QFileInfo(filePath).suffix().toLower();
    static const QMap<QString, QString> types{
        {QStringLiteral("html"), QStringLiteral("text/html; charset=utf-8")},
        {QStringLiteral("htm"), QStringLiteral("text/html; charset=utf-8")},
        {QStringLiteral("css"), QStringLiteral("text/css; charset=utf-8")},
        {QStringLiteral("js"), QStringLiteral("application/javascript; charset=utf-8")},
        {QStringLiteral("mjs"), QStringLiteral("application/javascript; charset=utf-8")},
        {QStringLiteral("json"), QStringLiteral("application/json; charset=utf-8")},
        {QStringLiteral("svg"), QStringLiteral("image/svg+xml")},
        {QStringLiteral("png"), QStringLiteral("image/png")},
        {QStringLiteral("jpg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("jpeg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("webp"), QStringLiteral("image/webp")},
        {QStringLiteral("gif"), QStringLiteral("image/gif")},
        {QStringLiteral("ico"), QStringLiteral("image/x-icon")},
        {QStringLiteral("woff"), QStringLiteral("font/woff")},
        {QStringLiteral("woff2"), QStringLiteral("font/woff2")},
        {QStringLiteral("ttf"), QStringLiteral("font/ttf")},
        {QStringLiteral("txt"), QStringLiteral("text/plain; charset=utf-8")},
        {QStringLiteral("wasm"), QStringLiteral("application/wasm")},
        {QStringLiteral("mp3"), QStringLiteral("audio/mpeg")},
        {QStringLiteral("mp4"), QStringLiteral("video/mp4")},
    };
    return types.value(ext, QStringLiteral("application/octet-stream"));
}

QString cleanHeaderToken(QString v) {
    v.remove(QLatin1Char('\r'));
    v.remove(QLatin1Char('\n'));
    return v.trimmed().left(4096);
}

QByteArray buildWsFrame(int opcode, const QByteArray& payload) {
    QByteArray frame;
    frame.reserve(payload.size() + 10);
    frame.append(static_cast<char>(0x80 | (opcode & 0x0F)));
    const auto len = static_cast<quint64>(payload.size());
    if (len < 126) {
        frame.append(static_cast<char>(len));
    } else if (len <= 0xFFFF) {
        frame.append(static_cast<char>(126));
        frame.append(static_cast<char>((len >> 8) & 0xFF));
        frame.append(static_cast<char>(len & 0xFF));
    } else {
        frame.append(static_cast<char>(127));
        for (int shift = 56; shift >= 0; shift -= 8)
            frame.append(static_cast<char>((len >> shift) & 0xFF));
    }
    frame.append(payload);
    return frame;
}

QVariantMap decodeQueryMap(const QString& queryString) {
    QVariantMap out;
    const QUrlQuery q(queryString);
    for (const auto& pair : q.queryItems(QUrl::FullyDecoded)) {
        const QString k = pair.first;
        if (!out.contains(k)) out.insert(k, pair.second);
    }
    return out;
}

} // namespace

PluginHttpServer::PluginHttpServer(QObject* parent) : QObject(parent) {}

PluginHttpServer::~PluginHttpServer() {
    stop();
}

bool PluginHttpServer::listen(const Options& options, QString* error) {
    stop();
    m_options = options;
    m_options.maxBodyMb = qBound(1, options.maxBodyMb, 128);
    if (m_options.authToken.size() < 16) m_options.authRequired = false;

    m_server = new QTcpServer(this);
    m_server->setMaxPendingConnections(128);
    const QHostAddress bindAddr = options.host == QLatin1String("0.0.0.0")
        ? QHostAddress::AnyIPv4 : QHostAddress(options.host);
    if (!m_server->listen(bindAddr, static_cast<quint16>(qBound(0, options.port, 65535)))) {
        if (error) *error = QStringLiteral("端口监听失败：") + m_server->errorString();
        m_server->deleteLater();
        m_server = nullptr;
        return false;
    }

    connect(m_server, &QTcpServer::newConnection, this, [this]() {
        while (m_server && m_server->hasPendingConnections()) {
            QTcpSocket* sock = m_server->nextPendingConnection();
            if (!sock) break;
            if (m_conns.size() >= 512) {
                sock->abort();
                sock->deleteLater();
                continue;
            }
            sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);
            Connection c;
            c.socket = sock;
            c.clientId = QUuid::createUuid().toString(QUuid::WithoutBraces).left(12);
            c.remoteAddress = sock->peerAddress().toString();
            auto* timer = new QTimer(sock);
            timer->setSingleShot(true);
            timer->setInterval(kIdleTimeoutMs);
            connect(timer, &QTimer::timeout, sock, [sock]() {
                sock->disconnectFromHost();
                if (sock->state() == QAbstractSocket::UnconnectedState) sock->deleteLater();
            });
            timer->start();
            c.idleTimer = timer;

            connect(sock, &QTcpSocket::readyRead, this, [this, sock]() { handleReadyRead(sock); });
            connect(sock, &QTcpSocket::disconnected, this, [this, sock]() { handleDisconnected(sock); });
            connect(sock, &QObject::destroyed, this, [this, sock]() {
                m_conns.remove(sock);
            });
            m_conns.insert(sock, c);
        }
    });
    return true;
}

void PluginHttpServer::stop() {
    m_pending.clear();
    m_wsById.clear();
    const QList<QTcpSocket*> socks = m_conns.keys();
    m_conns.clear();
    for (QTcpSocket* s : socks) {
        if (s) {
            s->abort();
            s->deleteLater();
        }
    }
    if (m_server) {
        m_server->close();
        m_server->disconnect(this);
        m_server->deleteLater();
        m_server = nullptr;
    }
}

bool PluginHttpServer::isListening() const {
    return m_server && m_server->isListening();
}

quint16 PluginHttpServer::serverPort() const {
    return m_server ? m_server->serverPort() : 0;
}

void PluginHttpServer::handleReadyRead(QTcpSocket* sock) {
    auto it = m_conns.find(sock);
    if (it == m_conns.end() || !sock) return;
    if (it.value().idleTimer) it.value().idleTimer->start();
    it.value().buffer.append(sock->readAll());
    if (it.value().upgraded) processWsBuffer(sock);
    else processHttpBuffer(sock);
}

void PluginHttpServer::handleDisconnected(QTcpSocket* sock) {
    auto it = m_conns.find(sock);
    if (it != m_conns.end()) {
        const QString cid = it.value().clientId;
        if (it.value().upgraded && onWsEventHandler) {
            onWsEventHandler(QVariantMap{
                {QStringLiteral("type"), QStringLiteral("close")},
                {QStringLiteral("clientId"), cid},
                {QStringLiteral("remoteAddress"), it.value().remoteAddress},
            });
        }
        m_wsById.remove(cid);
        m_conns.erase(it);
    }
    sock->deleteLater();
}

bool PluginHttpServer::isTokenValid(const QMap<QString, QString>& headers, const QVariantMap& query) const {
    if (!m_options.authRequired) return true;
    const QString auth = headers.value(QStringLiteral("authorization"));
    if (auth.startsWith(QStringLiteral("Bearer "), Qt::CaseInsensitive)
        && auth.mid(7).trimmed() == m_options.authToken)
        return true;
    if (headers.value(QStringLiteral("x-itsl3-token")) == m_options.authToken) return true;
    if (query.value(QStringLiteral("token")).toString() == m_options.authToken) return true;
    const QString cookie = headers.value(QStringLiteral("cookie"));
    const QString needle = QStringLiteral("itsl3_token=") + m_options.authToken;
    return cookie.contains(needle);
}

bool PluginHttpServer::isAuthorized(const QMap<QString, QString>& headers, const QVariantMap& query,
                                    QString* issuedCookie) const {
    if (issuedCookie) issuedCookie->clear();
    if (!isTokenValid(headers, query)) return false;
    // URL 携带正确 token 时下发 HttpOnly Cookie，方便静态网页后续 fetch 与 WebSocket 免带参数
    if (m_options.authRequired && query.value(QStringLiteral("token")).toString() == m_options.authToken && issuedCookie)
        *issuedCookie = QStringLiteral("itsl3_token=%1; Path=/; HttpOnly; SameSite=Strict").arg(m_options.authToken);
    return true;
}

void PluginHttpServer::processHttpBuffer(QTcpSocket* sock) {
    auto it = m_conns.find(sock);
    if (it == m_conns.end()) return;
    QByteArray& buf = it.value().buffer;
    const int headerEnd = buf.indexOf("\r\n\r\n");
    if (headerEnd < 0) {
        if (buf.size() > kMaxHeaderBytes) {
            respondHttp(sock, 413, {{QStringLiteral("Content-Type"), QStringLiteral("text/plain; charset=utf-8")}},
                        QStringLiteral("请求头过大").toUtf8(), true);
        }
        return;
    }

    const QList<QByteArray> lines = buf.left(headerEnd).split('\n');
    if (lines.isEmpty()) { sock->disconnectFromHost(); return; }
    const QList<QByteArray> reqLine = lines.first().trimmed().split(' ');
    if (reqLine.size() != 3) {
        respondHttp(sock, 400, {}, QStringLiteral("非法 HTTP 请求行").toUtf8(), true);
        return;
    }
    const QString method = QString::fromLatin1(reqLine.at(0)).toUpper();
    const QString rawTarget = QString::fromUtf8(reqLine.at(1));
    const QString httpVer = QString::fromLatin1(reqLine.at(2));

    QMap<QString, QString> headers;
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        const int colon = line.indexOf(':');
        if (colon <= 0) continue;
        headers.insert(QString::fromLatin1(line.left(colon)).trimmed().toLower(),
                       QString::fromUtf8(line.mid(colon + 1)).trimmed().left(8192));
    }

    qint64 contentLength = 0;
    bool badLength = false;
    if (headers.contains(QStringLiteral("content-length"))) {
        bool ok = false;
        contentLength = headers.value(QStringLiteral("content-length")).toLongLong(&ok);
        if (!ok || contentLength < 0) badLength = true;
    }
    if (headers.value(QStringLiteral("transfer-encoding")).contains(QStringLiteral("chunked"), Qt::CaseInsensitive)) {
        buf.clear();
        respondHttp(sock, 501, {{QStringLiteral("Content-Type"), QStringLiteral("text/plain; charset=utf-8")}},
                    QStringLiteral("不支持 chunked 请求体，请使用 Content-Length").toUtf8(), true);
        return;
    }
    const qint64 maxBody = static_cast<qint64>(m_options.maxBodyMb) * 1024 * 1024;
    if (badLength || contentLength > maxBody) {
        buf.clear();
        respondHttp(sock, 413, {{QStringLiteral("Content-Type"), QStringLiteral("text/plain; charset=utf-8")}},
                    QStringLiteral("请求体超出限制或 Content-Length 非法").toUtf8(), true);
        return;
    }
    const qint64 totalNeeded = static_cast<qint64>(headerEnd) + 4 + contentLength;
    if (buf.size() < totalNeeded) return; // 等待后续分片到达（不阻塞其他连接）

    const QByteArray body = buf.mid(headerEnd + 4, static_cast<int>(contentLength));
    const bool remainingMore = buf.size() > totalNeeded;
    const QByteArray leftover = buf.mid(totalNeeded);
    buf.clear();

    const QString closeHeader = headers.value(QStringLiteral("connection")).toLower();
    const bool closeAfter = closeHeader == QLatin1String("close")
                            || (httpVer == QLatin1String("HTTP/1.0") && closeHeader != QLatin1String("keep-alive"));

    const int qIdx = rawTarget.indexOf(QLatin1Char('?'));
    const QString rawPath = qIdx >= 0 ? rawTarget.left(qIdx) : rawTarget;
    const QString queryString = qIdx >= 0 ? rawTarget.mid(qIdx + 1) : QString();
    const QString decodedPath = QUrl::fromPercentEncoding(rawPath.toUtf8());
    const QVariantMap query = decodeQueryMap(queryString);

    QString cookieHeader;
    if (!isAuthorized(headers, query, &cookieHeader)) {
        respondHttp(sock, 401, {
            {QStringLiteral("Content-Type"), QStringLiteral("application/json; charset=utf-8")},
            {QStringLiteral("WWW-Authenticate"), QStringLiteral("Bearer")},
        }, QStringLiteral("{\"ok\":false,\"error\":\"未授权：请在 URL 携带 token 参数或在请求头携带 Authorization: Bearer <token>\"}").toUtf8(),
            closeAfter || !leftover.isEmpty());
        if (!leftover.isEmpty()) sock->disconnectFromHost();
        return;
    }

    // WebSocket 升级请求
    if (headers.value(QStringLiteral("upgrade")).toLower() == QLatin1String("websocket")) {
        if (!m_options.websocketEnabled || !headers.contains(QStringLiteral("sec-websocket-key"))) {
            respondHttp(sock, 400, {}, QStringLiteral("WebSocket 未启用或缺少 Key").toUtf8(), true);
            return;
        }
        upgradeWebSocket(sock, headers.value(QStringLiteral("sec-websocket-key")),
                         decodedPath, queryString);
        if (m_conns.contains(sock) && !leftover.isEmpty()) {
            m_conns[sock].buffer.append(leftover);
            processWsBuffer(sock);
        }
        return;
    }

    if (method == QLatin1String("OPTIONS") && m_options.cors) {
        respondHttp(sock, 204, {
            {QStringLiteral("Access-Control-Allow-Origin"), QStringLiteral("*")},
            {QStringLiteral("Access-Control-Allow-Methods"), QStringLiteral("GET, POST, PUT, DELETE, PATCH, OPTIONS")},
            {QStringLiteral("Access-Control-Allow-Headers"), QStringLiteral("Content-Type, Authorization, X-ItsL3-Token")},
        }, QByteArray(), closeAfter);
        return;
    }

    QVariantMap headerMap;
    for (auto h = headers.constBegin(); h != headers.constEnd(); ++h) headerMap.insert(h.key(), h.value());
    QVariantMap reqObj{
        {QStringLiteral("method"), method},
        {QStringLiteral("path"), decodedPath},
        {QStringLiteral("rawPath"), rawPath},
        {QStringLiteral("query"), query},
        {QStringLiteral("queryString"), queryString},
        {QStringLiteral("headers"), headerMap},
        {QStringLiteral("body"), QString::fromUtf8(body)},
        {QStringLiteral("bodyBase64"), QString::fromLatin1(body.toBase64())},
        {QStringLiteral("contentType"), headers.value(QStringLiteral("content-type"))},
        {QStringLiteral("remoteAddress"), it.value().remoteAddress},
        {QStringLiteral("clientId"), it.value().clientId},
        {QStringLiteral("httpVersion"), httpVer},
    };

    PendingEntry pending;
    pending.sock = sock;
    pending.method = method;
    pending.decodedPath = decodedPath;
    pending.queryString = queryString;
    pending.headers = headers;
    pending.cookieHeaderValue = cookieHeader;

    const QString reqId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_pending.insert(reqId, pending);
    QTimer::singleShot(kPendingTimeoutMs, this, [this, reqId]() {
        auto pit = m_pending.constFind(reqId);
        if (pit == m_pending.constEnd()) return;
        PendingEntry pe = pit.value();
        m_pending.erase(pit);
        if (pe.sock) {
            respondHttp(pe.sock.data(), 504, {{QStringLiteral("Content-Type"), QStringLiteral("application/json; charset=utf-8")}},
                        QStringLiteral("{\"ok\":false,\"error\":\"插件处理请求超时\"}").toUtf8(), true);
        }
    });

    QPointer<PluginHttpServer> self(this);
    if (onRequestHandler) {
        onRequestHandler(reqObj, [self, reqId](const QVariantMap& resp) {
            if (self) self->completePending(reqId, resp);
        });
    } else {
        completePending(reqId, QVariantMap()); // 未注册路由处理器：走静态目录兜底
    }
    // 若未走持久连接（如响应已要求关闭）不再继续处理同缓冲残留；keep-alive 残留放到下一轮队列处理
    if (!leftover.isEmpty()) {
        auto cit = m_conns.find(sock);
        if (cit != m_conns.end() && !cit.value().closeAfterWrite && !cit.value().upgraded) {
            cit.value().buffer.append(leftover);
            QMetaObject::invokeMethod(this, [this, sock]() {
                if (m_conns.contains(sock)) processHttpBuffer(sock);
            }, Qt::QueuedConnection);
        }
    }
}

bool PluginHttpServer::completePending(const QString& reqId, const QVariantMap& resp) {
    auto it = m_pending.find(reqId);
    if (it == m_pending.end()) return false;
    PendingEntry pe = it.value();
    m_pending.erase(it);
    QTcpSocket* sock = pe.sock.data();
    if (!sock || !m_conns.contains(sock)) return false;

    auto cit = m_conns.find(sock);
    if (cit.value().closed) return false;

    // 空响应对象 = 交给静态目录兜底；若未启用静态目录则返回 404
    if (resp.isEmpty() || resp.value(QStringLiteral("passthrough")).toBool()) {
        if (!m_options.staticDir.isEmpty() && (pe.method == QLatin1String("GET") || pe.method == QLatin1String("HEAD"))) {
            if (tryServeStatic(sock, pe.method, pe.decodedPath, pe.headers, true)) return true;
        }
        respondHttp(sock, 404, {{QStringLiteral("Content-Type"), QStringLiteral("application/json; charset=utf-8")}},
                    QStringLiteral("{\"error\":\"Not Found\"}").toUtf8(), true);
        return true;
    }

    int status = resp.value(QStringLiteral("status"), 200).toInt();
    status = qBound(100, status, 599);
    QMap<QString, QString> hdrs;
    const QVariantMap customHeaders = resp.value(QStringLiteral("headers")).toMap();
    for (auto h = customHeaders.constBegin(); h != customHeaders.constEnd(); ++h) {
        const QString name = cleanHeaderToken(h.key());
        if (!name.isEmpty()) hdrs.insert(name, cleanHeaderToken(h.value().toString()));
    }
    QByteArray body;
    if (resp.contains(QStringLiteral("bodyBase64"))) {
        body = QByteArray::fromBase64(resp.value(QStringLiteral("bodyBase64")).toString().toLatin1());
        if (!hdrs.contains(QStringLiteral("Content-Type")))
            hdrs.insert(QStringLiteral("Content-Type"), QStringLiteral("application/octet-stream"));
    } else if (resp.contains(QStringLiteral("json"))) {
        body = QJsonDocument::fromVariant(resp.value(QStringLiteral("json"))).toJson(QJsonDocument::Compact);
        if (!hdrs.contains(QStringLiteral("Content-Type")))
            hdrs.insert(QStringLiteral("Content-Type"), QStringLiteral("application/json; charset=utf-8"));
    } else {
        body = resp.value(QStringLiteral("body")).toString().toUtf8();
        if (!hdrs.contains(QStringLiteral("Content-Type")))
            hdrs.insert(QStringLiteral("Content-Type"), QStringLiteral("text/plain; charset=utf-8"));
    }
    if (m_options.cors && !hdrs.contains(QStringLiteral("Access-Control-Allow-Origin")))
        hdrs.insert(QStringLiteral("Access-Control-Allow-Origin"), QStringLiteral("*"));
    const QString connHdr = pe.headers.value(QStringLiteral("connection")).toLower();
    bool closeAfter = (connHdr == QLatin1String("close")) || resp.value(QStringLiteral("close")).toBool();
    respondHttp(sock, status, hdrs, body, closeAfter, pe.cookieHeaderValue);
    return true;
}

bool PluginHttpServer::tryServeStatic(QTcpSocket* sock, const QString& method, const QString& decodedPath,
                                      const QMap<QString, QString>&, bool sendResponseNow) {
    if (m_options.staticDir.isEmpty()) return false;
    const QString cleanRel = QDir::cleanPath(QStringLiteral("/") + decodedPath).mid(1);
    if (cleanRel.startsWith(QStringLiteral(".."))) return false;

    const QString rootAbs = QDir(m_options.staticDir).absolutePath();
    QString candidate = QDir(rootAbs).absoluteFilePath(cleanRel);
    QFileInfo fi(candidate);
    if (fi.isDir()) {
        candidate = QDir(candidate).absoluteFilePath(QStringLiteral("index.html"));
        fi = QFileInfo(candidate);
    }
    bool exists = fi.exists() && fi.isFile();

    // 防符号链接/.. 逃逸：真实路径必须位于 staticDir 根内
    const QString realRoot = QFileInfo(rootAbs).canonicalFilePath();
    const QString realTarget = exists ? fi.canonicalFilePath() : QString();
#ifdef Q_OS_WIN
    const bool inside = !realRoot.isEmpty() && (realTarget.startsWith(realRoot + QLatin1Char('/'), Qt::CaseInsensitive));
#else
    const bool inside = !realRoot.isEmpty() && realTarget.startsWith(realRoot + QLatin1Char('/'));
#endif
    if (!exists || !inside) {
        if (!m_options.spaFallback) return false;
        // SPA 回退：非带扩展名的前端路由交给 index.html
        const QString lastSeg = decodedPath.section(QLatin1Char('/'), -1);
        if (lastSeg.contains(QLatin1Char('.'))) return false;
        candidate = QDir(rootAbs).absoluteFilePath(QStringLiteral("index.html"));
        fi = QFileInfo(candidate);
        if (!fi.exists() || !fi.isFile()) return false;
    }
    if (fi.size() > kMaxHttpSendBytes) return false;

    QFile f(candidate);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QByteArray data = f.readAll();
    if (method == QLatin1String("HEAD")) data.clear();
    QMap<QString, QString> hdrs{
        {QStringLiteral("Content-Type"), mimeTypeFor(candidate)},
        {QStringLiteral("Cache-Control"), mimeTypeFor(candidate).startsWith(QStringLiteral("text/html"))
                                              ? QStringLiteral("no-cache") : QStringLiteral("public, max-age=300")},
    };
    if (sendResponseNow) {
        respondHttp(sock, 200, hdrs, data, false);
        return true;
    }
    respondHttp(sock, 200, hdrs, data, false);
    return true;
}

void PluginHttpServer::respondHttp(QTcpSocket* sock, int status, const QMap<QString, QString>& headers,
                                   const QByteArray& body, bool closeAfter, const QString& cookieValue) {
    auto it = m_conns.find(sock);
    if (it == m_conns.end() || !sock || it.value().closed) return;
    it.value().closed = closeAfter || status >= 500;
    it.value().closeAfterWrite = it.value().closed;
    if (it.value().idleTimer) it.value().idleTimer->start();

    QByteArray head = "HTTP/1.1 " + QByteArray::number(status) + " " + statusReason(status).toLatin1() + "\r\n";
    QMap<QString, QString> out = headers;
    if (!out.contains(QStringLiteral("Content-Type")) && status != 204)
        out.insert(QStringLiteral("Content-Type"), QStringLiteral("text/plain; charset=utf-8"));
    out.insert(QStringLiteral("Content-Length"), QString::number(body.size()));
    out.insert(QStringLiteral("Connection"), it.value().closed ? QStringLiteral("close") : QStringLiteral("keep-alive"));
    out.insert(QStringLiteral("Server"), QStringLiteral("itsl3-plugin-server/1.0.0"));
    for (auto h = out.constBegin(); h != out.constEnd(); ++h) {
        head += cleanHeaderToken(h.key()).toLatin1() + ": " + cleanHeaderToken(h.value()).toLatin1() + "\r\n";
    }
    if (!cookieValue.isEmpty())
        head += "Set-Cookie: " + cookieValue.toLatin1() + "\r\n";
    head += "\r\n";

    // 先写头再写体；非 204 发送原始 body（HEAD 已在调用侧或这里清空）
    sock->write(head);
    if (status != 204) sock->write(body);
    if (it.value().closed) sock->disconnectFromHost();
}

void PluginHttpServer::upgradeWebSocket(QTcpSocket* sock, const QString& key,
                                        const QString& path, const QString& queryString) {
    auto it = m_conns.find(sock);
    if (it == m_conns.end() || !sock) return;
    const QString accept = QString::fromLatin1(QCryptographicHash::hash(
        (key.trimmed() + QLatin1String(kWsGuid)).toLatin1(), QCryptographicHash::Sha1).toBase64());
    QByteArray resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "
                      + accept.toLatin1() + "\r\n\r\n";
    sock->write(resp);

    it.value().upgraded = true;
    it.value().closed = false;
    it.value().buffer.clear(); // 升级帧头已消费（若之前有残留 HTTP 缓冲）
    m_wsById.insert(it.value().clientId, sock);
    if (it.value().idleTimer) it.value().idleTimer->stop();

    if (onWsEventHandler) {
        onWsEventHandler(QVariantMap{
            {QStringLiteral("type"), QStringLiteral("open")},
            {QStringLiteral("clientId"), it.value().clientId},
            {QStringLiteral("path"), path},
            {QStringLiteral("query"), decodeQueryMap(queryString)},
            {QStringLiteral("remoteAddress"), it.value().remoteAddress},
        });
    }
}

void PluginHttpServer::processWsBuffer(QTcpSocket* sock) {
    auto it = m_conns.find(sock);
    if (it == m_conns.end() || !it.value().upgraded) return;
    QByteArray& buf = it.value().buffer;

    while (buf.size() >= 2) {
        const quint8 b0 = static_cast<quint8>(buf.at(0));
        const quint8 b1 = static_cast<quint8>(buf.at(1));
        const bool fin = (b0 & 0x80) != 0;
        const int opcode = b0 & 0x0F;
        const bool masked = (b1 & 0x80) != 0;
        quint64 payloadLen = b1 & 0x7F;
        int headerLen = 2;

        if ((b0 & 0x70) != 0 || !masked) {
            closeWs(it.value().clientId, 1002, QStringLiteral("协议错误"));
            return;
        }
        if (payloadLen == 126 && buf.size() < 4) return;
        if (payloadLen == 127 && buf.size() < 10) return;
        if (payloadLen == 126) {
            payloadLen = (static_cast<quint64>(static_cast<quint8>(buf.at(2))) << 8)
                         | static_cast<quint8>(buf.at(3));
            headerLen = 4;
        } else if (payloadLen == 127) {
            if (buf.size() < 10) return;
            payloadLen = 0;
            for (int i = 0; i < 8; ++i)
                payloadLen = (payloadLen << 8) | static_cast<quint8>(buf.at(2 + i));
            headerLen = 10;
            if (payloadLen & (1ULL << 63)) { closeWs(it.value().clientId, 1002, QStringLiteral("长度非法")); return; }
        }
        if (payloadLen > kMaxWsMessageBytes) {
            closeWs(it.value().clientId, 1009, QStringLiteral("消息过大"));
            return;
        }
        const qint64 total = headerLen + 4 + static_cast<qint64>(payloadLen);
        if (buf.size() < total) return; // 等待整帧到齐
        if (opcode >= 8 && (payloadLen > 125 || !fin)) {
            closeWs(it.value().clientId, 1002, QStringLiteral("控制帧非法"));
            return;
        }

        const QByteArray maskKey = buf.mid(headerLen, 4);
        QByteArray payload = buf.mid(headerLen + 4, static_cast<int>(payloadLen));
        for (int i = 0; i < payload.size(); ++i) payload[i] = payload.at(i) ^ maskKey.at(i % 4);
        buf.remove(0, total);

        handleWsFrame(sock, opcode, fin, payload);
        it = m_conns.find(sock);
        if (it == m_conns.end() || !it.value().upgraded) return;
    }
}

void PluginHttpServer::handleWsFrame(QTcpSocket* sock, int opcode, bool fin, const QByteArray& payload) {
    auto it = m_conns.find(sock);
    if (it == m_conns.end()) return;
    const QString cid = it.value().clientId;

    if (opcode == 0x8) { // Close
        sendWsFrame(sock, 0x8, payload.left(125));
        closeWs(cid, 1000, QString());
        return;
    }
    if (opcode == 0x9) { // Ping -> Pong
        sendWsFrame(sock, 0xA, payload);
        return;
    }
    if (opcode == 0xA) return; // Pong 心跳帧

    QByteArray message;
    int messageOpcode = opcode;
    if (opcode == 0x0) { // Continuation
        if (it.value().fragOpcode == 0) { closeWs(cid, 1002, QStringLiteral("意外续帧")); return; }
        it.value().fragBuffer.append(payload);
        if (it.value().fragBuffer.size() > kMaxWsMessageBytes) { closeWs(cid, 1009, QStringLiteral("消息过大")); return; }
        if (!fin) return;
        message = it.value().fragBuffer;
        messageOpcode = it.value().fragOpcode;
        it.value().fragBuffer.clear();
        it.value().fragOpcode = 0;
    } else if (!fin && (opcode == 0x1 || opcode == 0x2)) {
        it.value().fragOpcode = opcode;
        it.value().fragBuffer = payload;
        if (it.value().fragBuffer.size() > kMaxWsMessageBytes) { closeWs(cid, 1009, QStringLiteral("消息过大")); return; }
        return;
    } else {
        message = payload;
    }

    if (onWsEventHandler) {
        onWsEventHandler(QVariantMap{
            {QStringLiteral("type"), QStringLiteral("message")},
            {QStringLiteral("clientId"), cid},
            {QStringLiteral("data"), messageOpcode == 0x2 ? QString::fromLatin1(message.toBase64()) : QString::fromUtf8(message)},
            {QStringLiteral("isBinary"), messageOpcode == 0x2},
            {QStringLiteral("dataBase64"), QString::fromLatin1(message.toBase64())},
        });
    }
}

void PluginHttpServer::sendWsFrame(QTcpSocket* sock, int opcode, const QByteArray& payload) {
    if (!sock || sock->state() != QAbstractSocket::ConnectedState) return;
    if (sock->bytesToWrite() > 32LL * 1024 * 1024) { sock->abort(); return; }
    sock->write(buildWsFrame(opcode, payload));
}

bool PluginHttpServer::sendWs(const QString& clientId, const QByteArray& data, bool binary) {
    const QPointer<QTcpSocket> sock = m_wsById.value(clientId);
    if (!sock || !m_conns.contains(sock.data())) return false;
    sendWsFrame(sock.data(), binary ? 0x2 : 0x1, data);
    return true;
}

int PluginHttpServer::broadcastWs(const QByteArray& data, bool binary, const QString& excludeClientId) {
    int sent = 0;
    const QList<QString> ids = m_wsById.keys();
    for (const QString& id : ids) {
        if (id == excludeClientId) continue;
        if (sendWs(id, data, binary)) ++sent;
    }
    return sent;
}

bool PluginHttpServer::closeWs(const QString& clientId, int code, const QString& reason) {
    const QPointer<QTcpSocket> sock = m_wsById.value(clientId);
    if (!sock) return false;
    QByteArray body;
    body.append(static_cast<char>((code >> 8) & 0xFF));
    body.append(static_cast<char>(code & 0xFF));
    body.append(reason.toUtf8().left(120));
    sendWsFrame(sock.data(), 0x8, body);
    sock->disconnectFromHost();
    return true;
}

QVariantList PluginHttpServer::clients() const {
    QVariantList out;
    for (auto it = m_wsById.constBegin(); it != m_wsById.constEnd(); ++it) {
        if (!it.value()) continue;
        out.append(QVariantMap{
            {QStringLiteral("clientId"), it.key()},
            {QStringLiteral("remoteAddress"), m_conns.value(it.value().data()).remoteAddress},
        });
    }
    return out;
}
