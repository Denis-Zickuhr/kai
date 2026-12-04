#pragma once

#include <QHash>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>

#include <functional>
#include <memory>

namespace kai::ui {

// Todos os atalhos globais do Kai, por id estável ("app.toggle", "app.palette", "screenshot.full"...). apply()
// re-registra só o que mudou, então vale na partida E ao salvar as Configurações.
class GlobalHotkeyRegistry : public QObject {
    Q_OBJECT

public:
    enum class Status { Unbound, Registered, Invalid, InUse, Unsupported, DuplicateInKai };

    // Um registro ativo; destruí-lo solta a tecla.
    struct Handle {
        virtual ~Handle() = default;
    };
    // Registra no sistema; nullptr se não conseguiu. `activated` é chamada quando a tecla é apertada.
    using Registrar = std::function<std::unique_ptr<Handle>(const QKeySequence &, QObject *context,
                                                            const std::function<void()> &activated)>;

    explicit GlobalHotkeyRegistry(QObject *parent = nullptr);
    ~GlobalHotkeyRegistry() override;

    // Os testes trocam o backend (QHotkey).
    void setRegistrar(const Registrar &registrar);
    // `supported`: ids que esta sessão consegue registrar; os demais ficam Unsupported.
    void setSupported(const std::function<bool(const QString &id)> &supported);

    void apply(const QMap<QString, QString> &sequencesById);
    Status status(const QString &id) const;

signals:
    void activated(const QString &id);

private:
    struct Entry {
        QString sequence;
        Status status = Status::Unbound;
        std::shared_ptr<Handle> handle;
    };
    Registrar m_registrar;
    std::function<bool(const QString &)> m_supported;
    QHash<QString, Entry> m_entries;
};

} // namespace kai::ui
