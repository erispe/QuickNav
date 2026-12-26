// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Config.h"
#include <QDialog>
#include <QKeyEvent>

class QCheckBox;
class QComboBox;
class InputWatcher;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget *parent = nullptr);

signals:
    void applied();

private:
    void populate(QTreeWidgetItem *parent, const QList<Entry> &list);
    QList<Entry> readTree(QTreeWidgetItem *parent) const;
    QTreeWidgetItem *makeItem(const Entry &e) const;
    void addFolder();
    void addSubmenu();
    bool editSubmenu(const QString &title, QString &name, QString &path);
    void addSeparator();
    void editCurrent();
    void removeCurrent();
    void applySettings();
    void accept() override;

    QTreeWidget *m_tree;
    void toggleRecording();
    void setButton(int code);
    void keyPressEvent(QKeyEvent *e) override;

    int m_buttonCode = 0x112;
    QPushButton *m_record;
    InputWatcher *m_watcher = nullptr;
    QCheckBox *m_perDesktop;
    QCheckBox *m_perApp;
    QCheckBox *m_hidden;
    QCheckBox *m_fullPath;
    QSpinBox *m_folderCount;
    QSpinBox *m_fileCount;
    QCheckBox *m_desktop;
    QSpinBox *m_navDelay;
    QCheckBox *m_fileDialogs;
    QCheckBox *m_mirrorSave;
    QCheckBox *m_mirrorOpen;
    QCheckBox *m_showFolderName;
    QCheckBox *m_autostart;
    QLineEdit *m_desktopCmd;
    QComboBox *m_termMod;
    QLineEdit *m_termCmd;
    QLineEdit *m_wrapper;
    QPlainTextEdit *m_fileManagers;
};
