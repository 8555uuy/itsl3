#pragma once
#include <QNetworkReply>
#include <QString>
#include <cerrno>
#include <cstring>

/// 下载失败原因诊断：区分网络错误、磁盘写入错误、目标文件被占用、校验失败，
/// 生成用户可读、可行动的提示文案。写入类错误通过 errno 细分
/// （磁盘空间不足 / 无写入权限 / 文件被占用）。
namespace DownloadDiagnosis {

enum class Kind { Network, DiskWrite, FileLocked, Checksum, Unknown };

inline QString osErrorString() {
    return QString::fromLocal8Bit(strerror(errno));
}

inline Kind classifyOsWriteError() {
    if (errno == ENOSPC) return Kind::DiskWrite;
    if (errno == EACCES || errno == EPERM || errno == EBUSY || errno == EEXIST) return Kind::FileLocked;
    return Kind::DiskWrite;
}

inline QString describeNetwork(QNetworkReply::NetworkError code, const QString& detail = {}) {
    QString reason;
    switch (code) {
        case QNetworkReply::NoError:
            reason.clear();
            return reason;
        case QNetworkReply::HostNotFoundError:
            reason = "DNS 解析失败（找不到下载服务器）";
            break;
        case QNetworkReply::TimeoutError:
        case QNetworkReply::OperationCanceledError:
            reason = "连接超时";
            break;
        case QNetworkReply::ConnectionRefusedError:
        case QNetworkReply::RemoteHostClosedError:
            reason = "连接被服务器中断";
            break;
        case QNetworkReply::SslHandshakeFailedError:
            reason = "HTTPS 证书校验失败";
            break;
        case QNetworkReply::ContentNotFoundError:
            reason = "下载源上不存在该文件（404）";
            break;
        case QNetworkReply::ContentAccessDenied:
        case QNetworkReply::ContentOperationNotPermittedError:
        case QNetworkReply::AuthenticationRequiredError:
            reason = "下载源拒绝访问";
            break;
        case QNetworkReply::ProxyConnectionRefusedError:
        case QNetworkReply::ProxyConnectionClosedError:
        case QNetworkReply::ProxyNotFoundError:
        case QNetworkReply::ProxyTimeoutError:
        case QNetworkReply::ProxyAuthenticationRequiredError:
            reason = "代理服务器连接失败";
            break;
        default:
            reason = "网络连接错误";
            break;
    }
    if (!detail.isEmpty()) reason += "（" + detail + "）";
    return reason;
}

/// 把"目标文件被占用"翻译成可行动的提示；errno 需要刚发生错误后立刻读取。
inline QString describeWrite(const QString& path) {
    switch (classifyOsWriteError()) {
        case Kind::DiskWrite:
            if (errno == ENOSPC) return "磁盘写入失败：" + path + "（磁盘空间不足，请清理磁盘或更换数据目录后重试）";
            return "磁盘写入失败：" + path + "（" + osErrorString() + "）";
        case Kind::FileLocked:
            return "无法替换 " + path + "：文件正被其他程序占用（可能是杀毒软件、资源管理器或游戏进程）。请关闭占用该文件的程序后重试";
        default:
            return "磁盘写入失败：" + path + "（" + osErrorString() + "）";
    }
}

inline QString describeChecksum(const QString& path) {
    return "SHA-1 校验失败（文件下载损坏）：" + path;
}

} // namespace DownloadDiagnosis
