// SPDX-License-Identifier: GPL-3.0-only
// LaLlauncher additions on top of Prism Launcher.

#include "lal/CatalogService.h"

#include <QFile>

#include "Application.h"
#include "BuildConfig.h"
#include "FileSystem.h"
#include "net/NetJob.h"

namespace Lal {

CatalogService::CatalogService(QObject* parent) : QObject(parent)
{
    loadSaved();
}

QUrl CatalogService::catalogUrl()
{
    const auto override = qEnvironmentVariable("LALLAUNCHER_CATALOG_URL");
    return QUrl(override.isEmpty() ? BuildConfig.LAL_CATALOG_URL : override);
}

QString CatalogService::savedPath()
{
    return FS::PathCombine(APPLICATION->dataRoot(), "catalog.json");
}

void CatalogService::loadSaved()
{
    // The second one is the list from when the program was built
    for (const auto& path : { savedPath(), QString(":/lal/catalog.json") }) {
        QFile file(path);
        if (!file.open(QFile::ReadOnly)) {
            continue;
        }
        if (auto parsed = parseCatalog(file.readAll(), catalogUrl())) {
            m_catalog = *parsed;
            return;
        }
    }
}

void CatalogService::refresh()
{
    if (m_job) {
        return;
    }
    const auto url = catalogUrl();
    if (!isAllowedUrl(url)) {
        emit refreshFailed(tr("This build has no version list address."));
        return;
    }
    auto job = makeShared<NetJob>("Version list", APPLICATION->network());
    job->setAskRetry(false);
    auto [request, data] = Net::Request::makeByteArray(url);
    job->addNetAction(request);
    m_job = job;
    // `data` lives as long as the request, which the captured job keeps alive
    connect(job.get(), &Task::succeeded, this, [this, data] { apply(*data); });
    connect(job.get(), &Task::failed, this, &CatalogService::refreshFailed);
    connect(job.get(), &Task::finished, this, [this] { m_job.reset(); }, Qt::QueuedConnection);
    job->start();
}

void CatalogService::apply(const QByteArray& data)
{
    auto parsed = parseCatalog(data, catalogUrl());
    if (!parsed) {
        emit refreshFailed(parsed.error());
        return;
    }
    m_catalog = *parsed;
    if (auto written = FS::write(savedPath(), data); !written) {
        qWarning() << "Could not save the version list:" << written.error();
    }
    emit changed();
}

}  // namespace Lal
