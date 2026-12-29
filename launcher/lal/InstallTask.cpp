// SPDX-License-Identifier: GPL-3.0-only
// LaLlauncher additions on top of Prism Launcher.

#include "lal/InstallTask.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "Application.h"
#include "FileSystem.h"
#include "InstanceList.h"
#include "SysInfo.h"
#include "java/JavaUtils.h"
#include "java/download/ArchiveDownloadTask.h"
#include "java/download/SymlinkTask.h"
#include "minecraft/Component.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "net/ChecksumValidator.h"
#include "net/NetJob.h"
#include "settings/INISettingsObject.h"

namespace Lal {

namespace {

constexpr auto s_stateFile = "lallauncher.json";
constexpr auto s_javaMarker = ".lallauncher-sha256";

QString stateFileOf(const MinecraftInstance* instance)
{
    return FS::PathCombine(instance->instanceRoot(), s_stateFile);
}

QByteArray readAll(const QString& path)
{
    QFile file(path);
    return file.open(QFile::ReadOnly) ? file.readAll() : QByteArray();
}

QCryptographicHash::Algorithm algorithmOf(const QString& type)
{
    if (type == "sha512") {
        return QCryptographicHash::Sha512;
    }
    return type == "sha256" ? QCryptographicHash::Sha256 : QCryptographicHash::Sha1;
}

/// The version that is asked for. PackProfile::getComponentVersion() stays empty until the metadata is loaded.
QString requestedVersion(PackProfile* profile, const QString& uid)
{
    const auto component = profile->getComponent(uid);
    return component ? component->m_version : QString();
}

}  // namespace

MinecraftInstance* findInstance(const QString& versionId)
{
    auto* instances = APPLICATION->instances();
    for (int i = 0; i < instances->count(); i++) {
        auto* instance = instances->at(i);
        if (instance->isManagedPack() && instance->getManagedPackType() == PackType && instance->getManagedPackID() == versionId) {
            return instance;
        }
    }
    return nullptr;
}

int installedRevision(const QString& versionId)
{
    const auto* instance = findInstance(versionId);
    return instance == nullptr ? 0 : parseInstalledState(readAll(stateFileOf(instance))).revision;
}

CreateTask::CreateTask(GameVersion version) : m_version(std::move(version))
{
    setName(m_version.name);
    setIcon("default");
}

void CreateTask::executeTask()
{
    setStatus(tr("Setting up %1").arg(m_version.name));

    MinecraftInstance instance(m_globalSettings, std::make_unique<INISettingsObject>(FS::PathCombine(m_stagingPath, "instance.cfg")),
                               m_stagingPath);
    {
        const SettingsObject::Lock lock(instance.settings());
        auto* components = instance.getPackProfile();
        components->buildingFromScratch();
        components->setComponentVersion("net.minecraft", m_version.minecraft, true);
        if (!m_version.loaderUid.isEmpty()) {
            components->setComponentVersion(m_version.loaderUid, m_version.loaderVersion);
        }
        instance.setName(name());
        instance.setIconKey(m_instIcon);
        instance.setManagedPack(PackType, m_version.id, m_version.name, QString::number(m_version.revision), m_version.name);
        components->saveNow();
    }
    emitSucceeded();
}

QString InstallTask::statePath() const
{
    return stateFileOf(m_instance);
}

QString InstallTask::javaDir() const
{
    return FS::PathCombine(APPLICATION->javaPath(), "lal-" + m_version.java.name);
}

bool InstallTask::abort()
{
    if (m_current && m_current->isRunning()) {
        return m_current->abort();
    }
    return false;
}

void InstallTask::runStep(const QString& status, Task::Ptr task, Step next)
{
    m_current = std::move(task);
    connect(m_current.get(), &Task::succeeded, this, next);
    connect(m_current.get(), &Task::failed, this, &InstallTask::emitFailed);
    connect(m_current.get(), &Task::aborted, this, &InstallTask::emitAborted);
    // Only the progress: the text of the inner tasks is meant for developers
    connect(m_current.get(), &Task::progress, this, &InstallTask::setProgress);
    setStatus(status);
    m_current->start();
}

void InstallTask::executeTask()
{
    m_instance = findInstance(m_version.id);
    if (m_instance != nullptr) {
        updateComponents();
        return;
    }
    runStep(tr("Setting up %1...").arg(m_version.name), Task::Ptr(APPLICATION->instances()->wrapInstanceTask(new CreateTask(m_version))), &InstallTask::updateComponents);
}

void InstallTask::updateComponents()
{
    m_instance = findInstance(m_version.id);
    if (m_instance == nullptr) {
        emitFailed(tr("The version was set up but could not be found afterwards."));
        return;
    }
    if (m_instance->isRunning()) {
        emitFailed(tr("Close the game before updating it."));
        return;
    }
    m_state = parseInstalledState(readAll(statePath()));

    auto* profile = m_instance->getPackProfile();
    if (auto loaded = profile->reload(Net::Mode::Offline); !loaded) {
        emitFailed(loaded.error());
        return;
    }
    bool changed = false;
    if (requestedVersion(profile, "net.minecraft") != m_version.minecraft) {
        profile->setComponentVersion("net.minecraft", m_version.minecraft, true);
        changed = true;
    }
    for (const auto* uid : { "net.fabricmc.fabric-loader", "net.neoforged", "net.minecraftforge", "org.quiltmc.quilt-loader" }) {
        const auto current = requestedVersion(profile, uid);
        if (uid == m_version.loaderUid) {
            if (current != m_version.loaderVersion) {
                profile->setComponentVersion(uid, m_version.loaderVersion);
                changed = true;
            }
        } else if (!current.isEmpty()) {
            profile->remove(uid);
            changed = true;
        }
    }
    if (changed) {
        profile->saveNow();
    }
    installJava();
}

void InstallTask::installJava()
{
    const auto download = m_version.java.downloads.constFind(SysInfo::getSupportedJavaArchitecture());
    if (download == m_version.java.downloads.constEnd()) {
        // No JDK listed for this computer: Prism picks and downloads a matching one at launch.
        syncFiles();
        return;
    }
    const auto java = FS::PathCombine(javaDir(), "bin", JavaUtils::javaExecutable);
    if (QFileInfo::exists(java) && readAll(FS::PathCombine(javaDir(), s_javaMarker)) == download->hash.toUtf8()) {
        finishJava();
        return;
    }
    FS::deletePath(javaDir());
    runStep(tr("Downloading Java..."), makeShared<Java::ArchiveDownloadTask>(download->url, javaDir(), download->hashType, download->hash), &InstallTask::finishJava);
}

void InstallTask::finishJava()
{
#if defined(Q_OS_MACOS)
    if (!QFileInfo::exists(FS::PathCombine(javaDir(), "bin", JavaUtils::javaExecutable))) {
        runStep(tr("Installing Java..."), makeShared<Java::SymlinkTask>(javaDir()), &InstallTask::finishJava);
        return;
    }
#endif
    const auto java = FS::PathCombine(javaDir(), "bin", JavaUtils::javaExecutable);
    if (!QFileInfo::exists(java)) {
        FS::deletePath(javaDir());
        emitFailed(tr("Java was downloaded but does not contain %1.").arg(JavaUtils::javaExecutable));
        return;
    }
    const auto hash = m_version.java.downloads[SysInfo::getSupportedJavaArchitecture()].hash;
    if (auto written = FS::write(FS::PathCombine(javaDir(), s_javaMarker), hash.toUtf8()); !written) {
        emitFailed(written.error());
        return;
    }
    auto* settings = m_instance->settings();
    settings->set("OverrideJavaLocation", true);
    settings->set("JavaPath", QFileInfo(java).absoluteFilePath());
    settings->set("AutomaticJava", false);
    syncFiles();
}

void InstallTask::syncFiles()
{
    const auto gameDir = m_instance->gameRoot();
    m_plan = planSync(m_version, m_state, gameDir);
    if (m_plan.toDownload.isEmpty()) {
        finish();
        return;
    }
    auto job = makeShared<NetJob>(tr("Mods and settings"), APPLICATION->network());
    for (const auto& file : m_plan.toDownload) {
        const auto path = FS::PathCombine(gameDir, file.path);
        if (!FS::ensureFilePathExists(path)) {
            emitFailed(tr("Could not create the folder for %1.").arg(file.path));
            return;
        }
        auto request = Net::Request::makeFile(file.download.url, path);
        request->addValidator(new Net::ChecksumValidator(algorithmOf(file.download.hashType), file.download.hash));
        job->addNetAction(request);
    }
    runStep(tr("Downloading mods and settings..."), job, &InstallTask::finish);
}

void InstallTask::finish()
{
    const QDir gameDir(m_instance->gameRoot());
    for (const auto& path : m_plan.toDelete) {
        if (!QFile::remove(gameDir.filePath(path))) {
            emitFailed(tr("Could not remove the old file %1.").arg(path));
            return;
        }
    }

    if (!syncServers(gameDir.filePath("servers.dat"), m_version.servers, m_state.serverAddresses)) {
        logWarning(tr("The server list could not be updated."));
    }

    auto* settings = m_instance->settings();
    // Only touch these when the catalog changed, so a friend's own choice survives
    if (m_version.memoryMb > 0 && m_version.memoryMb != m_state.memoryMb) {
        settings->set("OverrideMemory", true);
        settings->set("MaxMemAlloc", m_version.memoryMb);
    }
    if (m_version.jvmArgs != m_state.jvmArgs) {
        settings->set("OverrideJavaArgs", !m_version.jvmArgs.isEmpty());
        settings->set("JvmArgs", m_version.jvmArgs);
    }
    m_instance->setName(m_version.name);
    settings->set("ManagedPackName", m_version.name);
    settings->set("ManagedPackVersionID", QString::number(m_version.revision));

    InstalledState state;
    state.revision = m_version.revision;
    state.memoryMb = m_version.memoryMb;
    state.jvmArgs = m_version.jvmArgs;
    for (const auto& file : m_version.files) {
        state.files[file.path] = file.download.hash;
    }
    for (const auto& server : m_version.servers) {
        state.serverAddresses.append(server.address);
    }
    if (auto written = FS::write(statePath(), serializeInstalledState(state)); !written) {
        emitFailed(written.error());
        return;
    }
    emitSucceeded();
}

}  // namespace Lal
