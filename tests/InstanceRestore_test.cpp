// SPDX-License-Identifier: GPL-3.0-only
#include <QTest>
#include <QProcess>
#include "InstanceRestore.h"
#include "BackupLocations.h"

class RestoreTest : public QObject {
    Q_OBJECT
    const QString id = "7b1fdd18f9f541e2ba7f618158d14131";
    static void write(const QString& path, const QByteArray& data)
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(data), data.size());
    }

   private slots:
    void customLocation()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        auto config = tmp.filePath("test.ini");
        auto original = tmp.filePath("original");
        auto external = tmp.filePath("My Backups");
        QVERIFY(QDir().mkdir(external));
        QVERIFY(BackupLocations(config, original).choose(external));
        BackupLocations loaded(config, original);
        QCOMPARE(loaded.current(), external);
        QVERIFY(loaded.roots().contains(original));
        write(tmp.filePath("instance.cfg"), "test");
        QVERIFY(!loaded.choose(external));
    }

    void failureRollsBack()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        auto root = tmp.filePath("current");
        auto work = tmp.filePath(".restore-check");
        QVERIFY(QDir().mkdir(root));
        QVERIFY(QDir().mkdir(work));
        write(root + "/original", "keep");
        QVERIFY(!InstanceRestore::swapInstanceFolders(root, work));
        QVERIFY(QFileInfo::exists(root + "/original"));
        QVERIFY(QDir().rename(root, work + "/previous"));
        auto journal = tmp.filePath("pending.json");
        write(journal, QJsonDocument(QJsonObject{{"root",root},{"work",work},{"uuid",id}}).toJson());
        QVERIFY(InstanceRestore::finish({tmp.path()}, journal).contains("rolled back"));
        QVERIFY(QFileInfo::exists(root + "/original"));
        QVERIFY(!QFileInfo::exists(journal));
    }

    void realBackup()
    {
#ifndef Q_OS_WIN
        QSKIP("Windows ZIP creation");
#else
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        auto root = tmp.filePath("My pack");
        auto zip = tmp.filePath("before.zip");
        auto journal = tmp.filePath("pending.json");
        QVERIFY(QDir().mkpath(root + "/mods"));
        write(root + "/instance.cfg", "[General]\nname=Old\nuuid=" + id.toUtf8() + "\n");
        write(root + "/mmc-pack.json", "{}");
        write(root + "/mods/before.jar", "before");
        QProcess tar;
        tar.setWorkingDirectory(root);
        tar.start(qEnvironmentVariable("SystemRoot") + "/System32/tar.exe", {"--format=zip", "-cf", zip, "."});
        QVERIFY(tar.waitForFinished());
        QCOMPARE(tar.exitCode(), 0);
        write(root + "/instance.cfg", "[General]\nname=Current\nuuid=" + id.toUtf8() + "\n");
        QVERIFY(QFile::remove(root + "/mods/before.jar"));
        write(root + "/mods/after.jar", "after");
        QVERIFY(!InstanceRestore::prepare(zip, root, QUuid::createUuid().toString(), journal).isEmpty());
        QVERIFY(!QFileInfo::exists(journal));
        auto error = InstanceRestore::prepare(zip, root, id, journal);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(QFileInfo::exists(root + "/mods/after.jar"));
        auto result = InstanceRestore::finish({tmp.path()}, journal);
        QVERIFY2(result.startsWith("Backup restored") || result.startsWith("Restored."), qPrintable(result));
        QVERIFY(!QFileInfo::exists(root + "/mods/after.jar"));
        QVERIFY(QFileInfo::exists(root + "/mods/before.jar"));
        QVERIFY(QFileInfo::exists(zip));
        QVERIFY(!QFileInfo::exists(journal));
        QFile cfg(root + "/instance.cfg");
        QVERIFY(cfg.open(QIODevice::ReadOnly));
        QCOMPARE(cfg.readAll(), QByteArray("[General]\nname=Current\nuuid=") + id.toUtf8() + "\n");
#endif
    }
};
QTEST_GUILESS_MAIN(RestoreTest)
#include "InstanceRestore_test.moc"
