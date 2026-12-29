// SPDX-License-Identifier: GPL-3.0-only
// LaLlauncher additions on top of Prism Launcher.

#include "lal/Catalog.h"

#include <io/stream_reader.h>
#include <io/stream_writer.h>
#include <tag_compound.h>
#include <tag_list.h>
#include <tag_primitive.h>
#include <tag_string.h>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <algorithm>
#include <sstream>

#include "FileSystem.h"

namespace Lal {

namespace {

constexpr int s_schema = 1;

const QHash<QString, QString>& loaderUids()
{
    static const QHash<QString, QString> s_uids{
        { "fabric", "net.fabricmc.fabric-loader" },
        { "neoforge", "net.neoforged" },
        { "forge", "net.minecraftforge" },
        { "quilt", "org.quiltmc.quilt-loader" },
    };
    return s_uids;
}

Result<Download> parseDownload(const QJsonObject& obj, const QUrl& baseUrl)
{
    Download out;
    out.url = baseUrl.resolved(QUrl(obj["url"].toString()));
    if (obj["url"].toString().isEmpty() || !isAllowedUrl(out.url)) {
        return std::unexpected(QString("download address '%1' is not allowed").arg(obj["url"].toString()));
    }
    for (const auto& [type, length] : { std::pair{ "sha512", 128 }, { "sha256", 64 }, { "sha1", 40 } }) {
        static const QRegularExpression s_hex("^[0-9a-f]+$");
        const auto hash = obj[type].toString().toLower();
        if (hash.isEmpty()) {
            continue;
        }
        if (hash.size() != length || !s_hex.match(hash).hasMatch()) {
            return std::unexpected(QString("'%1' has an invalid %2").arg(out.url.toString(), type));
        }
        out.hashType = type;
        out.hash = hash;
        return out;
    }
    return std::unexpected(QString("'%1' has no checksum").arg(out.url.toString()));
}

QCryptographicHash::Algorithm algorithm(const QString& type)
{
    if (type == "sha512") {
        return QCryptographicHash::Sha512;
    }
    return type == "sha256" ? QCryptographicHash::Sha256 : QCryptographicHash::Sha1;
}

QString hashFile(const QString& path, const QString& type)
{
    QFile file(path);
    QCryptographicHash hash(algorithm(type));
    if (!file.open(QFile::ReadOnly) || !hash.addData(&file)) {
        return {};
    }
    return hash.result().toHex();
}

Result<GameVersion> parseVersion(const QJsonObject& obj, const QUrl& baseUrl)
{
    static const QRegularExpression s_id("^[a-z0-9][a-z0-9._-]{0,63}$");

    GameVersion v;
    v.id = obj["id"].toString();
    if (!s_id.match(v.id).hasMatch()) {
        return std::unexpected(QString("invalid version id '%1'").arg(v.id));
    }
    v.name = obj["name"].toString(v.id);
    v.description = obj["description"].toString();
    v.minecraft = obj["minecraft"].toString();
    if (v.minecraft.isEmpty()) {
        return std::unexpected(QString("version '%1' has no Minecraft version").arg(v.id));
    }
    v.revision = obj["revision"].toInt(1);
    v.memoryMb = obj["memoryMb"].toInt(0);
    v.jvmArgs = obj["jvmArgs"].toString();

    if (const auto loader = obj["loader"].toObject(); !loader.isEmpty()) {
        v.loaderUid = loaderUids().value(loader["type"].toString());
        v.loaderVersion = loader["version"].toString();
        if (v.loaderUid.isEmpty() || v.loaderVersion.isEmpty()) {
            return std::unexpected(QString("version '%1' has an unknown mod loader").arg(v.id));
        }
    }

    if (const auto java = obj["java"].toObject(); !java.isEmpty()) {
        v.java.name = java["name"].toString();
        if (!s_id.match(v.java.name).hasMatch()) {
            return std::unexpected(QString("version '%1' has an invalid Java name").arg(v.id));
        }
        const auto downloads = java["downloads"].toObject();
        for (auto it = downloads.begin(); it != downloads.end(); ++it) {
            auto download = parseDownload(it->toObject(), baseUrl);
            if (!download) {
                return std::unexpected(download.error());
            }
            if (download->hashType != "sha256") {
                return std::unexpected(QString("version '%1' needs a sha256 for each Java download").arg(v.id));
            }
            v.java.downloads[it.key()] = *download;
        }
    }

    for (const auto& value : obj["servers"].toArray()) {
        const auto server = value.toObject();
        const ServerEntry entry{ .name = server["name"].toString("Minecraft Server"), .address = server["address"].toString().trimmed() };
        if (entry.address.isEmpty()) {
            return std::unexpected(QString("version '%1' has a server without an address").arg(v.id));
        }
        v.servers.append(entry);
    }

    QSet<QString> seen;
    for (const auto& value : obj["files"].toArray()) {
        const auto file = value.toObject();
        PackFile entry;
        entry.path = file["path"].toString();
        if (!isSafeRelativePath(entry.path)) {
            return std::unexpected(QString("version '%1' has an unsafe file path '%2'").arg(v.id, entry.path));
        }
        if (seen.contains(entry.path.toLower())) {
            return std::unexpected(QString("version '%1' lists '%2' twice").arg(v.id, entry.path));
        }
        seen.insert(entry.path.toLower());
        auto download = parseDownload(file, baseUrl);
        if (!download) {
            return std::unexpected(download.error());
        }
        entry.download = *download;
        entry.overwrite = file["overwrite"].toBool(true);
        v.files.append(entry);
    }
    return v;
}

}  // namespace

const GameVersion* Catalog::find(const QString& id) const
{
    for (const auto& version : versions) {
        if (version.id == id) {
            return &version;
        }
    }
    return nullptr;
}

bool isAllowedUrl(const QUrl& url)
{
    if (!url.isValid()) {
        return false;
    }
    if (url.scheme() == "https") {
        return !url.host().isEmpty();
    }
    return url.scheme() == "http" && (url.host() == "127.0.0.1" || url.host() == "localhost");
}

bool isSafeRelativePath(const QString& path)
{
    static const QRegularExpression s_forbidden(R"([\\:*?"<>|\x00-\x1f])");
    if (path.isEmpty() || path.startsWith('/') || path.contains(s_forbidden)) {
        return false;
    }
    const auto parts = path.split('/');
    return std::ranges::all_of(parts, [](const QString& part) {
        // Windows drops trailing dots and spaces, which would turn ".. " into ".."
        return !part.isEmpty() && !part.endsWith('.') && !part.endsWith(' ');
    });
}

Result<Catalog> parseCatalog(const QByteArray& data, const QUrl& baseUrl)
{
    QJsonParseError error{};
    const auto doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        return std::unexpected(QString("the version list is not valid JSON: %1").arg(error.errorString()));
    }
    const auto root = doc.object();
    if (root["schema"].toInt() != s_schema) {
        return std::unexpected(QString("the version list needs a newer launcher (schema %1)").arg(root["schema"].toInt()));
    }

    Catalog out;
    out.news = root["news"].toString();
    out.defaultVersion = root["default"].toString();
    for (const auto& value : root["versions"].toArray()) {
        auto version = parseVersion(value.toObject(), baseUrl);
        if (!version) {
            return std::unexpected(version.error());
        }
        if (out.find(version->id) != nullptr) {
            return std::unexpected(QString("version '%1' is listed twice").arg(version->id));
        }
        out.versions.append(*version);
    }
    if (out.versions.isEmpty()) {
        return std::unexpected(QString("the version list is empty"));
    }
    if (out.find(out.defaultVersion) == nullptr) {
        out.defaultVersion = out.versions.first().id;
    }
    return out;
}

InstalledState parseInstalledState(const QByteArray& data)
{
    const auto root = QJsonDocument::fromJson(data).object();
    InstalledState state;
    state.revision = root["revision"].toInt();
    state.memoryMb = root["memoryMb"].toInt();
    state.jvmArgs = root["jvmArgs"].toString();
    const auto files = root["files"].toObject();
    for (auto it = files.begin(); it != files.end(); ++it) {
        if (isSafeRelativePath(it.key())) {
            state.files[it.key()] = it->toString();
        }
    }
    for (const auto& value : root["servers"].toArray()) {
        state.serverAddresses.append(value.toString());
    }
    return state;
}

QByteArray serializeInstalledState(const InstalledState& state)
{
    QJsonObject files;
    for (auto it = state.files.begin(); it != state.files.end(); ++it) {
        files[it.key()] = it.value();
    }
    return QJsonDocument(QJsonObject{ { "revision", state.revision },
                                      { "memoryMb", state.memoryMb },
                                      { "jvmArgs", state.jvmArgs },
                                      { "files", files },
                                      { "servers", QJsonArray::fromStringList(state.serverAddresses) } })
        .toJson();
}

SyncPlan planSync(const GameVersion& version, const InstalledState& previous, const QString& gameDir)
{
    SyncPlan plan;
    QSet<QString> wanted;
    const QDir dir(gameDir);
    for (const auto& file : version.files) {
        wanted.insert(file.path.toLower());
        const auto fullPath = dir.filePath(file.path);
        if (!QFileInfo::exists(fullPath)) {
            plan.toDownload.append(file);
        } else if (file.overwrite && hashFile(fullPath, file.download.hashType) != file.download.hash) {
            plan.toDownload.append(file);
        }
    }
    for (auto it = previous.files.begin(); it != previous.files.end(); ++it) {
        if (!wanted.contains(it.key().toLower()) && QFileInfo::exists(dir.filePath(it.key()))) {
            plan.toDelete.append(it.key());
        }
    }
    plan.toDelete.sort();
    return plan;
}

bool syncServers(const QString& serversDat, const QList<ServerEntry>& servers, const QStringList& previouslyManaged)
{
    try {
        nbt::tag_list old;
        if (QFileInfo::exists(serversDat)) {
            auto data = FS::read(serversDat);
            if (!data) {
                return false;
            }
            std::istringstream in(std::string(data->constData(), data->size()));
            auto root = nbt::io::read_compound(in).second;
            if (root->has_key("servers", nbt::tag_type::List)) {
                old = std::move(root->at("servers").as<nbt::tag_list>());
            }
        }

        auto addressOf = [](nbt::value& entry) {
            auto& tag = entry.as<nbt::tag_compound>();
            return tag.has_key("ip", nbt::tag_type::String) ? QString::fromStdString(static_cast<std::string>(tag["ip"])) : QString();
        };

        nbt::tag_list result;
        QSet<QString> managed(previouslyManaged.begin(), previouslyManaged.end());
        for (const auto& server : servers) {
            managed.insert(server.address);
            nbt::tag_compound tag;
            // keep what the game stored for this server, such as its icon
            for (auto& entry : old) {
                if (addressOf(entry) == server.address) {
                    tag = entry.as<nbt::tag_compound>();
                    break;
                }
            }
            tag.put("name", server.name.toStdString());
            tag.put("ip", server.address.toStdString());
            result.push_back(std::move(tag));
        }
        for (auto& entry : old) {
            if (!managed.contains(addressOf(entry))) {
                result.push_back(std::move(entry.as<nbt::tag_compound>()));
            }
        }

        nbt::tag_compound root;
        root.insert("servers", std::move(result));
        std::ostringstream out;
        nbt::io::write_tag("", root, out);
        const auto bytes = out.str();

        if (!FS::ensureFilePathExists(serversDat)) {
            return false;
        }
        QSaveFile file(serversDat);
        return file.open(QFile::WriteOnly) && file.write(bytes.data(), static_cast<qint64>(bytes.size())) == static_cast<qint64>(bytes.size()) &&
               file.commit();
    } catch (const std::exception& e) {
        qWarning() << "Could not update" << serversDat << e.what();
        return false;
    }
}

std::pair<QString, int> splitAddress(const QString& address)
{
    const auto colon = address.lastIndexOf(':');
    if (colon > 0 && address.count(':') == 1) {
        bool ok = false;
        const int port = address.mid(colon + 1).toInt(&ok);
        if (ok && port > 0 && port < 65536) {
            return { address.left(colon), port };
        }
    }
    return { address, 25565 };
}

}  // namespace Lal
