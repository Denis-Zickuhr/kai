#pragma once

#include <QByteArray>
#include <QMutex>
#include <QWaitCondition>

#include <atomic>

namespace kai::engine {

// Junta a saída lida por uma thread até a thread dona consumir: um só evento na fila por vez, em vez de um por leitura
// de 4 KB, e com teto. Cheio, o produtor espera, o pipe enche e o programa passa a escrever no ritmo da tela, como num
// terminal; sem o teto a fila crescia sem limite e a janela inteira respondia com atraso.
class OutputCoalescer {
public:
    explicit OutputCoalescer(int maxBytes = 128 * 1024) : m_maxBytes(maxBytes) {}

    // Produtor. true = o consumidor precisa ser avisado (não havia nada pendente). `abort` interrompe a espera.
    bool push(const QByteArray &data, const std::atomic<bool> &abort)
    {
        QMutexLocker lock(&m_mutex);
        while (m_buffer.size() >= m_maxBytes && !abort.load(std::memory_order_relaxed)) {
            m_drained.wait(&m_mutex, 20);
        }
        const bool wasEmpty = m_buffer.isEmpty();
        m_buffer += data;
        return wasEmpty && !m_buffer.isEmpty();
    }

    // Consumidor: tudo o que chegou desde a última vez.
    QByteArray take()
    {
        QMutexLocker lock(&m_mutex);
        QByteArray out;
        out.swap(m_buffer);
        m_drained.wakeAll();
        return out;
    }

private:
    QMutex m_mutex;
    QWaitCondition m_drained;
    QByteArray m_buffer;
    const int m_maxBytes;
};

} // namespace kai::engine
