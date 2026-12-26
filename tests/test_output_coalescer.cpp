#include <QTest>

#include <QThread>

#include <atomic>

#include "engine/output-coalescer.h"

using kai::engine::OutputCoalescer;

class TestOutputCoalescer : public QObject {
    Q_OBJECT

private slots:
    // Várias leituras viram um aviso só, até alguém consumir.
    void notifiesOncePerPendingBatch()
    {
        OutputCoalescer out(64);
        std::atomic<bool> abort{false};
        QVERIFY(out.push("um ", abort));
        QVERIFY(!out.push("dois", abort));
        QCOMPARE(out.take(), QByteArray("um dois"));
        QVERIFY(out.push("tres", abort));
    }

    // Cheio, o produtor espera o consumo (é o que segura o programa); o pedido de saída solta a espera.
    void fullBufferHoldsTheProducer()
    {
        OutputCoalescer out(4);
        std::atomic<bool> abort{false};
        out.push("abcd", abort);
        std::atomic<bool> done{false};
        QScopedPointer<QThread> producer(QThread::create([&]() {
            out.push("ef", abort);
            done = true;
        }));
        producer->start();
        QTest::qWait(80);
        QVERIFY(!done);
        QCOMPARE(out.take(), QByteArray("abcd"));
        QVERIFY(producer->wait(2000));
        QCOMPARE(out.take(), QByteArray("ef"));

        out.push("abcd", abort);
        producer.reset(QThread::create([&]() { out.push("gh", abort); }));
        producer->start();
        abort = true;
        QVERIFY(producer->wait(2000));
    }
};

QTEST_GUILESS_MAIN(TestOutputCoalescer)
#include "test_output_coalescer.moc"
