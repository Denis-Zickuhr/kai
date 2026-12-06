#pragma once

#include <QString>
#include <QVector>

namespace kai::core {

// Ação emitida na saída de um comando: `[KAI:run Rótulo|comando]`, `[KAI:link Rótulo|url ou caminho]`,
// `[KAI:copy Rótulo|texto]`. Só é interpretada em comandos com `terminalActions` ligado.
struct TerminalAction {
    enum class Kind { Run, Link, Copy };
    Kind kind = Kind::Run;
    QString label;
    QString payload;

    bool operator==(const TerminalAction &other) const
    {
        return kind == other.kind && label == other.label && payload == other.payload;
    }
};

// Lê marcadores no fluxo de saída, em pedaços. Tira os marcadores válidos do texto devolvido; um marcador
// cortado entre dois pedaços fica retido até o fim da linha. Marcador inválido segue como texto.
class TerminalActionScanner {
public:
    // Texto a mostrar; as ações achadas neste pedaço entram em `found`.
    QString feed(const QString &chunk, QVector<TerminalAction> &found);
    // Fim da execução: devolve o que ficou retido.
    QString flush();

    // Um marcador completo (sem os colchetes externos); falso se não for válido.
    static bool parseMarker(const QString &inner, TerminalAction &out);

private:
    QString m_pending;
};

} // namespace kai::core
