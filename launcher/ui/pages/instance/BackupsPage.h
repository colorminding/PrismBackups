// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "Application.h"
#include "InstanceRestore.h"
#include "BackupLocations.h"
#include <QFileDialog>
#include <QLineEdit>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QLabel>
#include "minecraft/MinecraftInstance.h"
#include "ui/MainWindow.h"
#include "ui/pages/BasePage.h"
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QStyle>
#include <QUrl>
#include <QLocale>
#include <QHeaderView>
#include <QInputDialog>
#include <QMessageBox>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>

class BackupsPage final : public QWidget, public BasePage {
    MinecraftInstance* instance;
    QTreeWidget* history = new QTreeWidget(this);
    QPushButton* rollback = new QPushButton(tr("Restore"), this);
    QPushButton* restore = new QPushButton(tr("Restore as new instance"), this);
    QPushButton* remove = new QPushButton(tr("Move to Recycle Bin"), this);

    QLineEdit* location = new QLineEdit(this);

    QDir folder(const QString& base) const
    {
        auto key = QUuid(instance->uuid()).toString(QUuid::WithoutBraces);
        if (QUuid(key).isNull())
            key = QString::fromLatin1(instance->id().toUtf8().toHex());
        return QDir(QDir(base).filePath(key));
    }

    void chooseFolder(bool reset)
    {
        BackupLocations prefs;
        auto path = reset ? prefs.defaultRoot() : QFileDialog::getExistingDirectory(this, tr("Backup folder for all instances"), prefs.current());
        if (path.isEmpty())
            return;
        if (reset)
            QDir().mkpath(path);
        if (!prefs.choose(path))
            QMessageBox::warning(this, displayName(), tr("Choose a writable folder outside any Minecraft instance."));
        openedImpl();
    }

    QString selected() const
    {
        auto item = history->currentItem();
        return item ? item->data(0, Qt::UserRole).toString() : QString();
    }

    void restoreInPlace()
    {
        if (!APPLICATION->updatesAreAllowed() || instance->isRunning()) {
            QMessageBox::information(this, displayName(), tr("Close all running games first."));
            return;
        }
        auto path = selected();
        auto root = QDir(instance->instanceRoot()).absolutePath();
        auto question = tr("Restore %1 from %2?\n\nThis replaces the entire instance, including worlds. Changes since the backup "
                           "will be lost. The previous folder will be sent to the Recycle Bin if possible.\n\n"
                           "After verification, Prism will close. Reopen it to complete the restore.")
                            .arg(instance->name(), QFileInfo(path).fileName());
        if (QMessageBox::warning(this, displayName(), question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        QDialog dialog(this);
        dialog.setWindowTitle(displayName());
        dialog.setWindowModality(Qt::ApplicationModal);
        auto layout = new QVBoxLayout(&dialog);
        layout->addWidget(new QLabel(tr("Extracting and checking the backup. Please wait..."), &dialog));
        QFutureWatcher<QString> watcher;
        connect(&watcher, &QFutureWatcher<QString>::finished, &dialog, &QDialog::accept);
        watcher.setFuture(QtConcurrent::run(InstanceRestore::prepare, path, root, instance->uuid(),
                                            QDir::current().absoluteFilePath("prism-pending-restore.json")));
        dialog.exec();
        auto error = watcher.result();
        if (!error.isEmpty()) {
            QMessageBox::warning(this, displayName(), error);
            return;
        }
        QCoreApplication::quit();
    }

    void createBackup()
    {
        if (instance->isRunning()) {
            QMessageBox::information(this, displayName(), tr("Close Minecraft before backing up."));
            return;
        }
        bool ok = false;
        auto name = QInputDialog::getText(this, displayName(), tr("Backup name"), QLineEdit::Normal, tr("Manual"), &ok);
        if (!ok)
            return;
        name = name.left(60).replace(QRegularExpression("[^a-zA-Z0-9 _-]"), "_");
        auto dir = folder(BackupLocations().current());
        if (!dir.mkpath(".") || !BackupLocations::safe(dir.path())) {
            QMessageBox::warning(this, displayName(), tr("Cannot create the backup folder."));
            return;
        }
        auto target = dir.filePath(QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss-zzz ") + name + ".zip");
        auto partial = target + ".partial";
        QProcess zip;
        QProgressDialog progress(tr("Backing up the entire instance..."), tr("Cancel"), 0, 0, this);
        progress.setWindowModality(Qt::ApplicationModal);
        progress.setMinimumDuration(0);
        connect(&zip, &QProcess::finished, &progress, &QDialog::accept);
        connect(&progress, &QProgressDialog::canceled, &zip, &QProcess::kill);
        zip.setWorkingDirectory(instance->instanceRoot());
        zip.start(qEnvironmentVariable("SystemRoot") + "/System32/tar.exe", {"--format=zip", "-cf", partial, "."});
        if (!zip.waitForStarted()) {
            QMessageBox::warning(this, displayName(), zip.errorString());
            return;
        }
        if (zip.state() != QProcess::NotRunning)
            progress.exec();
        if (zip.state() != QProcess::NotRunning) {
            zip.kill();
            zip.waitForFinished();
        }
        if (zip.exitStatus() != QProcess::NormalExit || zip.exitCode() != 0 || !QFile::rename(partial, target)) {
            QFile::remove(partial);
            QMessageBox::warning(this, displayName(), tr("Backup incomplete. ") + QString::fromLocal8Bit(zip.readAllStandardError()).left(500));
        }
        openedImpl();
    }

   public:
    explicit BackupsPage(MinecraftInstance* inst) : instance(inst)
    {
        auto layout = new QVBoxLayout(this);
        auto buttons = new QHBoxLayout();
        auto create = new QPushButton(tr("Create backup"), this);
        auto open = new QPushButton(tr("Open folder"), this);
        history->setHeaderLabels({tr("Backup"), tr("Size")});
        history->setRootIsDecorated(false);
        history->header()->setStretchLastSection(false);
        history->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        history->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        auto storage = new QHBoxLayout();
        auto change = new QPushButton(tr("Change folder..."), this);
        auto reset = new QPushButton(tr("Use default"), this);
        location->setReadOnly(true);
        storage->addWidget(location, 1);
        storage->addWidget(change);
        storage->addWidget(reset);
        storage->addWidget(open);
        layout->addWidget(new QLabel(tr("Backup folder for all instances"), this));
        layout->addLayout(storage);
        layout->addWidget(new QLabel(tr("Changing folders only affects new backups. Previous backups stay where they are."), this));
        connect(change, &QPushButton::clicked, this, [this] { chooseFolder(false); });
        connect(reset, &QPushButton::clicked, this, [this] { chooseFolder(true); });
        layout->addWidget(history);
        layout->addLayout(buttons);
        for (auto button : {create, rollback, restore, remove})
            buttons->addWidget(button);
        connect(rollback, &QPushButton::clicked, this, &BackupsPage::restoreInPlace);
        connect(create, &QPushButton::clicked, this, &BackupsPage::createBackup);
        connect(open, &QPushButton::clicked, this, [this] {
            auto dir = folder(BackupLocations().current());
            if (!dir.mkpath(".") || !QDesktopServices::openUrl(QUrl::fromLocalFile(dir.path())))
                QMessageBox::warning(this, displayName(), tr("Cannot open the backup folder."));
        });
        connect(history, &QTreeWidget::currentItemChanged, this, [this] {
            rollback->setEnabled(!selected().isEmpty());
            restore->setEnabled(!selected().isEmpty());
            remove->setEnabled(!selected().isEmpty());
        });
        connect(restore, &QPushButton::clicked, this, [this] {
            auto path = selected();
            if (QFileInfo(path).isFile())
                APPLICATION->showMainWindow()->importBackup(path);
        });
        connect(remove, &QPushButton::clicked, this, [this] {
            auto path = selected();
            if (!path.isEmpty() && QMessageBox::question(this, displayName(), tr("Move %1 to the Recycle Bin?").arg(path),
                                                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                if (!QFile::moveToTrash(path))
                    QMessageBox::warning(this, displayName(), tr("Could not move the backup to the Recycle Bin."));
                openedImpl();
            }
        });
    }

    void openedImpl() override
    {
        history->clear();
        rollback->setEnabled(false);
        restore->setEnabled(false);
        remove->setEnabled(false);
        BackupLocations prefs;
        location->setText(QDir::toNativeSeparators(prefs.current()));
        location->setCursorPosition(0);
        for (const auto& base : prefs.roots()) {
            for (const auto& file : folder(base).entryInfoList({"*.zip"}, QDir::Files | QDir::NoSymLinks, QDir::Time)) {
                auto name = file.completeBaseName();
                if (base != prefs.current())
                    name += tr(" (previous folder)");
                auto item = new QTreeWidgetItem(history, {name, QLocale().formattedDataSize(file.size())});
                item->setData(0, Qt::UserRole, file.absoluteFilePath());
                item->setToolTip(0, QDir::toNativeSeparators(file.absoluteFilePath()));
            }
        }
    }
    QString displayName() const override { return tr("Backups"); }
    QString id() const override { return "backups"; }
    QIcon icon() const override { return QIcon::fromTheme("document-save", style()->standardIcon(QStyle::SP_DialogSaveButton)); }
};
