// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsDialog.h"

#include "InputWatcher.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

enum { TypeRole = Qt::UserRole, PathRole };

static QString autostartFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/autostart/quicknav.desktop");
}

SettingsDialog::SettingsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("QuickNav Settings"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("folder-favorites")));
    resize(620, 700);
    Config &cfg = Config::instance();

    // --- Saved folders ---
    m_tree = new QTreeWidget;
    m_tree->setHeaderLabels({tr("Name"), tr("Path")});
    m_tree->setDragDropMode(QAbstractItemView::InternalMove);
    m_tree->setDefaultDropAction(Qt::MoveAction);
    m_tree->setColumnWidth(0, 240);
    populate(m_tree->invisibleRootItem(), cfg.entries);
    m_tree->expandAll();
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, &SettingsDialog::editCurrent);

    auto *addF = new QPushButton(QIcon::fromTheme(QStringLiteral("folder-add")), tr("Add Folder…"));
    auto *addS = new QPushButton(QIcon::fromTheme(QStringLiteral("folder-new")), tr("Add Submenu…"));
    auto *addSep = new QPushButton(QIcon::fromTheme(QStringLiteral("insert-horizontal-rule")), tr("Add Separator"));
    auto *edit = new QPushButton(QIcon::fromTheme(QStringLiteral("document-edit")), tr("Edit…"));
    auto *rem = new QPushButton(QIcon::fromTheme(QStringLiteral("list-remove")), tr("Remove"));
    connect(addF, &QPushButton::clicked, this, &SettingsDialog::addFolder);
    connect(addS, &QPushButton::clicked, this, &SettingsDialog::addSubmenu);
    connect(addSep, &QPushButton::clicked, this, &SettingsDialog::addSeparator);
    connect(edit, &QPushButton::clicked, this, &SettingsDialog::editCurrent);
    connect(rem, &QPushButton::clicked, this, &SettingsDialog::removeCurrent);
    auto *btns = new QHBoxLayout;
    for (auto *b : {addF, addS, addSep, edit, rem})
        btns->addWidget(b);
    btns->addStretch();

    auto *foldersBox = new QGroupBox(tr("Saved folders (drag to reorder; drop onto a submenu to nest)"));
    auto *fl = new QVBoxLayout(foldersBox);
    fl->addWidget(m_tree);
    fl->addLayout(btns);

    // --- General ---
    m_record = new QPushButton;
    m_record->setToolTip(tr("Click, then press the mouse button you want to use. Esc cancels."));
    connect(m_record, &QPushButton::clicked, this, &SettingsDialog::toggleRecording);
    setButton(cfg.button);
    m_folderCount = new QSpinBox;
    m_folderCount->setRange(1, 100);
    m_folderCount->setValue(cfg.folderCount);
    m_fileCount = new QSpinBox;
    m_fileCount->setRange(1, 100);
    m_fileCount->setValue(cfg.fileCount);
    m_perDesktop = new QCheckBox(tr("Separate recent folders and files per virtual desktop"));
    m_perDesktop->setChecked(cfg.perDesktopRecents);
    m_perDesktop->setToolTip(tr("Each virtual desktop gets its own history."));
    m_perApp = new QCheckBox(tr("Separate recent folders and files per application"));
    m_perApp->setChecked(cfg.perAppRecents);
    m_perApp->setToolTip(tr("The menu shows what the application under the pointer used. Applications QuickNav has not seen yet "
                            "fall back to the shared list. Can be combined with the per-desktop option."));
    m_fullPath = new QCheckBox(tr("Show full path"));
    m_fullPath->setChecked(cfg.recentFullPath);
    m_fullPath->setToolTip(tr("Off: only the name is shown, and the full path appears as a tooltip."));
    m_hidden = new QCheckBox(tr("Include hidden files and folders"));
    m_hidden->setChecked(cfg.recentHidden);
    m_hidden->setToolTip(tr("Off: anything inside a dot-folder, or named like a dot-file, is neither remembered nor shown."));
    m_desktop = new QCheckBox(tr("Show the menu on the desktop"));
    m_desktop->setChecked(cfg.showOnDesktop);
    m_navDelay = new QSpinBox;
    m_navDelay->setRange(50, 500);
    m_navDelay->setSingleStep(25);
    m_navDelay->setSuffix(QStringLiteral(" %"));
    m_navDelay->setValue(cfg.navDelayPercent);
    m_navDelay->setToolTip(tr("How long QuickNav waits between the keystrokes it sends when opening a folder. "
                              "100% is the default; raise it if folders are not opened reliably, especially in Save dialogs."));
    m_fileDialogs = new QCheckBox(tr("Show the menu in open/save dialogs of any application"));
    m_fileDialogs->setChecked(cfg.showInFileDialogs);
    m_fileDialogs->setToolTip(tr("Detects file pickers by their title (\"Save As\", \"Open File\", \"Browse for folder\"…)."));
    const QString mirrorTip = tr("While such a dialog is present, clicking a file manager window (or browsing in it) switches the dialog to "
                                 "that folder. QuickNav briefly focuses the dialog to do this, then returns to the file manager.");
    m_mirrorSave = new QCheckBox(tr("'Save' dialogs follow the file manager folder you click"));
    m_mirrorSave->setChecked(cfg.mirrorSave);
    m_mirrorSave->setToolTip(mirrorTip);
    m_mirrorOpen = new QCheckBox(tr("'Open' dialogs follow the file manager folder you click"));
    m_mirrorOpen->setChecked(cfg.mirrorOpen);
    m_mirrorOpen->setToolTip(mirrorTip);
    m_showFolderName = new QCheckBox(tr("Show the folder name in the add button"));
    m_showFolderName->setChecked(cfg.showFolderNameInAdd);
    m_showFolderName->setToolTip(tr("Off: \"Add Current Folder here\". On: \"Add 'Desktop' here\" (the name of the folder being added). "
                                    "The name is only known up front on the desktop; file managers always show the generic text."));
    m_desktopCmd = new QLineEdit(cfg.desktopOpenCommand);
    m_desktopCmd->setToolTip(tr("Command used to open a folder from the desktop; the path is appended."));
    m_termMod = new QComboBox;
    const QList<QPair<QString, QString>> mods = {{tr("Shift"), QStringLiteral("shift")}, {tr("Ctrl"), QStringLiteral("ctrl")},
                                                 {tr("Alt"), QStringLiteral("alt")}, {tr("Meta"), QStringLiteral("meta")},
                                                 {tr("Disabled"), QStringLiteral("none")}};
    for (const auto &m : mods)
        m_termMod->addItem(m.first, m.second);
    m_termMod->setCurrentIndex(qMax(0, m_termMod->findData(cfg.terminalModifier)));
    m_termMod->setToolTip(tr("Hold this key while clicking a folder in a QuickNav menu to open a terminal there instead."));
    m_termCmd = new QLineEdit(cfg.terminalCommand);
    m_termCmd->setToolTip(tr("Terminal command; %1 is replaced by the folder (appended if missing).").arg(QStringLiteral("%f")));
    m_wrapper = new QLineEdit(cfg.launchWrapper);
    m_wrapper->setPlaceholderText(tr("(start programs directly)"));
    m_wrapper->setToolTip(tr("Prefix for programs QuickNav starts (the terminal and the desktop open command). The default runs them through "
                             "the systemd user manager so they get your session's environment (shell, PATH...) instead of QuickNav's own. "
                             "%1 is replaced by the working directory. Leave empty to start programs directly.").arg(QStringLiteral("%d")));
    m_autostart = new QCheckBox(tr("Start QuickNav at login"));
    m_autostart->setChecked(QFile::exists(autostartFile()));
    m_fileManagers = new QPlainTextEdit(cfg.fileManagers.join(QLatin1Char('\n')));
    m_fileManagers->setMaximumHeight(90);
    m_fileManagers->setToolTip(tr("Window classes (one per line) of file managers the menu should appear in."));

    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->addRow(tr("Trigger button:"), m_record);
    form->addRow(tr("Open terminal with:"), m_termMod);
    form->addRow(m_desktop);
    form->addRow(m_fileDialogs);
    form->addRow(m_mirrorSave);
    form->addRow(m_mirrorOpen);
    form->addRow(tr("Navigation delay:"), m_navDelay);
    form->addRow(m_showFolderName);
    form->addRow(m_autostart);
    auto *general = new QWidget;
    general->setLayout(form);

    auto *advForm = new QFormLayout;
    advForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    advForm->addRow(tr("Desktop open command:"), m_desktopCmd);
    advForm->addRow(tr("Terminal command:"), m_termCmd);
    advForm->addRow(tr("Launch wrapper:"), m_wrapper);
    advForm->addRow(tr("File manager window classes:"), m_fileManagers);
    auto *advanced = new QWidget;
    advanced->setLayout(advForm);

    auto *recentForm = new QFormLayout;
    recentForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    recentForm->addRow(tr("Remembered folders:"), m_folderCount);
    recentForm->addRow(tr("Remembered files:"), m_fileCount);
    recentForm->addRow(m_perDesktop);
    recentForm->addRow(m_perApp);
    recentForm->addRow(m_fullPath);
    recentForm->addRow(m_hidden);
    auto *recentBox = new QWidget;
    recentBox->setLayout(recentForm);

    // Tabs instead of stacked boxes: the saved-folders tree gets the room.
    auto *tabs = new QTabWidget;
    tabs->addTab(general, tr("General"));
    tabs->addTab(recentBox, tr("Recent files and folders"));
    tabs->addTab(advanced, tr("Advanced"));

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel);
    connect(bb->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, &SettingsDialog::applySettings);
    connect(bb, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *lay = new QVBoxLayout(this);
    lay->addWidget(foldersBox, 1);
    lay->addWidget(tabs);
    lay->addWidget(bb);
}

void SettingsDialog::setButton(int code)
{
    m_buttonCode = code;
    m_record->setText(tr("%1  (click to change)").arg(InputWatcher::buttonName(code)));
}

void SettingsDialog::toggleRecording()
{
    if (m_watcher) { // already recording: cancel
        delete m_watcher;
        m_watcher = nullptr;
        setButton(m_buttonCode);
        return;
    }
    m_watcher = new InputWatcher(this);
    if (m_watcher->deviceCount() == 0) {
        delete m_watcher;
        m_watcher = nullptr;
        m_record->setText(tr("No readable mouse (is your user in the 'input' group?)"));
        return;
    }
    connect(m_watcher, &InputWatcher::captured, this, [this](int code) {
        m_watcher->deleteLater();
        m_watcher = nullptr;
        setButton(code);
    });
    m_watcher->startCapture();
    m_record->setText(tr("Press a mouse button…  (Esc to cancel)"));
}

void SettingsDialog::keyPressEvent(QKeyEvent *e)
{
    if (m_watcher && e->key() == Qt::Key_Escape) {
        toggleRecording(); // cancels
        return;
    }
    QDialog::keyPressEvent(e);
}

QTreeWidgetItem *SettingsDialog::makeItem(const Entry &e) const
{
    auto *it = new QTreeWidgetItem;
    it->setText(0, e.name);
    it->setData(0, TypeRole, int(e.type));
    if (e.type == Entry::Separator) {
        it->setText(0, tr("──────  separator  ──────"));
        it->setFlags(it->flags() & ~Qt::ItemIsDropEnabled);
        QFont f = it->font(0);
        f.setItalic(true);
        it->setFont(0, f);
        it->setForeground(0, Qt::gray);
    } else if (e.type == Entry::Submenu) {
        it->setIcon(0, QIcon::fromTheme(QStringLiteral("folder-open")));
        it->setText(1, e.path);
        it->setData(0, PathRole, e.path);
        it->setFlags(it->flags() | Qt::ItemIsDropEnabled);
    } else {
        it->setIcon(0, QIcon::fromTheme(QStringLiteral("folder")));
        it->setText(1, e.path);
        it->setData(0, PathRole, e.path);
        it->setFlags(it->flags() & ~Qt::ItemIsDropEnabled);
    }
    return it;
}

void SettingsDialog::populate(QTreeWidgetItem *parent, const QList<Entry> &list)
{
    for (const Entry &e : list) {
        QTreeWidgetItem *it = makeItem(e);
        parent->addChild(it);
        if (e.type == Entry::Submenu)
            populate(it, e.children);
    }
}

QList<Entry> SettingsDialog::readTree(QTreeWidgetItem *parent) const
{
    QList<Entry> out;
    for (int i = 0; i < parent->childCount(); ++i) {
        QTreeWidgetItem *it = parent->child(i);
        Entry e;
        e.type = Entry::Type(it->data(0, TypeRole).toInt());
        e.name = e.type == Entry::Separator ? QString() : it->text(0);
        e.path = it->data(0, PathRole).toString();
        if (e.type == Entry::Submenu)
            e.children = readTree(it);
        out.append(e);
    }
    return out;
}

// New items go inside the selected submenu, otherwise at top level.
static QTreeWidgetItem *insertionParent(QTreeWidget *tree)
{
    QTreeWidgetItem *cur = tree->currentItem();
    if (cur && cur->data(0, TypeRole).toInt() == Entry::Submenu)
        return cur;
    if (cur && cur->parent())
        return cur->parent();
    return tree->invisibleRootItem();
}

void SettingsDialog::addFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose folder"), QDir::homePath());
    if (dir.isEmpty())
        return;
    Entry e;
    e.type = Entry::Folder;
    e.path = dir;
    e.name = QFileInfo(dir).fileName().isEmpty() ? dir : QFileInfo(dir).fileName();
    QTreeWidgetItem *p = insertionParent(m_tree);
    QTreeWidgetItem *it = makeItem(e);
    p->addChild(it);
    p->setExpanded(true);
    m_tree->setCurrentItem(it);
}

// Name and optional folder of a submenu. False if cancelled or the name is left empty.
bool SettingsDialog::editSubmenu(const QString &title, QString &name, QString &path)
{
    QDialog d(this);
    d.setWindowTitle(title);
    d.setMinimumWidth(420);
    auto *nameEdit = new QLineEdit(name);
    auto *pathEdit = new QLineEdit(path);
    pathEdit->setPlaceholderText(tr("(none: only opens the submenu)"));
    pathEdit->setToolTip(tr("With a folder set, clicking the submenu itself goes there."));
    pathEdit->setClearButtonEnabled(true);
    auto *browse = new QPushButton(QIcon::fromTheme(QStringLiteral("document-open-folder")), tr("Browse…"));
    connect(browse, &QPushButton::clicked, &d, [&d, nameEdit, pathEdit] {
        const QString start = pathEdit->text().isEmpty() ? QDir::homePath() : pathEdit->text();
        const QString dir = QFileDialog::getExistingDirectory(&d, tr("Choose folder"), start);
        if (dir.isEmpty())
            return;
        pathEdit->setText(dir);
        if (nameEdit->text().trimmed().isEmpty())
            nameEdit->setText(QFileInfo(dir).fileName().isEmpty() ? dir : QFileInfo(dir).fileName());
    });
    auto *pathRow = new QHBoxLayout;
    pathRow->addWidget(pathEdit);
    pathRow->addWidget(browse);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    auto *form = new QFormLayout(&d);
    form->addRow(tr("Name:"), nameEdit);
    form->addRow(tr("Folder (optional):"), pathRow);
    form->addRow(bb);

    if (d.exec() != QDialog::Accepted || nameEdit->text().trimmed().isEmpty())
        return false;
    name = nameEdit->text().trimmed();
    path = pathEdit->text().trimmed();
    if (path == QLatin1String("~") || path.startsWith(QLatin1String("~/")))
        path.replace(0, 1, QDir::homePath());
    if (!path.isEmpty())
        path = QDir::cleanPath(path);
    return true;
}

void SettingsDialog::addSubmenu()
{
    Entry e;
    e.type = Entry::Submenu;
    if (!editSubmenu(tr("New submenu"), e.name, e.path))
        return;
    QTreeWidgetItem *it = makeItem(e);
    insertionParent(m_tree)->addChild(it);
    m_tree->setCurrentItem(it);
}

void SettingsDialog::addSeparator()
{
    Entry e;
    e.type = Entry::Separator;
    QTreeWidgetItem *it = makeItem(e);
    QTreeWidgetItem *cur = m_tree->currentItem();
    QTreeWidgetItem *p = insertionParent(m_tree);
    // Right below the selected item when there is one, so it ends up where you are looking.
    if (cur && cur != p)
        p->insertChild(p->indexOfChild(cur) + 1, it);
    else
        p->addChild(it);
    p->setExpanded(true);
    m_tree->setCurrentItem(it);
}

void SettingsDialog::editCurrent()
{
    QTreeWidgetItem *it = m_tree->currentItem();
    if (!it || it->data(0, TypeRole).toInt() == Entry::Separator)
        return;
    if (it->data(0, TypeRole).toInt() == Entry::Submenu) {
        QString name = it->text(0);
        QString path = it->data(0, PathRole).toString();
        if (editSubmenu(tr("Edit submenu"), name, path)) {
            it->setText(0, name);
            it->setText(1, path);
            it->setData(0, PathRole, path);
        }
        return;
    }
    bool ok;
    const QString name = QInputDialog::getText(this, tr("Rename"), tr("Name:"), QLineEdit::Normal, it->text(0), &ok).trimmed();
    if (ok && !name.isEmpty())
        it->setText(0, name);
    if (it->data(0, TypeRole).toInt() == Entry::Folder) {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Folder (cancel to keep current)"), it->data(0, PathRole).toString());
        if (!dir.isEmpty()) {
            it->setData(0, PathRole, dir);
            it->setText(1, dir);
        }
    }
}

void SettingsDialog::removeCurrent()
{
    delete m_tree->currentItem();
}

// Saves everything and tells the app to rebuild; the dialog stays open (Apply) or closes (OK).
void SettingsDialog::applySettings()
{
    Config &cfg = Config::instance();
    cfg.entries = readTree(m_tree->invisibleRootItem());
    cfg.button = m_buttonCode;
    cfg.perDesktopRecents = m_perDesktop->isChecked();
    cfg.perAppRecents = m_perApp->isChecked();
    cfg.recentHidden = m_hidden->isChecked();
    cfg.recentFullPath = m_fullPath->isChecked();
    cfg.folderCount = m_folderCount->value();
    cfg.fileCount = m_fileCount->value();
    auto trim = [](QStringList &l, int n) { l = l.mid(0, n); };
    trim(cfg.recentFolders, cfg.folderCount);
    trim(cfg.recentFiles, cfg.fileCount);
    for (auto it = cfg.deskFolders.begin(); it != cfg.deskFolders.end(); ++it)
        trim(it.value(), cfg.folderCount);
    for (auto it = cfg.deskFiles.begin(); it != cfg.deskFiles.end(); ++it)
        trim(it.value(), cfg.fileCount);
    cfg.showOnDesktop = m_desktop->isChecked();
    cfg.navDelayPercent = m_navDelay->value();
    cfg.showInFileDialogs = m_fileDialogs->isChecked();
    cfg.mirrorSave = m_mirrorSave->isChecked();
    cfg.mirrorOpen = m_mirrorOpen->isChecked();
    cfg.showFolderNameInAdd = m_showFolderName->isChecked();
    cfg.desktopOpenCommand = m_desktopCmd->text().trimmed();
    cfg.terminalModifier = m_termMod->currentData().toString();
    cfg.terminalCommand = m_termCmd->text().trimmed();
    cfg.launchWrapper = m_wrapper->text().trimmed();
    cfg.fileManagers.clear();
    for (const QString &l : m_fileManagers->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts))
        cfg.fileManagers << l.trimmed().toLower();
    cfg.save();

    if (m_autostart->isChecked()) {
        QDir().mkpath(QFileInfo(autostartFile()).absolutePath());
        QFile f(autostartFile());
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=QuickNav\nIcon=folder-favorites\nExec=%1\nX-KDE-autostart-after=panel\n")
                        .arg(QCoreApplication::applicationFilePath())
                        .toUtf8());
    } else {
        QFile::remove(autostartFile());
    }
    emit applied();
}

void SettingsDialog::accept()
{
    applySettings();
    QDialog::accept();
}
