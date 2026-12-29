// SPDX-License-Identifier: GPL-3.0-only
// LaLlauncher additions on top of Prism Launcher.

#pragma once

#include "InstanceTask.h"
#include "lal/Catalog.h"
#include "tasks/Task.h"

class MinecraftInstance;

namespace Lal {

/// Value of ManagedPackType that marks the instances this launcher looks after.
inline constexpr auto PackType = "lallauncher";

/// The instance that belongs to a catalog version, or nullptr when it is not installed.
MinecraftInstance* findInstance(const QString& versionId);

/// The revision that was installed last, or 0.
int installedRevision(const QString& versionId);

/// Creates the empty instance with the right Minecraft and mod loader versions.
class CreateTask : public InstanceTask {
    Q_OBJECT
   public:
    explicit CreateTask(GameVersion version);

   protected:
    void executeTask() override;

   private:
    GameVersion m_version;
};

/// Brings one version up to date: instance, Java, mods and config files, server list.
class InstallTask : public Task {
    Q_OBJECT
   public:
    explicit InstallTask(GameVersion version) : m_version(std::move(version)) {}

    bool canAbort() const override { return true; }
    bool abort() override;

   protected:
    void executeTask() override;

   private:
    using Step = void (InstallTask::*)();

    void updateComponents();
    void installJava();
    void finishJava();
    void syncFiles();
    void finish();

    /// Shows @p status, runs @p task and calls @p next when it succeeds.
    void runStep(const QString& status, Task::Ptr task, Step next);

    QString javaDir() const;
    QString statePath() const;

    GameVersion m_version;
    MinecraftInstance* m_instance = nullptr;
    InstalledState m_state;
    SyncPlan m_plan;
    Task::Ptr m_current;
};

}  // namespace Lal
