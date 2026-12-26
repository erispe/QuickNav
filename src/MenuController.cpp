// SPDX-License-Identifier: GPL-3.0-or-later
#include "MenuController.h"

#include "AddFolderDialog.h"
#include "Config.h"
#include "DesktopHistory.h"
#include "Injector.h"
#include "Launcher.h"
#include "Navigator.h"
#include "Recent.h"
#include "SettingsDialog.h"
#include "WindowRules.h"

#include <LayerShellQt/Window>

#include <QApplication>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMenu>
#include <QMimeDatabase>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QScreen>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QUrl>
#include <QWindow>
#include <functional>
#include <memory>
#include <linux/input-event-codes.h>

namespace {
// Full-screen, almost invisible layer-shell surface. It gives the popup menu a parent surface
// to anchor to (Wayland popups need one) and catches clicks outside the menu.
class Overlay : public QWidget {
public:
    Overlay()
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setWindowFlag(Qt::FramelessWindowHint);
        setMouseTracking(true);
    }

    // Called once, the first time the compositor delivers pointer input to this surface.
    // Wayland only allows a grabbing popup after its parent has received input.
    std::function<void()> onFirstInput;

protected:
    void enterEvent(QEnterEvent *) override { firstInput(); }
    void mouseMoveEvent(QMouseEvent *) override { firstInput(); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(0, 0, 0, 1)); // alpha 1 so the surface still receives input
    }
    void mousePressEvent(QMouseEvent *) override { close(); }
    void keyPressEvent(QKeyEvent *) override { close(); }

private:
    void firstInput()
    {
        if (auto cb = std::move(onFirstInput)) {
            onFirstInput = nullptr;
            cb();
        }
    }
};

// Makes a submenu's own entry clickable: QMenu only ever opens the submenu, so a click (or Enter)
// on the entry is caught here. Hovering and the arrow keys still open the submenu.
class SubmenuClick : public QObject {
public:
    SubmenuClick(QMenu *parent, QMenu *sub, std::function<void()> chosen)
        : QObject(sub)
        , m_parent(parent)
        , m_sub(sub)
        , m_chosen(std::move(chosen))
    {
        parent->installEventFilter(this);
        sub->installEventFilter(this); // while it is open, it receives the parent's mouse events first
    }

protected:
    bool eventFilter(QObject *watched, QEvent *e) override
    {
        if (e->type() == QEvent::MouseButtonRelease) {
            const auto *me = static_cast<QMouseEvent *>(e);
            const QPoint global = me->globalPosition().toPoint();
            // A submenu overlapping its parent wins over the entry underneath.
            if (watched == m_sub && m_sub->rect().contains(m_sub->mapFromGlobal(global)))
                return false;
            if (me->button() != Qt::LeftButton || m_parent->actionAt(m_parent->mapFromGlobal(global)) != m_sub->menuAction())
                return false;
        } else if (e->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent *>(e)->key();
            if (watched != m_parent || (key != Qt::Key_Return && key != Qt::Key_Enter) || m_parent->activeAction() != m_sub->menuAction())
                return false;
        } else {
            return false;
        }
        m_chosen();
        return true;
    }

private:
    QMenu *m_parent;
    QMenu *m_sub;
    std::function<void()> m_chosen;
};

} // namespace

MenuController::MenuController(Injector *injector, QObject *parent)
    : QObject(parent)
    , m_injector(injector)
    , m_history(new DesktopHistory(this))
{
}

// The per-application list key for the window the menu was opened over: a file picker is credited to
// the application that opened it, and the window class is matched against the application ids the
// system's recent list knows (e.g. class "org.mozilla.firefox" ~ id "firefox"). Empty if unknown.
QString MenuController::appKeyFor(const PointerInfo &info) const
{
    const bool portal = info.windowClass.startsWith(QLatin1String("xdg-desktop-portal")) || info.windowClass.startsWith(QLatin1String("org.freedesktop.impl.portal"));
    const QString cls = portal ? info.parentClass : info.windowClass;
    if (cls.size() < 3)
        return {};
    const Config &cfg = Config::instance();
    QString best;
    auto consider = [&](const QHash<QString, QStringList> &m) {
        for (auto it = m.begin(); it != m.end(); ++it) {
            if (!it.key().startsWith(QLatin1String("app:")))
                continue;
            const QString id = it.key().mid(4);
            if (id.size() >= 3 && (cls == id || cls.contains(id) || id.contains(cls)) && id.size() > best.size())
                best = id;
        }
    };
    consider(cfg.deskFolders);
    consider(cfg.deskFiles);
    return best.isEmpty() ? QString() : Recent::appKey(best);
}

void MenuController::handle(const PointerInfo &info)
{
    const Config &cfg = Config::instance();
    if (info.desktop) {
        if (cfg.showOnDesktop)
            showMenu(info, Context::Desktop);
    } else if (!info.other && (cfg.fileManagers.contains(info.windowClass) || (cfg.showInFileDialogs && isFileDialog(info)))) {
        showMenu(info, Context::FileManager);
    }
}

static QIcon folderIcon() { return QIcon::fromTheme(QStringLiteral("folder")); }

static QString desktopPath() { return QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)); }

// Menu text for a recent item: the name, or the whole path. '&' would otherwise become a mnemonic.
static QString recentLabel(const QString &path, bool full)
{
    QString t = full ? path : QFileInfo(path).fileName();
    if (t.isEmpty())
        t = path;
    return t.replace(QLatin1Char('&'), QLatin1String("&&"));
}

static QString folderDisplayName(const QString &path)
{
    const QString n = QFileInfo(path).fileName();
    return n.isEmpty() ? path : n;
}

static bool containsPath(const QList<Entry> &list, const QString &path)
{
    for (const Entry &e : list)
        if (!e.path.isEmpty() && QDir::cleanPath(e.path) == path)
            return true;
    return false;
}

// Text of the "add" button. The folder name is only known up front on the desktop.
static QString addLabel(bool desktop)
{
    if (desktop && Config::instance().showFolderNameInAdd)
        return QObject::tr("Add '%1' here").arg(folderDisplayName(desktopPath()));
    return QObject::tr("Add Current Folder here");
}

// A separator only where it separates something: not first, and not right after another one.
static void addSeparator(QMenu *menu)
{
    if (!menu->actions().isEmpty() && !menu->actions().last()->isSeparator())
        menu->addSeparator();
}

void MenuController::buildEntries(QMenu *menu, const QList<Entry> &list, Context ctx, const QList<int> &indexPath)
{
    for (int i = 0; i < list.size(); ++i) {
        const Entry &e = list[i];
        if (e.type == Entry::Submenu) {
            QMenu *sub = menu->addMenu(QIcon::fromTheme(QStringLiteral("folder-open")), e.name);
            QList<int> subPath = indexPath;
            subPath << i;
            buildEntries(sub, e.children, ctx, subPath);
            if (!e.path.isEmpty()) {
                new SubmenuClick(menu, sub, [this, menu, p = e.path, ctx] {
                    QWidget *root = menu;
                    while (auto *up = qobject_cast<QMenu *>(root->parentWidget()))
                        root = up;
                    folderChosen(p, ctx);
                    root->close();
                });
            }
            // On the desktop the folder is known, so only offer the button where it is not already listed.
            const bool canAdd = ctx == Context::FileManager || !containsPath(e.children, desktopPath());
            if (canAdd) {
                addSeparator(sub);
                QAction *add = sub->addAction(QIcon::fromTheme(QStringLiteral("list-add")), addLabel(ctx == Context::Desktop));
                connect(add, &QAction::triggered, this,
                        [this, ctx, subPath] { QTimer::singleShot(200, this, [this, ctx, subPath] { addCurrentFolder(ctx, subPath); }); });
            } else {
                sub->setEnabled(!e.children.isEmpty() || !e.path.isEmpty());
            }
        } else if (e.type == Entry::Separator) {
            addSeparator(menu);
        } else {
            QAction *a = menu->addAction(folderIcon(), e.name);
            a->setToolTip(e.path);
            connect(a, &QAction::triggered, this, [this, p = e.path, ctx] { folderChosen(p, ctx); });
        }
    }
}

void MenuController::showMenu(const PointerInfo &info, Context ctx)
{
    if (m_overlay)
        return; // already showing
    const Config &cfg = Config::instance();

    auto *overlay = new Overlay;
    overlay->setAttribute(Qt::WA_DeleteOnClose);
    m_overlay = overlay;
    connect(overlay, &QObject::destroyed, this, [this] { m_overlay = nullptr; });

    QScreen *screen = QGuiApplication::screenAt(info.pos);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    overlay->winId();
    overlay->windowHandle()->setScreen(screen);
    auto *ls = LayerShellQt::Window::get(overlay->windowHandle());
    ls->setLayer(LayerShellQt::Window::LayerOverlay);
    ls->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom
                                                 | LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorRight));
    ls->setExclusiveZone(-1);
    ls->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
    ls->setScope(QStringLiteral("quicknav"));
    ls->setScreen(screen);

    // --- Build the menu ---
    auto *menu = new QMenu(overlay);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    QMenu *recentFolders = menu->addMenu(QIcon::fromTheme(QStringLiteral("document-open-recent")), tr("Recent Folders"));
    const QString desk = cfg.perDesktopRecents ? DesktopHistory::currentDesktop() : QString();
    // Per-application lists only apply to other applications' file dialogs. The desktop and file
    // managers (Dolphin & co.) are navigation surfaces, so they keep the shared list.
    const bool isFileManager = cfg.fileManagers.contains(info.windowClass);
    m_appKey = cfg.perAppRecents && ctx == Context::FileManager && !isFileManager ? appKeyFor(info) : QString();
    const QString key = desk.isEmpty() ? m_appKey : m_appKey.isEmpty() ? desk : desk + QLatin1Char('|') + m_appKey;
    const auto folders = Recent::existing(Config::instance().list(true, key), true, cfg.folderCount, cfg.recentHidden);
    for (const RecentItem &r : folders) {
        QAction *a = recentFolders->addAction(folderIcon(), recentLabel(r.path, cfg.recentFullPath));
        a->setToolTip(r.path);
        connect(a, &QAction::triggered, this, [this, p = r.path, ctx] { folderChosen(p, ctx); });
    }
    recentFolders->setToolTipsVisible(true);
    recentFolders->setEnabled(!folders.isEmpty());
    recentFolders->addSeparator();
    connect(recentFolders->addAction(QIcon::fromTheme(QStringLiteral("edit-clear-history")), tr("Clear")), &QAction::triggered, this,
            [key] { Config::instance().clearList(true, key); });

    QMenu *recentFiles = menu->addMenu(QIcon::fromTheme(QStringLiteral("document-open-recent")), tr("Recent Files"));
    const auto files = Recent::existing(Config::instance().list(false, key), false, cfg.fileCount, cfg.recentHidden);
    QMimeDatabase mime;
    for (const RecentItem &r : files) {
        QAction *a = recentFiles->addAction(QIcon::fromTheme(mime.mimeTypeForFile(r.path).iconName()), recentLabel(r.path, cfg.recentFullPath));
        a->setToolTip(r.path);
        connect(a, &QAction::triggered, this, [p = r.path] { QDesktopServices::openUrl(QUrl::fromLocalFile(p)); });
    }
    recentFiles->setToolTipsVisible(true);
    recentFiles->setEnabled(!files.isEmpty());
    recentFiles->addSeparator();
    connect(recentFiles->addAction(QIcon::fromTheme(QStringLiteral("edit-clear-history")), tr("Clear")), &QAction::triggered, this,
            [key] { Config::instance().clearList(false, key); });

    menu->addSeparator();
    buildEntries(menu, cfg.entries, ctx);
    if (!cfg.entries.isEmpty())
        menu->addSeparator();

    if (ctx == Context::FileManager || !containsPath(cfg.entries, desktopPath())) {
        QAction *add = menu->addAction(QIcon::fromTheme(QStringLiteral("list-add")), addLabel(ctx == Context::Desktop));
        connect(add, &QAction::triggered, this, [this, ctx] { QTimer::singleShot(200, this, [this, ctx] { addCurrentFolder(ctx); }); });
    }
    QAction *settings = menu->addAction(QIcon::fromTheme(QStringLiteral("configure")), tr("QuickNav Settings…"));
    connect(settings, &QAction::triggered, this, [this] { QTimer::singleShot(0, this, &MenuController::openSettings); });

    connect(menu, &QMenu::aboutToHide, overlay, [overlay] { QTimer::singleShot(0, overlay, &QWidget::close); });

    overlay->show();
    // Offset a couple of pixels so the button release does not land on an item.
    // QMenu::popup() takes global (virtual-desktop) coordinates; Qt maps them onto the overlay itself.
    // Subtracting the screen origin only worked on the screen at (0,0).
    const QPoint local = info.pos + QPoint(2, 2);
    // Pop up once the overlay has received pointer input (needed for a Wayland popup grab);
    // fall back to a timer in case no input event arrives.
    auto shown = std::make_shared<bool>(false);
    auto popup = [menu, local, shown] {
        if (*shown)
            return;
        *shown = true;
        menu->popup(local);
    };
    overlay->onFirstInput = [popup] { QTimer::singleShot(0, popup); };
    QTimer::singleShot(400, overlay, popup);
}

void MenuController::folderChosen(const QString &path, Context ctx)
{
    const QString m = Config::instance().terminalModifier;
    const Qt::KeyboardModifiers held = QGuiApplication::keyboardModifiers();
    const bool term = (m == QLatin1String("shift") && held.testFlag(Qt::ShiftModifier)) || (m == QLatin1String("ctrl") && held.testFlag(Qt::ControlModifier))
        || (m == QLatin1String("alt") && held.testFlag(Qt::AltModifier)) || (m == QLatin1String("meta") && held.testFlag(Qt::MetaModifier));
    if (term)
        openTerminal(path);
    else
        navigate(path, ctx);
}

void MenuController::openTerminal(const QString &path)
{
    QStringList parts = QProcess::splitCommand(Config::instance().terminalCommand);
    if (parts.isEmpty())
        return;
    bool placed = false;
    for (QString &p : parts)
        if (p.contains(QLatin1String("%f"))) {
            p.replace(QLatin1String("%f"), path);
            placed = true;
        }
    if (!placed)
        parts << path;
    Launcher::start(parts, path);
}

void MenuController::navigate(const QString &path, Context ctx)
{
    m_history->noteFolder(path, m_appKey);
    if (ctx == Context::Desktop) {
        const QStringList parts = QProcess::splitCommand(Config::instance().desktopOpenCommand);
        if (parts.isEmpty())
            return;
        Launcher::start(QStringList(parts) << path);
        return;
    }
    // Drive the file manager's location bar: Ctrl+L, paste path, Enter.
    const int pct = Config::instance().navDelayPercent;
    QTimer::singleShot(150 * pct / 100, this, [this, path, pct] {
        Navigator::Options opts;
        opts.delayPercent = pct;
        if (Navigator::typeFolder(m_injector, path, opts) == Navigator::Result::NameMangled) {
            if (auto *t = findChild<QSystemTrayIcon *>())
                t->showMessage(tr("QuickNav"), tr("This dialog changes what is typed in its name field, so QuickNav cannot navigate it."),
                               QSystemTrayIcon::Warning);
        }
    });
}

QString MenuController::fetchCurrentFolder()
{
    return Navigator::readLocationBar(m_injector);
}

void MenuController::addCurrentFolder(Context ctx, const std::optional<QList<int>> &submenu)
{
    const QString path = ctx == Context::Desktop ? desktopPath() : fetchCurrentFolder();
    if (path.isEmpty()) {
        QApplication::beep();
        if (auto *t = findChild<QSystemTrayIcon *>())
            t->showMessage(tr("QuickNav"), tr("Could not read the current folder from this file manager."), QSystemTrayIcon::Warning);
        return;
    }
    if (submenu) {
        // Add straight to the given submenu, no dialog.
        Config &cfg = Config::instance();
        QList<Entry> *dest = entryListAt(cfg.entries, *submenu);
        if (!dest)
            return;
        if (containsPath(*dest, path)) {
            if (auto *t = findChild<QSystemTrayIcon *>())
                t->showMessage(tr("QuickNav"), tr("\"%1\" is already in this menu.").arg(folderDisplayName(path)), QSystemTrayIcon::Information);
            return;
        }
        Entry e;
        e.type = Entry::Folder;
        e.name = folderDisplayName(path);
        e.path = path;
        dest->append(e);
        cfg.save();
        emit configChanged();
        return;
    }
    if (AddFolderDialog::run(path))
        emit configChanged();
}

void MenuController::openSettings()
{
    if (m_settings) {
        m_settings->raise();
        m_settings->activateWindow();
        return;
    }
    m_settings = new SettingsDialog;
    m_settings->setAttribute(Qt::WA_DeleteOnClose);
    connect(m_settings, &QObject::destroyed, this, [this] { m_settings = nullptr; });
    connect(m_settings, &SettingsDialog::applied, this, &MenuController::configChanged);
    m_settings->show();
}
