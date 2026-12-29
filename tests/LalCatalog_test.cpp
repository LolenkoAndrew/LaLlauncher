// SPDX-License-Identifier: GPL-3.0-only
#include <QTemporaryDir>
#include <QTest>

#include <io/stream_reader.h>
#include <tag_compound.h>
#include <tag_list.h>
#include <tag_string.h>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <sstream>

#include "FileSystem.h"
#include "lal/Catalog.h"

using namespace Lal;

class LalCatalogTest : public QObject {
    Q_OBJECT

    const QUrl m_base{ "https://example.com/lal/catalog.json" };

    static QString sha256(const QByteArray& data) { return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex(); }

    static QJsonObject version(QJsonObject extra = {})
    {
        QJsonObject v{ { "id", "test" }, { "minecraft", "26.1" } };
        for (auto it = extra.begin(); it != extra.end(); ++it) {
            v[it.key()] = it.value();
        }
        return v;
    }

    Result<Catalog> parse(const QJsonArray& versions, int schema = 1) const
    {
        return parseCatalog(QJsonDocument(QJsonObject{ { "schema", schema }, { "versions", versions } }).toJson(), m_base);
    }

    static QStringList readServers(const QString& path)
    {
        const auto data = FS::read(path).value();
        std::istringstream in(std::string(data.constData(), data.size()));
        auto root = nbt::io::read_compound(in).second;
        QStringList out;
        for (auto& entry : root->at("servers").as<nbt::tag_list>()) {
            auto& tag = entry.as<nbt::tag_compound>();
            out << QString::fromStdString(static_cast<std::string>(tag["name"])) + "=" +
                       QString::fromStdString(static_cast<std::string>(tag["ip"]));
        }
        return out;
    }

   private slots:
    void parsesFullVersion()
    {
        const QString hash(64, 'a');
        const auto result = parse({ version({
            { "revision", 3 },
            { "loader", QJsonObject{ { "type", "fabric" }, { "version", "0.18.0" } } },
            { "java", QJsonObject{ { "name", "temurin-25" },
                                   { "downloads", QJsonObject{ { "linux-x64", QJsonObject{ { "url", "jdk.tar.gz" }, { "sha256", hash } } } } } } },
            { "servers", QJsonArray{ QJsonObject{ { "name", "A" }, { "address", "a.example" } } } },
            { "files", QJsonArray{ QJsonObject{ { "path", "mods/x.jar" }, { "url", "files/x.jar" }, { "sha256", hash } } } },
        }) });
        QVERIFY2(result.has_value(), result ? "" : qPrintable(result.error()));
        const auto& v = result->versions.first();
        QCOMPARE(v.revision, 3);
        QCOMPARE(v.loaderUid, "net.fabricmc.fabric-loader");
        QCOMPARE(v.java.downloads["linux-x64"].url, QUrl("https://example.com/lal/jdk.tar.gz"));
        QCOMPARE(v.files.first().download.url, QUrl("https://example.com/lal/files/x.jar"));
        QCOMPARE(v.servers.first().address, "a.example");
        QCOMPARE(result->defaultVersion, "test");
    }

    void rejectsBadCatalogs_data()
    {
        QTest::addColumn<QJsonObject>("extra");
        const QString hash(64, 'a');
        auto file = [&](const QString& path, const QString& url, const QString& sha) {
            return QJsonObject{ { "files", QJsonArray{ QJsonObject{ { "path", path }, { "url", url }, { "sha256", sha } } } } };
        };
        QTest::newRow("parent path") << file("../evil", "x", hash);
        QTest::newRow("absolute path") << file("/etc/evil", "x", hash);
        QTest::newRow("windows drive") << file("C:/evil", "x", hash);
        QTest::newRow("backslash") << file("..\\evil", "x", hash);
        QTest::newRow("trailing space") << file("mods/.. /evil", "x", hash);
        QTest::newRow("plain http") << file("mods/a.jar", "http://example.com/a.jar", hash);
        QTest::newRow("no checksum") << file("mods/a.jar", "a.jar", "");
        QTest::newRow("short checksum") << file("mods/a.jar", "a.jar", "abc");
        QTest::newRow("unknown loader") << QJsonObject{ { "loader", QJsonObject{ { "type", "nope" }, { "version", "1" } } } };
        QTest::newRow("bad id") << QJsonObject{ { "id", "../x" } };
        QTest::newRow("no minecraft") << QJsonObject{ { "minecraft", "" } };
        QTest::newRow("empty address") << QJsonObject{ { "servers", QJsonArray{ QJsonObject{ { "name", "A" } } } } };
        QTest::newRow("java name") << QJsonObject{ { "java", QJsonObject{ { "name", "../../x" } } } };
    }
    void rejectsBadCatalogs()
    {
        QFETCH(QJsonObject, extra);
        QVERIFY(!parse({ version(extra) }).has_value());
    }

    void rejectsOtherSchemaAndDuplicates()
    {
        QVERIFY(!parse({ version() }, 2).has_value());
        QVERIFY(!parse({ version(), version() }).has_value());
        QVERIFY(!parse({}).has_value());
        QVERIFY(!parseCatalog("nope", m_base).has_value());
    }

    void plansSync()
    {
        QTemporaryDir dir;
        auto put = [&](const QString& path, const QByteArray& data) {
            QVERIFY(FS::ensureFilePathExists(dir.filePath(path)));
            QVERIFY(FS::write(dir.filePath(path), data).has_value());
        };
        put("mods/same.jar", "same");
        put("mods/changed.jar", "old");
        put("mods/removed.jar", "gone");
        put("mods/friends-own.jar", "mine");
        put("options.txt", "edited by friend");

        GameVersion v;
        auto add = [&](const QString& path, const QByteArray& data, bool overwrite = true) {
            v.files.append({ path, { QUrl("https://example.com/f"), "sha256", sha256(data) }, overwrite });
        };
        add("mods/same.jar", "same");
        add("mods/changed.jar", "new");
        add("mods/new.jar", "new");
        add("options.txt", "default", false);

        InstalledState state;
        for (const auto* path : { "mods/same.jar", "mods/changed.jar", "mods/removed.jar", "mods/missing.jar", "options.txt" }) {
            state.files[path] = "x";
        }
        const auto plan = planSync(v, parseInstalledState(serializeInstalledState(state)), dir.path());
        QStringList downloads;
        for (const auto& file : plan.toDownload) {
            downloads << file.path;
        }
        QCOMPARE(downloads, QStringList({ "mods/changed.jar", "mods/new.jar" }));
        QCOMPARE(plan.toDelete, QStringList({ "mods/removed.jar" }));
    }

    void stateIgnoresUnsafePaths()
    {
        QVERIFY(parseInstalledState(R"({"files":{"../../x":"a"}})").files.isEmpty());
    }

    void mergesServers()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("minecraft/servers.dat");
        QVERIFY(syncServers(path, { { "One", "1.example" }, { "Friend's", "f.example" } }, {}));
        QCOMPARE(readServers(path), QStringList({ "One=1.example", "Friend's=f.example" }));

        // "f.example" was never managed according to the state, so it counts as the player's own
        QVERIFY(syncServers(path, { { "Two", "2.example" }, { "One renamed", "1.example" } }, { "1.example" }));
        QCOMPARE(readServers(path), QStringList({ "Two=2.example", "One renamed=1.example", "Friend's=f.example" }));

        QVERIFY(syncServers(path, {}, { "1.example", "2.example" }));
        QCOMPARE(readServers(path), QStringList({ "Friend's=f.example" }));
    }

    void keepsBrokenServerFile()
    {
        QTemporaryDir dir;
        QVERIFY(FS::write(dir.filePath("servers.dat"), "broken").has_value());
        QVERIFY(!syncServers(dir.filePath("servers.dat"), { { "A", "a" } }, {}));
        QCOMPARE(FS::read(dir.filePath("servers.dat")).value(), QByteArray("broken"));
    }

    void splitsAddresses()
    {
        QCOMPARE(splitAddress("a.example"), std::pair(QString("a.example"), 25565));
        QCOMPARE(splitAddress("1.2.3.4:25570"), std::pair(QString("1.2.3.4"), 25570));
        QCOMPARE(splitAddress("a.example:99999"), std::pair(QString("a.example:99999"), 25565));
    }
};

QTEST_GUILESS_MAIN(LalCatalogTest)
#include "LalCatalog_test.moc"
