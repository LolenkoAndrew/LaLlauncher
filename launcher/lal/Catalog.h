// SPDX-License-Identifier: GPL-3.0-only
// LaLlauncher additions on top of Prism Launcher.

#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QUrl>

#include "Result.h"

namespace Lal {

struct ServerEntry {
    QString name;
    QString address;
    bool operator==(const ServerEntry&) const = default;
};

struct Download {
    QUrl url;
    QString hashType;  // sha1, sha256 or sha512
    QString hash;
};

struct PackFile {
    QString path;  // relative to the game folder, always with '/'
    Download download;
    bool overwrite = true;  // false: only write when the file does not exist (default configs)
};

struct JavaSpec {
    QString name;                       // folder name of the JDK, e.g. "temurin-25.0.1"
    QMap<QString, Download> downloads;  // platform ("windows-x64", "mac-os-arm64", ...) -> archive
};

struct GameVersion {
    QString id;
    QString name;
    QString description;
    QString minecraft;
    QString loaderUid;
    QString loaderVersion;
    int revision = 1;
    int memoryMb = 0;
    QString jvmArgs;
    JavaSpec java;
    QList<ServerEntry> servers;
    QList<PackFile> files;
};

struct Catalog {
    QString news;
    QString defaultVersion;
    QList<GameVersion> versions;

    const GameVersion* find(const QString& id) const;
};

/// Parses a catalog. Relative URLs are resolved against @p baseUrl.
Result<Catalog> parseCatalog(const QByteArray& data, const QUrl& baseUrl);

/// Only https is accepted, plus plain http on this computer for testing.
bool isAllowedUrl(const QUrl& url);

/// True when @p path stays inside the folder it is relative to, on every platform.
bool isSafeRelativePath(const QString& path);

/// What the launcher installed last time, stored next to the instance.
struct InstalledState {
    int revision = 0;
    QHash<QString, QString> files;  // path -> hash
    QStringList serverAddresses;
    int memoryMb = 0;
    QString jvmArgs;
};

InstalledState parseInstalledState(const QByteArray& data);
QByteArray serializeInstalledState(const InstalledState& state);

struct SyncPlan {
    QList<PackFile> toDownload;
    QStringList toDelete;
};

/// Compares the files of @p version with what is in @p gameDir.
SyncPlan planSync(const GameVersion& version, const InstalledState& previous, const QString& gameDir);

/// Puts the managed servers first in servers.dat, drops managed ones that left the list and keeps
/// every server that the player added.
bool syncServers(const QString& serversDat, const QList<ServerEntry>& servers, const QStringList& previouslyManaged);

/// Splits "host:port". The port defaults to 25565.
std::pair<QString, int> splitAddress(const QString& address);

}  // namespace Lal
