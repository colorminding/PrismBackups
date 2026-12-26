// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QByteArrayList>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QUuid>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <archive.h>
#include <archive_entry.h>
#ifdef max
#undef max
#endif
#ifdef min
#undef min
#endif
#include <memory>

namespace InstanceRestore {
inline QString unpack(const QString& path, const QString& destination)
{
    std::unique_ptr<struct archive, decltype(&archive_read_free)> reader(archive_read_new(), archive_read_free);
    auto a = reader.get();
    archive_read_support_format_zip(a);
    if (archive_read_open_filename_w(a, path.toStdWString().c_str(), 65536) != ARCHIVE_OK)
        return "Cannot read the backup ZIP.";
    struct archive_entry* entry = nullptr;
    int status;
    QByteArray buffer(65536, 0);
    while ((status = archive_read_next_header(a, &entry)) == ARCHIVE_OK) {
        const auto* utf8 = archive_entry_pathname_utf8(entry);
        auto name = utf8 ? QString::fromUtf8(utf8) : QString::fromLocal8Bit(archive_entry_pathname(entry));
        if (name.startsWith("./"))
            name.remove(0, 2);
        if (name.isEmpty() && archive_entry_filetype(entry) == AE_IFDIR)
            continue;
        if (name.endsWith('/'))
            name.chop(1);
        if (name.contains(':') || name.contains('\\') || archive_entry_symlink(entry) || archive_entry_hardlink(entry))
            return "Unsupported link or path in backup: " + name;
        for (const auto& part : name.split('/')) {
            if (part.isEmpty() || part.endsWith('.') || part.endsWith(' '))
                return "Invalid archive path: " + name;
        }
        auto file = destination + "/" + name;
        if (archive_entry_filetype(entry) == AE_IFDIR) {
            if (!QDir().mkpath(file))
                return "Cannot create " + file;
            continue;
        }
        QFile out(file);
        if (archive_entry_filetype(entry) != AE_IFREG || !QDir().mkpath(QFileInfo(file).absolutePath()) ||
            !out.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return "Cannot safely extract " + name;
        la_ssize_t n;
        while ((n = archive_read_data(a, buffer.data(), buffer.size())) > 0) {
            if (out.write(buffer.constData(), n) != n)
                return "Write failed. Check free disk space.";
        }
        if (n < 0 || !out.flush() || out.size() != archive_entry_size(entry))
            return "Damaged or incomplete backup: " + name;
    }
    if (status != ARCHIVE_EOF || archive_read_close(a) != ARCHIVE_OK)
        return "The ZIP could not be verified.";
    return {};
}

// Preserve the raw encoded identity fields without reserializing mod settings.
inline bool preserveIdentity(const QString& current, const QString& staged, const QString& uuid)
{
    QFile live(current + "/instance.cfg"), backup(staged + "/instance.cfg");
    static const QRegularExpression compactId("^[a-fA-F0-9]{32}$");
    if ((!compactId.match(uuid).hasMatch() && QUuid(uuid).isNull()) || !live.open(QIODevice::ReadOnly) || !backup.open(QIODevice::ReadOnly))
        return false;
    auto old = live.readAll().split('\n');
    QByteArrayList lines = backup.readAll().split('\n');
    backup.close();
    for (const QByteArray& key : {QByteArray("uuid="), QByteArray("name=")}) {
        QByteArray value;
        for (const auto& line : old) {
            if (line.startsWith(key)) {
                if (!value.isEmpty())
                    return false;
                value = line;
            }
        }
        if (value.isEmpty() || (key == "uuid=" && value.mid(5).trimmed() != uuid.toUtf8()))
            return false;
        int count = 0;
        for (auto& line : lines) {
            if (line.startsWith(key)) {
                if (key == "uuid=" && line.mid(5).trimmed() != uuid.toUtf8())
                    return false;
                line = value;
                ++count;
            }
        }
        if (count != 1)
            return false;
    }
    auto data = lines.join('\n');
    QSaveFile cfg(backup.fileName());
    return cfg.open(QIODevice::WriteOnly) && cfg.write(data) == data.size() && cfg.commit();
}

inline QString prepare(const QString& zip, const QString& root, const QString& uuid, const QString& journal)
{
    auto info = QFileInfo(root);
    if (!info.isDir() || info.isSymLink() || info.isJunction() || QFileInfo::exists(journal))
        return "Another restore is pending or the instance is linked.";
    QTemporaryDir temp(info.absolutePath() + "/.restore-XXXXXX");
    auto staged = temp.path() + "/new";
    if (!temp.isValid() || !QDir().mkdir(staged))
        return "Cannot create the staging directory.";
    auto error = unpack(zip, staged);
    if (!error.isEmpty())
        return error;
    if (!QFileInfo(staged + "/mmc-pack.json").isFile() || !preserveIdentity(root, staged, uuid))
        return "The backup is incomplete or belongs to a different instance.";
    QJsonObject job{{"root", info.absoluteFilePath()}, {"work", temp.path()}, {"uuid", uuid}};
    auto data = QJsonDocument(job).toJson();
    QSaveFile file(journal);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        return "Cannot save the pending restore.";
    temp.setAutoRemove(false);
    return {};
}

inline bool swapInstanceFolders(const QString& root, const QString& work)
{
    QDir dir;
    if (!dir.rename(root, work + "/previous"))
        return false;
    if (dir.rename(work + "/new", root))
        return true;
    dir.rename(work + "/previous", root);
    return false;
}

inline QString finish(const QStringList& instanceDirs, const QString& journal)
{
    QFile file(journal);
    if (!file.open(QIODevice::ReadOnly))
        return "Cannot read pending restore.";
    auto job = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    auto root = job.value("root").toString();
    auto work = job.value("work").toString();
    auto uuid = job.value("uuid").toString();
    QFileInfo target(root), staging(work);
    bool allowed = false;
    for (const auto& path : instanceDirs)
        allowed |= QDir(path).absolutePath() == target.absolutePath();
    if (!allowed || root != target.absoluteFilePath() || work != staging.absoluteFilePath() ||
        staging.absolutePath() != target.absolutePath() || !staging.fileName().startsWith(".restore-") ||
        staging.isSymLink() || staging.isJunction() || target.isSymLink() || target.isJunction() || root == work)
        return "Restore blocked. Check the pending restore file: " + journal;
    auto previous = work + "/previous";
    auto staged = work + "/new";
    if (QFileInfo::exists(previous) && !QFileInfo::exists(root)) {
        if (!QDir().rename(previous, root))
            return "Recovery required. Your original instance is at " + previous;
        QFile::remove(journal);
        return "Interrupted restore rolled back. Staged files remain at " + staged;
    }
    if (!QFileInfo::exists(previous)) {
        if (!preserveIdentity(root, staged, uuid) || !swapInstanceFolders(root, work)) {
            if (QFileInfo::exists(previous))
                return "Recovery required. Your original instance is at " + previous;
            QFile::remove(journal);
            return "Restore failed. Original instance retained. Staged files remain at " + staged;
        }
    }
    if (!QFile::remove(journal) || !QFile::moveToTrash(previous))
        return "Restored. The previous instance remains at " + previous;
    QDir().rmdir(work);
    return "Backup restored. The previous instance is in the Recycle Bin.";
}
} // namespace InstanceRestore
