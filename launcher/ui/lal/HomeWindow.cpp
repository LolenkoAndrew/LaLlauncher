// SPDX-License-Identifier: GPL-3.0-only
// LaLlauncher additions on top of Prism Launcher.

#include "ui/lal/HomeWindow.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include "Application.h"
#include "BuildConfig.h"
#include "DesktopServices.h"
#include "lal/InstallTask.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/auth/AccountList.h"
#include "ui/dialogs/MSALoginDialog.h"
#include "ui/pages/instance/ServerPingTask.h"

namespace Lal {

namespace {
constexpr auto s_selectedSetting = "LalSelectedVersion";

QLabel* makeLabel(const QString& name, QWidget* parent)
{
    auto* label = new QLabel(parent);
    label->setObjectName(name);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    return label;
}
}  // namespace

HomeWindow::HomeWindow(QWidget* parent) : QWidget(parent), m_catalog(this)
{
    setObjectName("lalHome");
    setAttribute(Qt::WA_StyledBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(BuildConfig.LAUNCHER_DISPLAYNAME);
    setWindowIcon(APPLICATION->logo());
    resize(760, 560);
    setMinimumSize(620, 500);

    APPLICATION->settings()->getOrRegisterSetting(s_selectedSetting, QString());

    buildUi();
    showCatalog();
    showAccount();

    connect(&m_catalog, &CatalogService::changed, this, &HomeWindow::showCatalog);
    connect(&m_catalog, &CatalogService::refreshFailed, this, [this](const QString& reason) {
        qWarning() << "Could not refresh the version list:" << reason;
        if (!m_task) {
            m_status->setText(m_catalog.catalog().versions.isEmpty() ? tr("Could not load the version list. Check your internet connection.")
                                                                     : tr("You seem to be offline. Showing the last known versions."));
        }
    });
    auto* accounts = APPLICATION->accounts();
    connect(accounts, &AccountList::defaultAccountChanged, this, &HomeWindow::showAccount);
    connect(accounts, &AccountList::listChanged, this, &HomeWindow::showAccount);
    connect(accounts, &AccountList::listActivityChanged, this, &HomeWindow::showAccount);

    m_catalog.refresh();
}

void HomeWindow::buildUi()
{
    QFile style(":/lal/home.qss");
    if (style.open(QFile::ReadOnly)) {
        setStyleSheet(QString::fromUtf8(style.readAll()));
    }

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(32, 24, 32, 20);
    root->setSpacing(16);

    auto* top = new QHBoxLayout;
    auto* mascot = new QLabel(this);
    mascot->setPixmap(QIcon(":/lal/mascot.svg").pixmap(56, 56));
    mascot->setFixedSize(56, 56);
    auto* title = makeLabel("title", this);
    title->setText(BuildConfig.LAUNCHER_DISPLAYNAME);
    m_account = new QPushButton(this);
    m_account->setObjectName("account");
    m_account->setIconSize({ 24, 24 });
    top->addWidget(mascot);
    top->addWidget(title, 1);
    top->addWidget(m_account);
    root->addLayout(top);

    m_news = makeLabel("news", this);
    root->addWidget(m_news);

    auto* card = new QWidget(this);
    card->setObjectName("card");
    card->setAttribute(Qt::WA_StyledBackground);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(24, 20, 24, 20);
    cardLayout->setSpacing(10);
    m_versions = new QComboBox(card);
    m_versions->setObjectName("versions");
    m_versions->setAccessibleName(tr("Version"));
    // the default delegate ignores the item padding of the stylesheet
    m_versions->setItemDelegate(new QStyledItemDelegate(m_versions));
    m_description = makeLabel("description", card);
    m_details = makeLabel("details", card);
    m_servers = new QVBoxLayout;
    m_servers->setSpacing(6);
    cardLayout->addWidget(m_versions);
    cardLayout->addWidget(m_description);
    cardLayout->addWidget(m_details);
    cardLayout->addSpacing(6);
    cardLayout->addLayout(m_servers);
    cardLayout->addStretch();
    root->addWidget(card, 1);

    m_progress = new QProgressBar(this);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(10);
    auto keepSpace = m_progress->sizePolicy();
    keepSpace.setRetainSizeWhenHidden(true);
    m_progress->setSizePolicy(keepSpace);
    m_progress->hide();
    root->addWidget(m_progress);

    auto* bottom = new QHBoxLayout;
    m_status = makeLabel("status", this);
    m_play = new QPushButton(this);
    m_play->setObjectName("play");
    m_play->setDefault(true);
    bottom->addWidget(m_status, 1);
    bottom->addWidget(m_play);
    root->addLayout(bottom);

    auto* footer = new QHBoxLayout;
    auto addLink = [this, footer](const QString& text, auto handler) {
        auto* button = new QPushButton(text, this);
        button->setProperty("link", true);
        connect(button, &QPushButton::clicked, this, handler);
        footer->addWidget(button);
        return button;
    };
    addLink(tr("Game folder"), [] {
        const auto id = APPLICATION->settings()->get(s_selectedSetting).toString();
        if (auto* instance = findInstance(id)) {
            DesktopServices::openPath(instance->gameRoot(), true);
        } else {
            DesktopServices::openPath(APPLICATION->dataRoot(), true);
        }
    });
    addLink(tr("Settings"), [this] { APPLICATION->ShowGlobalSettings(this); });
    addLink(tr("Advanced"), [] { APPLICATION->showMainWindow(); })->setToolTip(tr("Open the full Prism Launcher window"));
    footer->addStretch();
    if (APPLICATION->updaterEnabled()) {
        addLink(tr("Check for updates"), [] { APPLICATION->triggerUpdateCheck(); });
    }
    auto* version = makeLabel("version", this);
    version->setText(BuildConfig.printableVersionString());
    footer->addWidget(version);
    root->addLayout(footer);

    connect(m_versions, &QComboBox::activated, this, [this] {
        APPLICATION->settings()->set(s_selectedSetting, m_versions->currentData());
        showVersion();
    });
    connect(m_play, &QPushButton::clicked, this, [this] {
        if (m_task) {
            m_task->abort();
        } else {
            play();
        }
    });
    connect(m_account, &QPushButton::clicked, this, &HomeWindow::openAccountMenu);
}

const GameVersion* HomeWindow::selected() const
{
    return m_catalog.catalog().find(m_versions->currentData().toString());
}

void HomeWindow::showCatalog()
{
    const auto& catalog = m_catalog.catalog();
    m_news->setText(catalog.news);
    m_news->setVisible(!catalog.news.isEmpty());

    auto wanted = APPLICATION->settings()->get(s_selectedSetting).toString();
    if (catalog.find(wanted) == nullptr) {
        wanted = catalog.defaultVersion;
    }
    m_versions->clear();
    for (const auto& version : catalog.versions) {
        m_versions->addItem(version.name, version.id);
    }
    m_versions->setCurrentIndex(m_versions->findData(wanted));
    APPLICATION->settings()->set(s_selectedSetting, wanted);
    if (!m_task) {
        m_status->clear();
    }
    showVersion();
}

void HomeWindow::showVersion()
{
    while (auto* item = m_servers->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const auto* version = selected();
    if (version == nullptr) {
        m_description->setText(tr("Loading versions..."));
        m_details->clear();
        updateButtons();
        return;
    }

    m_description->setText(version->description);
    m_description->setVisible(!version->description.isEmpty());
    static const QHash<QString, QString> s_loaders{ { "net.fabricmc.fabric-loader", "Fabric" },
                                                    { "net.neoforged", "NeoForge" },
                                                    { "net.minecraftforge", "Forge" },
                                                    { "org.quiltmc.quilt-loader", "Quilt" } };
    auto details = tr("Minecraft %1").arg(version->minecraft);
    if (!version->loaderUid.isEmpty()) {
        details += QString("  ·  %1").arg(s_loaders.value(version->loaderUid));
        details += QString("  ·  %1").arg((version->files.size() == 1 ? tr("1 file") : tr("%1 files").arg(version->files.size())));
    }
    m_details->setText(details);

    for (const auto& server : version->servers) {
        auto* row = new QWidget(this);
        row->setProperty("server", true);
        row->setAttribute(Qt::WA_StyledBackground);
        auto* layout = new QHBoxLayout(row);
        layout->setContentsMargins(14, 6, 6, 6);
        auto* name = makeLabel("serverName", row);
        name->setText(server.name);
        name->setToolTip(server.address);
        auto* state = makeLabel("serverState", row);
        state->setText(tr("Checking..."));
        state->setWordWrap(false);
        auto* join = new QPushButton(tr("Join"), row);
        join->setObjectName("join");
        join->setAccessibleName(tr("Join %1").arg(server.name));
        connect(join, &QPushButton::clicked, this, [this, address = server.address] { play(address); });
        layout->addWidget(name, 1);
        layout->addWidget(state);
        layout->addWidget(join);
        m_servers->addWidget(row);

        const auto [host, port] = splitAddress(server.address);
        auto ping = makeShared<ServerPingTask>(host, port);
        connect(ping.get(), &Task::succeeded, state, [state, task = ping.get()] {
            state->setText(tr("Online, %1 playing").arg(task->m_outputOnlinePlayers));
        });
        connect(ping.get(), &Task::failed, state, [state] { state->setText(tr("Offline")); });
        // the connection holds the task until it is done
        connect(ping.get(), &Task::finished, APPLICATION, [ping]() mutable { ping.reset(); }, Qt::SingleShotConnection);
        ping->start();
    }
    updateButtons();
}

void HomeWindow::showAccount()
{
    const auto account = APPLICATION->accounts()->defaultAccount();
    if (account) {
        m_account->setText(account->profileName().isEmpty() ? tr("Account") : account->profileName());
        m_account->setIcon(QIcon(account->getFace()));
    } else {
        m_account->setText(tr("Sign in with Microsoft"));
        m_account->setIcon({});
    }
}

void HomeWindow::updateButtons()
{
    const auto* version = selected();
    const auto* instance = version == nullptr ? nullptr : findInstance(version->id);
    const bool running = instance != nullptr && instance->isRunning();
    const bool idle = !m_task && !running;

    m_versions->setEnabled(!m_task);
    for (auto* join : findChildren<QPushButton*>("join")) {
        join->setEnabled(idle);
    }
    m_play->setEnabled(version != nullptr && (m_task || !running));
    if (m_task) {
        m_play->setText(tr("Cancel"));
    } else if (running) {
        m_play->setText(tr("Playing"));
    } else if (version != nullptr && installedRevision(version->id) == 0) {
        m_play->setText(tr("Install and play"));
    } else if (version != nullptr && installedRevision(version->id) != version->revision) {
        m_play->setText(tr("Update and play"));
    } else {
        m_play->setText(tr("Play"));
    }
}

bool HomeWindow::signIn()
{
    const auto account = MSALoginDialog::newAccount(this);
    if (!account) {
        return false;
    }
    auto* accounts = APPLICATION->accounts();
    accounts->addAccount(account);
    accounts->setDefaultAccount(account);
    return true;
}

void HomeWindow::openAccountMenu()
{
    auto* accounts = APPLICATION->accounts();
    if (accounts->count() == 0) {
        signIn();
        return;
    }
    QMenu menu(this);
    for (int i = 0; i < accounts->count(); i++) {
        const auto account = accounts->at(i);
        auto* action = menu.addAction(QIcon(account->getFace()), account->profileName());
        action->setCheckable(true);
        action->setChecked(account == accounts->defaultAccount());
        connect(action, &QAction::triggered, this, [accounts, account] { accounts->setDefaultAccount(account); });
    }
    menu.addSeparator();
    menu.addAction(tr("Add another account"), this, [this] { signIn(); });
    menu.addAction(tr("Manage accounts"), this, [this] { APPLICATION->ShowGlobalSettings(this, "accounts"); });
    menu.exec(m_account->mapToGlobal(QPoint(0, m_account->height() + 4)));
}

void HomeWindow::setBusy(bool busy, const QString& status)
{
    m_progress->setVisible(busy);
    m_status->setText(status);
    updateButtons();
}

void HomeWindow::play(const QString& address)
{
    const auto* version = selected();
    if (version == nullptr || m_task) {
        return;
    }
    if (!APPLICATION->accounts()->defaultAccount() && !signIn()) {
        return;
    }

    m_task = makeShared<InstallTask>(*version);
    connect(m_task.get(), &Task::status, m_status, &QLabel::setText);
    connect(m_task.get(), &Task::progress, this, [this](qint64 current, qint64 total) {
        // Qt counts progress in int, downloads can be larger
        m_progress->setRange(0, total > 0 ? 1000 : 0);
        m_progress->setValue(total > 0 ? static_cast<int>(current * 1000 / total) : 0);
    });
    connect(
        m_task.get(), &Task::finished, this,
        [this, id = version->id, address] {
            const auto task = m_task;
            m_task.reset();
            if (task->wasSuccessful()) {
                setBusy(false);
                launch(id, address);
                return;
            }
            const auto reason = task->failReason();
            setBusy(false, reason.isEmpty() ? tr("Cancelled.") : tr("That did not work."));
            if (!reason.isEmpty()) {
                QMessageBox::warning(this, tr("Could not prepare this version"), reason);
            }
        },
        Qt::QueuedConnection);
    m_progress->setRange(0, 0);
    setBusy(true, tr("Getting ready..."));
    m_task->start();
}

void HomeWindow::launch(const QString& versionId, const QString& address)
{
    auto* instance = findInstance(versionId);
    if (instance == nullptr) {
        return;
    }
    connect(instance, &BaseInstance::runningStatusChanged, this, &HomeWindow::updateButtons, Qt::UniqueConnection);
    MinecraftTarget::Ptr target;
    if (!address.isEmpty()) {
        target = std::make_shared<MinecraftTarget>(MinecraftTarget::parse(address, false));
    }
    APPLICATION->launch(instance, LaunchMode::Normal, target);
}

void HomeWindow::closeEvent(QCloseEvent* event)
{
    if (m_task) {
        m_task->abort();
    }
    event->accept();
    emit isClosing();
}

}  // namespace Lal
