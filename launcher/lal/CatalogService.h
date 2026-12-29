// SPDX-License-Identifier: GPL-3.0-only
// LaLlauncher additions on top of Prism Launcher.

#pragma once

#include <QObject>

#include "lal/Catalog.h"
#include "tasks/Task.h"

namespace Lal {

/// Loads the version list: first the copy saved on disk or built into the program, then the current
/// one from the web.
class CatalogService : public QObject {
    Q_OBJECT
   public:
    explicit CatalogService(QObject* parent = nullptr);

    void refresh();
    const Catalog& catalog() const { return m_catalog; }
    bool isRefreshing() const { return m_job != nullptr; }

    /// Address of the version list. LALLAUNCHER_CATALOG_URL replaces it for testing.
    static QUrl catalogUrl();

   signals:
    void changed();
    /// The current list could not be loaded. The saved one stays in use.
    void refreshFailed(const QString& reason);

   private:
    void loadSaved();
    void apply(const QByteArray& data);
    static QString savedPath();

    Catalog m_catalog;
    Task::Ptr m_job;
};

}  // namespace Lal
