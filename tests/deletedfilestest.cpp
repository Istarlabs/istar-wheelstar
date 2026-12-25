// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "settings/deletedfiles.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using Wheelstar::Settings::DeletedFiles;

class DeletedFilesTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void bringsBackEachOne()
    {
        const QTemporaryDir directory;
        const QString rally = written(directory.filePath(u"Rally.toml"_s), "range = 540\n");
        const QString truck = written(directory.filePath(u"Truck.toml"_s), "range = 900\n");

        DeletedFiles deleted;
        QVERIFY(deleted.remove(rally).has_value());
        QVERIFY(deleted.remove(truck).has_value());
        QVERIFY(!QFile::exists(rally));
        QVERIFY(!QFile::exists(truck));

        QVERIFY(deleted.restore(rally).has_value());
        QCOMPARE(contentOf(rally), "range = 540\n");
        QVERIFY(!QFile::exists(truck));

        QVERIFY(deleted.restore(truck).has_value());
        QCOMPARE(contentOf(truck), "range = 900\n");
    }

    void leavesANewFileAlone()
    {
        const QTemporaryDir directory;
        const QString path = written(directory.filePath(u"Rally.toml"_s), "old");

        DeletedFiles deleted;
        QVERIFY(deleted.remove(path).has_value());
        written(path, "new");

        QVERIFY(!deleted.restore(path).has_value());
        QCOMPARE(contentOf(path), "new");

        // The deleted one is still there to be brought back once the place is free.
        QVERIFY(QFile::remove(path));
        QVERIFY(deleted.restore(path).has_value());
        QCOMPARE(contentOf(path), "old");
    }

    void saysWhatDidNotWork()
    {
        const QTemporaryDir directory;
        DeletedFiles deleted;

        const auto removed = deleted.remove(directory.filePath(u"missing.toml"_s));
        QVERIFY(!removed.has_value());
        QVERIFY(!removed.error().isEmpty());
        QVERIFY(!deleted.restore(directory.filePath(u"missing.toml"_s)).has_value());
    }

private:
    static QString written(const QString& path, const QByteArray& content)
    {
        QFile file(path);
        const bool done = file.open(QIODevice::WriteOnly) && file.write(content) == content.size();

        return done ? path : QString();
    }

    static QByteArray contentOf(const QString& path)
    {
        QFile file(path);

        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
};

QTEST_GUILESS_MAIN(DeletedFilesTest)

#include "deletedfilestest.moc"
