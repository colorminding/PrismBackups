// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>

class BackupLocations {
    QSettings settings;
    QString initial;

   public:
    explicit BackupLocations(const QString& config = QDir::current().filePath("prism-backups.ini"),
                             const QString& fallback = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/PrismBackups")
        : settings(config, QSettings::IniFormat), initial(fallback) {}

    QString current() const { return settings.value("Root", initial).toString(); }
    QString defaultRoot() const { return initial; }
    QStringList roots() const
    {
        auto list = settings.value("History").toStringList();
        list.prepend(current());
        list.append(initial);
        list.removeDuplicates();
        return list;
    }

    static bool safe(const QString& path)
    {
        QDir dir(QDir(path).canonicalPath());
        if (!QDir::isAbsolutePath(path) || !QDir(path).exists() || QDir(path).canonicalPath().isEmpty())
            return false;
        do {
            if (dir.exists("instance.cfg"))
                return false;
        } while (dir.cdUp());
        return true;
    }

    bool choose(const QString& path)
    {
        if (!safe(path))
            return false;
        QTemporaryFile test(QDir(path).filePath(".prism-write-XXXXXX"));
        if (!test.open())
            return false;
        auto previous = roots();
        settings.setValue("History", previous);
        settings.setValue("Root", path);
        settings.sync();
        return settings.status() == QSettings::NoError;
    }
};
