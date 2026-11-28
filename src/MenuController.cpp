// SPDX-License-Identifier: GPL-3.0-or-later
#include "MenuController.h"

#include "AddFolderDialog.h"
#include "Config.h"
#include "DesktopHistory.h"
#include "Injector.h"
#include "Recent.h"
#include "SettingsDialog.h"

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

void pause(int ms)
{
    QEventLoop l;
    QTimer::singleShot(ms, &l, &QEventLoop::quit);
    l.exec();
}

const QString kSentinel = QStringLiteral("\x01quicknav-sentinel");
} // namespace

MenuController::MenuController(Injector *injector, QObject *parent)
    : QObject(parent)
    , m_injector(injector)
    , m_history(new DesktopHistory(this))
{
}

QString MenuController::clipboard() const
{
    QDBusInterface k(QStringLiteral("org.kde.klipper"), QStringLiteral("/klipper"), QStringLiteral("org.kde.klipper.klipper"));
    QDBusReply<QString> r = k.call(QStringLiteral("getClipboardContents"));
    return r.isValid() ? r.value() : QString();
}

void MenuController::setClipboard(const QString &s) const
{
    QDBusInterface k(QStringLiteral("org.kde.klipper"), QStringLiteral("/klipper"), QStringLiteral("org.kde.klipper.klipper"));
    k.call(QStringLiteral("setClipboardContents"), s);
}

// Open/save pickers. The desktop portal's picker is recognised by class. Anything else must be a
// child window (dialog or transient, so ordinary windows with "Open" in a page title are ignored)
// whose title starts a word with an open/save-style verb: "Save As", "Save file as:", "Saving
// document", "Open File", "Browse for folder", "Choose a model to import"...
static bool isFileDialog(const PointerInfo &info)
{
    if (info.windowClass.startsWith(QLatin1String("xdg-desktop-portal")) || info.windowClass.startsWith(QLatin1String("org.freedesktop.impl.portal")))
        return true;
    if (!info.dialog && !info.transient)
        return false;
    static const QRegularExpression re(
        QStringLiteral("(?<!\\p{L})(sav|open|brows|upload|choos|select|attach|import|export|load|insert|pick|"
                       "spara|sparar|öppna|välj|bläddra|ladda|importera|exportera)"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    return re.match(info.caption).hasMatch();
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
        if (e.type == Entry::Folder && QDir::cleanPath(e.path) == path)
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
            // On the desktop the folder is known, so only offer the button where it is not already listed.
            const bool canAdd = ctx == Context::FileManager || !containsPath(e.children, desktopPath());
            if (canAdd) {
                addSeparator(sub);
                QAction *add = sub->addAction(QIcon::fromTheme(QStringLiteral("list-add")), addLabel(ctx == Context::Desktop));
                connect(add, &QAction::triggered, this,
                        [this, ctx, subPath] { QTimer::singleShot(200, this, [this, ctx, subPath] { addCurrentFolder(ctx, subPath); }); });
            } else {
                sub->setEnabled(!e.children.isEmpty());
            }
        } else if (e.type == Entry::Separator) {
            addSeparator(menu);
        } else {
            QAction *a = menu->addAction(folderIcon(), e.name);
            a->setToolTip(e.path);
            connect(a, &QAction::triggered, this, [this, p = e.path, ctx] { navigate(p, ctx); });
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
        connect(a, &QAction::triggered, this, [this, p = r.path, ctx] { navigate(p, ctx); });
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

void MenuController::navigate(const QString &path, Context ctx)
{
    m_history->noteFolder(path, m_appKey);
    if (ctx == Context::Desktop) {
        const QStringList parts = QProcess::splitCommand(Config::instance().desktopOpenCommand);
        if (parts.isEmpty())
            return;
        QProcess::startDetached(parts.first(), parts.mid(1) << path);
        return;
    }
    // Drive the file manager's location bar: Ctrl+L, paste path, Enter.
    const int pct = Config::instance().navDelayPercent;
    auto wait = [pct](int ms) { pause(ms * pct / 100); };
    QTimer::singleShot(150 * pct / 100, this, [this, path, wait] {
        if (!m_injector->ok())
            return;
        const QString old = clipboard();
        // With a trailing slash a save dialog treats the text as a folder to open (typing it by hand works).
        const QString target = path.endsWith(QLatin1Char('/')) ? path : path + QLatin1Char('/');
        setClipboard(target);
        wait(30);
        m_injector->tap(KEY_L, true);
        wait(70);
        m_injector->tap(KEY_V, true);
        wait(150);

        // Read the field back. Some save dialogs (PrusaSlicer) append their file extension to whatever
        // is typed, which turns the folder into a file name and saves a file instead of navigating.
        auto readField = [this, wait] {
            setClipboard(kSentinel);
            wait(30);
            m_injector->tap(KEY_A, true);
            wait(30);
            m_injector->tap(KEY_C, true);
            wait(70);
            return clipboard();
        };
        QString text = readField();
        const bool unexpectedSuffix = text != kSentinel && text.size() > target.size() && text.startsWith(target);
        bool abort = false;
        if (unexpectedSuffix) {
            // Strip the appended suffix again; if it keeps coming back, do not press Enter.
            m_injector->tap(KEY_END);
            for (qsizetype n = text.size() - target.size(); n > 0; --n)
                m_injector->tap(KEY_BACKSPACE);
            wait(120);
            text = readField();
            if (text != target)
                abort = true;
        }
        m_injector->tap(KEY_END); // drop the selection
        if (abort) {
            m_injector->tap(KEY_A, true);
            m_injector->tap(KEY_BACKSPACE); // leave the name field empty rather than a bogus path
            wait(100);
            setClipboard(old);
            if (auto *t = findChild<QSystemTrayIcon *>())
                t->showMessage(tr("QuickNav"), tr("This dialog changes what is typed in its name field, so QuickNav cannot navigate it."),
                               QSystemTrayIcon::Warning);
            return;
        }
        m_injector->tap(KEY_ENTER);
        wait(200);
        setClipboard(old);
    });
}

QString MenuController::fetchCurrentFolder()
{
    if (!m_injector->ok())
        return {};
    const QString old = clipboard();
    setClipboard(kSentinel);
    pause(60);
    m_injector->tap(KEY_L, true);
    pause(150);
    m_injector->tap(KEY_C, true);
    pause(100);
    m_injector->tap(KEY_ESC);
    pause(150);
    QString got = clipboard().trimmed();
    setClipboard(old);
    if (got == kSentinel)
        return {};
    if (got.startsWith(QLatin1String("file://")))
        got = QUrl(got).toLocalFile();
    if (got.startsWith(QLatin1Char('~')))
        got = QDir::homePath() + got.mid(1);
    return QFileInfo(got).isDir() ? QDir::cleanPath(got) : QString();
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
