#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace kai::core {

// Ação emitida na saída de um comando: `[KAI:run Rótulo|comando]`, `[KAI:link Rótulo|url ou caminho]`,
// `[KAI:copy Rótulo|texto]`,
// `[KAI:send Rótulo|texto]` (responde o processo). `{?Nome}` no valor vira uma caixinha de texto no botão. Só é interpretada em comandos com `terminalActions` ligado.
struct TerminalAction {
    enum class Kind { Run, Link, Copy, Send };
    Kind kind = Kind::Run;
    QString label;
    QString payload;
    // Some depois de usada (junto com as outras efêmeras da mesma origem). Padrão só no `send`; `:once` liga e
    // `:keep` desliga.
    bool ephemeral = false;

    bool operator==(const TerminalAction &other) const
    {
        return kind == other.kind && label == other.label && payload == other.payload
            && ephemeral == other.ephemeral;
    }
};

// Nomes dos `{?Nome}` do valor, sem repetir, na ordem em que aparecem.
QStringList actionInputs(const QString &payload);
// Troca cada `{?Nome}` pelo digitado (vazio se não houver); o que foi digitado não é reprocessado.
QString fillActionInputs(const QString &payload, const QStringList &names, const QStringList &values);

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
