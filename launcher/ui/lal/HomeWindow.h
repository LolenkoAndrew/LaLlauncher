// SPDX-License-Identifier: GPL-3.0-only
// LaLlauncher additions on top of Prism Launcher.

#pragma once

#include <QWidget>

#include "lal/CatalogService.h"
#include "minecraft/launch/MinecraftTarget.h"

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QVBoxLayout;

namespace Lal {

/// The simple start screen: pick a version, pick a server, play.
class HomeWindow : public QWidget {
    Q_OBJECT
   public:
    explicit HomeWindow(QWidget* parent = nullptr);

   signals:
    void isClosing();

   protected:
    void closeEvent(QCloseEvent* event) override;

   private:
    void buildUi();
    void showCatalog();
    void showVersion();
    void showAccount();
    void updateButtons();
    void openAccountMenu();
    bool signIn();

    /// Updates the selected version, then starts it. Joins @p address when it is not empty.
    void play(const QString& address = {});
    void launch(const QString& versionId, const QString& address);
    void setBusy(bool busy, const QString& status = {});

    const GameVersion* selected() const;

    CatalogService m_catalog;
    Task::Ptr m_task;

    QPushButton* m_account = nullptr;
    QLabel* m_news = nullptr;
    QComboBox* m_versions = nullptr;
    QLabel* m_description = nullptr;
    QLabel* m_details = nullptr;
    QVBoxLayout* m_servers = nullptr;
    QPushButton* m_play = nullptr;
    QProgressBar* m_progress = nullptr;
    QLabel* m_status = nullptr;
};

}  // namespace Lal
