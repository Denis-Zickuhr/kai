// RunHistory: persistência em runs.json, ordem (mais recente primeiro), limite de registros e truncamento de saída,
// isolado em diretório temporário via QStandardPaths em modo de teste.

#include <QTest>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "core/run-history.h"

using namespace kai::core;

class TestRunHistory : public QObject
{
    Q_OBJECT

private slots:
    // Histórico próprio: o comando mantém N execuções que os outros não empurram para fora, e não ocupa o limite geral.
    void aCommandWithItsOwnHistoryIsNotPushedOutByTheOthers()
    {
        RunHistory history;
        history.clear();
        RunRecord build;
        build.commandId = QStringLiteral("build");
        build.keep = 3;
        build.success = true;
        for (int i = 0; i < 5; ++i) {
            build.id.clear();
            build.durationMs = 1000 + i;
            history.append(build);
        }
        RunRecord other;
        other.commandId = QStringLiteral("other");
        for (int i = 0; i < RunHistory::kMaxRecords + 5; ++i) {
            history.append(other);
        }
        int own = 0;
        int shared = 0;
        for (const RunRecord &record : history.load()) {
            (record.commandId == QStringLiteral("build") ? own : shared) += 1;
        }
        QCOMPARE(own, 3);
        QCOMPARE(shared, RunHistory::kMaxRecords);
        // As medidas vão além do que ficou guardado com a saída.
        QCOMPARE(history.stats(QStringLiteral("build")).size(), 5);
        QCOMPARE(history.stats(QStringLiteral("build")).constFirst().durationMs, 1004);
        history.clear();
        QVERIFY(history.stats(QStringLiteral("build")).isEmpty());
    }

    // Quem já tinha histórico antes das medidas as ganha a partir dele, sem contar nada duas vezes.
    void statsStartFromTheExistingHistory()
    {
        RunHistory history;
        history.clear();
        RunRecord record;
        record.commandId = QStringLiteral("build");
        record.success = true;
        history.append(record);
        QVERIFY(QFile::remove(QFileInfo(history.filePath()).dir().filePath(QStringLiteral("run-stats.json"))));
        QCOMPARE(history.stats(QStringLiteral("build")).size(), 1);
        record.id.clear();
        history.append(record);
        QCOMPARE(history.stats(QStringLiteral("build")).size(), 2);
        history.clear();
    }

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        RunHistory rh;
        QFile::remove(rh.filePath());
    }

    void appendAndLoadKeepsMostRecentFirst()
    {
        RunHistory rh;
        rh.clear();
        RunRecord a; a.commandName = "A"; a.success = true; a.commandType = "shell";
        RunRecord b; b.commandName = "B"; b.success = false; b.commandType = "http";
        rh.append(a);
        rh.append(b);
        const auto runs = rh.load();
        QCOMPARE(runs.size(), 2);
        QCOMPARE(runs.at(0).commandName, QStringLiteral("B")); // mais recente primeiro
        QCOMPARE(runs.at(1).commandName, QStringLiteral("A"));
        QVERIFY(!runs.at(0).id.isEmpty()); // id gerado
    }

    void respectsMaxRecords()
    {
        RunHistory rh;
        rh.clear();
        for (int i = 0; i < RunHistory::kMaxRecords + 20; ++i) {
            RunRecord r; r.commandName = QStringLiteral("cmd%1").arg(i);
            rh.append(r);
        }
        QCOMPARE(rh.load().size(), RunHistory::kMaxRecords);
    }

    void truncatesLargeOutput()
    {
        RunHistory rh;
        rh.clear();
        RunRecord r;
        r.commandName = "big";
        r.output = QString(RunHistory::kMaxOutputChars + 5000, QLatin1Char('x'));
        rh.append(r);
        QVERIFY(rh.load().at(0).output.size() <= RunHistory::kMaxOutputChars);
    }

    void clearEmptiesHistory()
    {
        RunHistory rh;
        RunRecord r; r.commandName = "x";
        rh.append(r);
        rh.clear();
        QCOMPARE(rh.load().size(), 0);
    }
};

QTEST_MAIN(TestRunHistory)
#include "test_run_history.moc"
