// SPDX-License-Identifier: GPL-3.0-or-later
#include "AddFolderDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

QList<Entry> *entryListAt(QList<Entry> &root, const QList<int> &indexPath)
{
    QList<Entry> *list = &root;
    for (int i : indexPath) {
        if (i < 0 || i >= list->size() || (*list)[i].type != Entry::Submenu)
            return nullptr;
        list = &(*list)[i].children;
    }
    return list;
}

static void collect(const QList<Entry> &list, const QList<int> &prefix, const QString &label, QComboBox *box, QList<QList<int>> &paths)
{
    for (int i = 0; i < list.size(); ++i) {
        if (list[i].type != Entry::Submenu)
            continue;
        QList<int> p = prefix;
        p << i;
        const QString text = label + list[i].name;
        box->addItem(QIcon::fromTheme(QStringLiteral("folder")), text);
        paths << p;
        collect(list[i].children, p, text + QStringLiteral(" ▸ "), box, paths);
    }
}

AddFolderDialog::AddFolderDialog(const QString &path, QWidget *parent)
    : QDialog(parent)
    , m_path(path)
{
    setWindowTitle(tr("Add Folder to QuickNav"));
    auto *form = new QFormLayout;
    auto *pathLabel = new QLabel(path);
    pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(tr("Folder:"), pathLabel);
    m_name = new QLineEdit(QFileInfo(path).fileName().isEmpty() ? path : QFileInfo(path).fileName());
    form->addRow(tr("Name:"), m_name);

    m_target = new QComboBox;
    m_target->addItem(tr("(Top level)"));
    m_targets << QList<int>{};
    collect(Config::instance().entries, {}, QString(), m_target, m_targets);
    m_target->addItem(QIcon::fromTheme(QStringLiteral("folder-new")), tr("New submenu…"));
    m_targets << QList<int>{};
    form->addRow(tr("Add to:"), m_target);

    m_newSubmenu = new QLineEdit;
    m_newSubmenu->setPlaceholderText(tr("Name of the new submenu"));
    m_newSubmenu->setVisible(false);
    form->addRow(QString(), m_newSubmenu);
    connect(m_target, &QComboBox::currentIndexChanged, this, [this](int i) {
        const bool isNew = i == m_target->count() - 1;
        m_newSubmenu->setVisible(isNew);
        if (isNew)
            m_newSubmenu->setFocus();
    });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true); // Enter adds a plain folder
    auto *asSubmenu = buttons->addButton(tr("Add as Submenu"), QDialogButtonBox::ActionRole);
    asSubmenu->setIcon(QIcon::fromTheme(QStringLiteral("folder-new")));
    asSubmenu->setAutoDefault(false);
    asSubmenu->setToolTip(tr("Add a submenu that also goes to this folder when clicked."));
    auto confirm = [this](bool submenu) {
        if (m_target->currentIndex() == m_target->count() - 1 && m_newSubmenu->text().trimmed().isEmpty()) {
            m_newSubmenu->setFocus();
            return;
        }
        m_asSubmenu = submenu;
        accept();
    };
    connect(buttons, &QDialogButtonBox::accepted, this, [confirm] { confirm(false); });
    connect(asSubmenu, &QPushButton::clicked, this, [confirm] { confirm(true); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *lay = new QVBoxLayout(this);
    lay->addLayout(form);
    lay->addWidget(buttons);
    setMinimumWidth(420);
    m_name->selectAll();
}

void AddFolderDialog::apply()
{
    Config &cfg = Config::instance();
    Entry e;
    e.type = m_asSubmenu ? Entry::Submenu : Entry::Folder;
    e.name = m_name->text().trimmed().isEmpty() ? m_path : m_name->text().trimmed();
    e.path = m_path;

    QList<Entry> *dest = &cfg.entries;
    if (m_target->currentIndex() == m_target->count() - 1) {
        Entry sub;
        sub.type = Entry::Submenu;
        sub.name = m_newSubmenu->text().trimmed();
        cfg.entries.append(sub);
        dest = &cfg.entries.last().children;
    } else if (QList<Entry> *l = entryListAt(cfg.entries, m_targets.value(m_target->currentIndex()))) {
        dest = l;
    }
    dest->append(e);
    cfg.save();
}

bool AddFolderDialog::run(const QString &path)
{
    AddFolderDialog d(path);
    if (d.exec() != QDialog::Accepted)
        return false;
    d.apply();
    return true;
}
