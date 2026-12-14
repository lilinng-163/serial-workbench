// SPDX-License-Identifier: Apache-2.0

#include "update_service.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <algorithm>
#include <array>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVersionNumber>

namespace sw
{
namespace
{
constexpr qint64 MaximumInstallerBytes = 300LL * 1024 * 1024;
constexpr std::array CheckRetryDelays {5000, 15000, 60000};
const QUrl ReleasesApi("https://api.github.com/repos/lilinng-163/serial-workbench/releases/latest");
const QUrl MirrorManifest("https://162.14.72.194/updates/latest.json");
}

UpdateService::UpdateService(QObject *parent, QNetworkAccessManager *transport)
    : QObject(parent), networkClient(transport ? transport : &network), checkRetryTimer(this), history(bundledHistory())
{
    checkRetryTimer.setObjectName("updateRetryTimer");
    checkRetryTimer.setSingleShot(true);
    connect(&checkRetryTimer, &QTimer::timeout, this, [this]
    {
        if (!checkReply && !installerReply)
        {
            startCheck(true);
        }
    });
}

std::optional<UpdateRelease> UpdateService::parseRelease(const QByteArray &json, const QString &currentVersion)
{
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
    {
        return std::nullopt;
    }

    const auto object = document.object();
    if (object.value("draft").toBool() || object.value("prerelease").toBool())
    {
        return std::nullopt;
    }

    const auto tag = object.value("tag_name").toString();
    const auto version = tag.startsWith('v') ? tag.mid(1) : tag;
    static const QRegularExpression versionPattern(R"(^\d+\.\d+\.\d+$)");
    if (!versionPattern.match(version).hasMatch()
        || QVersionNumber::compare(QVersionNumber::fromString(version), QVersionNumber::fromString(currentVersion)) <= 0)
    {
        return std::nullopt;
    }

    const auto fileName = QString("SerialWorkbench-%1-windows-x64-setup.exe").arg(version);
    for (const auto &value : object.value("assets").toArray())
    {
        const auto asset = value.toObject();
        if (asset.value("name").toString() != fileName || asset.value("state").toString() != "uploaded")
        {
            continue;
        }

        const auto url = QUrl(asset.value("browser_download_url").toString());
        const auto expectedPath = QString("/lilinng-163/serial-workbench/releases/download/%1/%2").arg(tag, fileName);
        const auto digest = asset.value("digest").toString();
        static const QRegularExpression digestPattern(R"(^sha256:([0-9a-fA-F]{64})$)");
        const auto match = digestPattern.match(digest);
        const auto size = asset.value("size").toInteger();
        if (!url.isValid() || url.scheme() != "https" || url.host() != "github.com"
            || url.port(-1) != -1 || !url.userInfo().isEmpty()
            || url.path() != expectedPath || !url.query().isEmpty() || !url.fragment().isEmpty()
            || !match.hasMatch() || size <= 0 || size > MaximumInstallerBytes)
        {
            return std::nullopt;
        }

        return UpdateRelease {version, fileName, url, match.captured(1).toLatin1().toLower(), size,
            object.value("name").toString(), object.value("body").toString().left(128 * 1024),
            object.value("published_at").toString()};
    }
    return std::nullopt;
}

std::optional<UpdateRelease> UpdateService::parseMirrorManifest(const QByteArray &json, const QString &currentVersion)
{
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
    {
        return std::nullopt;
    }

    const auto object = document.object();
    const auto version = object.value("version").toString();
    static const QRegularExpression versionPattern(R"(^\d+\.\d+\.\d+$)");
    if (!versionPattern.match(version).hasMatch()
        || QVersionNumber::compare(QVersionNumber::fromString(version), QVersionNumber::fromString(currentVersion)) <= 0)
    {
        return std::nullopt;
    }

    const auto fileName = QString("SerialWorkbench-%1-windows-x64-setup.exe").arg(version);
    const auto url = QUrl(object.value("url").toString());
    const auto digest = object.value("sha256").toString();
    static const QRegularExpression digestPattern(R"(^[0-9a-fA-F]{64}$)");
    const auto size = object.value("size").toInteger();
    if (object.value("filename").toString() != fileName
        || !url.isValid() || url.scheme() != "https" || url.host() != MirrorManifest.host()
        || url.port(-1) != -1 || !url.userInfo().isEmpty()
        || url.path() != "/updates/" + fileName || !url.query().isEmpty() || !url.fragment().isEmpty()
        || !digestPattern.match(digest).hasMatch() || size <= 0 || size > MaximumInstallerBytes)
    {
        return std::nullopt;
    }

    return UpdateRelease {version, fileName, url, digest.toLatin1().toLower(), size,
        object.value("title").toString(), object.value("notes").toString().left(128 * 1024),
        object.value("published_at").toString()};
}

QList<UpdateRelease> UpdateService::parseHistory(const QByteArray &json)
{
    const auto document = QJsonDocument::fromJson(json);
    QList<UpdateRelease> result;
    if (!document.isArray()) { return result; }
    for (const auto &entry : document.array())
    {
        const auto candidate = parseRelease(QJsonDocument(entry.toObject()).toJson(), "0.0.0");
        if (!candidate) { continue; }
        const bool duplicate = std::any_of(result.cbegin(), result.cend(), [&](const UpdateRelease &item)
        { return item.version == candidate->version; });
        if (!duplicate) { result.append(*candidate); }
    }
    std::sort(result.begin(), result.end(), [](const UpdateRelease &left, const UpdateRelease &right)
    {
        return QVersionNumber::fromString(left.version) > QVersionNumber::fromString(right.version);
    });
    if (result.size() > 3) { result = result.first(3); }
    return result;
}

QList<UpdateRelease> UpdateService::bundledHistory()
{
    QFile file(":/releases/history.json");
    return file.open(QIODevice::ReadOnly) ? parseHistory(file.readAll()) : QList<UpdateRelease>();
}

void UpdateService::checkHistory()
{
    if (historyReply || installerReply) { return; }
    QNetworkRequest request(QUrl("https://api.github.com/repos/lilinng-163/serial-workbench/releases?per_page=30"));
    request.setHeader(QNetworkRequest::UserAgentHeader, "SerialWorkbench-Updater");
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(15000);
    auto reply = networkClient->get(request);
    historyReply = reply;
    connect(reply, &QNetworkReply::readyRead, this, [reply]
    {
        if (reply->bytesAvailable() > 2 * 1024 * 1024) { reply->abort(); }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply]
    {
        historyReply = nullptr;
        QList<UpdateRelease> candidates;
        if (reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && reply->bytesAvailable() <= 2 * 1024 * 1024)
        {
            candidates = parseHistory(reply->readAll());
        }
        reply->deleteLater();
        if (candidates.isEmpty())
        {
            emit historyFailed("无法刷新版本列表，保留已有发布记录。可稍后重试。");
            return;
        }
        history = candidates;
        emit historyChanged();
    });
}

bool UpdateService::downloadRelease(const UpdateRelease &candidate)
{
    if (installerReply || historyReply) { return false; }
    // Only allow entries from a validated release feed, including the bundled copy.
    const auto found = std::find_if(history.cbegin(), history.cend(), [&](const UpdateRelease &item)
    {
        return item.version == candidate.version && item.url == candidate.url
            && item.sha256 == candidate.sha256 && item.size == candidate.size
            && item.fileName == candidate.fileName;
    });
    if (found == history.cend()) { return false; }
    if (!release || release->version != found->version) { downloadedPath.clear(); }
    release = *found;
    download();
    return isDownloading();
}

void UpdateService::check()
{
    if (checkReply || installerReply)
    {
        return;
    }

    checkRetryTimer.stop();
    checkRetryAttempt = 0;
    startCheck(true);
}

void UpdateService::retryCheck()
{
    if (installerReply || checkRetryAttempt >= int(CheckRetryDelays.size()))
    {
        return;
    }

    checkRetryTimer.start(CheckRetryDelays[checkRetryAttempt]);
    ++checkRetryAttempt;
}

void UpdateService::startCheck(bool mirror)
{
    QNetworkRequest request(mirror ? MirrorManifest : ReleasesApi);
    request.setHeader(QNetworkRequest::UserAgentHeader, "SerialWorkbench-Updater");
    request.setRawHeader("Accept", mirror ? "application/json" : "application/vnd.github+json");
    request.setRawHeader("Cache-Control", "no-cache");
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setTransferTimeout(mirror ? 8000 : 15000);
    checkAborted = false;
    auto reply = networkClient->get(request);
    checkReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, mirror]
    {
        checkReply = nullptr;
        reply->deleteLater();
        if (checkAborted)
        {
            checkAborted = false;
            return;
        }

        std::optional<UpdateRelease> candidate;
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() == QNetworkReply::NoError && status == 200
            && reply->bytesAvailable() <= 1024 * 1024)
        {
            const auto data = reply->readAll();
            // A valid feed at the current version is a successful check, too.
            candidate = mirror ? parseMirrorManifest(data, "0.0.0") : parseRelease(data, "0.0.0");
        }

        if (candidate)
        {
            checkRetryAttempt = 0;
            if (QVersionNumber::fromString(candidate->version)
                > QVersionNumber::fromString(QCoreApplication::applicationVersion()))
            {
                if (!release || release->version != candidate->version) { downloadedPath.clear(); }
                release = candidate;
                emit updateAvailable(release->version);
            }
        }
        else if (mirror)
        {
            startCheck(false);
        }
        else
        {
            // Startup can race network availability. Recover in this process,
            // rather than waiting for the next six-hour check or an app restart.
            retryCheck();
        }
    });
}

void UpdateService::download()
{
    if (!release || installerReply)
    {
        return;
    }
    checkRetryTimer.stop();
    if (checkReply)
    {
        checkAborted = true;
        checkReply->abort();
    }

    const auto directory = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
        + "/SerialWorkbenchUpdates";
    if (!QDir().mkpath(directory))
    {
        emit downloadFailed("无法创建更新下载目录");
        return;
    }

    installerFile = std::make_unique<QSaveFile>(directory + "/" + release->fileName);
    if (!installerFile->open(QIODevice::WriteOnly))
    {
        installerFile.reset();
        emit downloadFailed("无法写入更新安装包");
        return;
    }

    receivedBytes = 0;
    downloadedPath.clear();
    installerHash.reset();
    QNetworkRequest request(release->url);
    request.setHeader(QNetworkRequest::UserAgentHeader, "SerialWorkbench-Updater");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(60000);
    auto reply = networkClient->get(request);
    installerReply = reply;

    connect(reply, &QNetworkReply::readyRead, this, [this, reply] { receiveChunk(reply); });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64, qint64)
    {
        if (release)
        {
            emit downloadProgress(receivedBytes, release->size);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] { finishDownload(reply); });
}

void UpdateService::cancelDownload()
{
    if (installerReply) { installerReply->abort(); }
}

void UpdateService::receiveChunk(QNetworkReply *reply)
{
    if (!installerFile || !release)
    {
        return;
    }

    const auto chunk = reply->readAll();
    if (chunk.size() > release->size - receivedBytes
        || installerFile->write(chunk) != chunk.size())
    {
        reply->abort();
        return;
    }

    installerHash.addData(chunk);
    receivedBytes += chunk.size();
    emit downloadProgress(receivedBytes, release->size);
}

void UpdateService::finishDownload(QNetworkReply *reply)
{
    installerReply = nullptr;
    receiveChunk(reply);
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool valid = release && installerFile
        && reply->error() == QNetworkReply::NoError && status == 200
        && receivedBytes == release->size && installerHash.result().toHex() == release->sha256;
    reply->deleteLater();

    if (!valid)
    {
        installerFile.reset();
        emit downloadFailed("下载失败或安装包校验未通过，请重试");
        return;
    }

    const auto path = installerFile->fileName();
    if (!installerFile->commit())
    {
        installerFile.reset();
        emit downloadFailed("无法保存更新安装包");
        return;
    }
    installerFile.reset();
    downloadedPath = path;
    emit downloadReady(path);
}
}
