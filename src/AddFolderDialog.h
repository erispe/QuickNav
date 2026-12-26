// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Config.h"
#include <QDialog>

class QComboBox;
class QLineEdit;

// "Add Current Folder" dialog: pick a name and the menu (top level / existing submenu / new submenu).
class AddFolderDialog : public QDialog {
    Q_OBJECT
public:
    AddFolderDialog(const QString &path, QWidget *parent = nullptr);
    // Shows the dialog; on accept the entry is added to Config and saved.
    static bool run(const QString &path);

private:
    void apply();
    QString m_path;
    bool m_asSubmenu = false;
    QLineEdit *m_name;
    QComboBox *m_target;
    QLineEdit *m_newSubmenu;
    QList<QList<int>> m_targets; // index path per combo row (empty = top level); last row = "new submenu"
};

// Resolve an index path (e.g. {2,0}) to the child list it denotes.
QList<Entry> *entryListAt(QList<Entry> &root, const QList<int> &indexPath);
