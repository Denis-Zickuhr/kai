#pragma once

#include <QByteArray>
#include <QPointer>

#include <functional>

#include "ui/shared/paged-dialog/settings-page.h"
#include "utils/translation-manager.h"

namespace kai::ui {

// ISettingsPage montada por funções, para embrulhar um widget que já existe: basta saber criá-lo, descrever o que ele
// gravaria (`state`, comparado para saber se mudou) e aplicar.
class FunctionPage : public ISettingsPage {
public:
    struct Spec {
        QString id;
        QString groupId;
        QString titleKey;
        QString helpTopic;
        QStringList searchKeys; // chaves i18n dos textos da página
        bool scrolls = true;
        bool projectOnly = false;
        std::function<QWidget *(QWidget *parent)> create;
        std::function<QByteArray(QWidget *)> state; // vazio: página sem estado pendente (ações imediatas)
        std::function<PageResult(QWidget *)> apply;
    };

    explicit FunctionPage(Spec spec) : m_spec(std::move(spec)) {}

    QString id() const override { return m_spec.id; }
    QString groupId() const override { return m_spec.groupId; }
    QString title() const override { return utils::tr(m_spec.titleKey); }
    QString helpTopic() const override { return m_spec.helpTopic; }
    bool isProjectOnly() const override { return m_spec.projectOnly; }
    bool scrolls() const override { return m_spec.scrolls; }
    QStringList searchableStrings() const override
    {
        QStringList out;
        for (const QString &key : m_spec.searchKeys) {
            out << utils::tr(key);
        }
        return out;
    }
    QWidget *createWidget(QWidget *parent) override
    {
        m_widget = m_spec.create(parent);
        return m_widget;
    }
    QWidget *widget() const override { return m_widget; }
    bool isModified() const override { return m_widget && currentState() != m_clean; }
    PageResult apply() override { return m_spec.apply ? m_spec.apply(m_widget) : PageResult{}; }
    void markClean() override { m_clean = currentState(); }
    void reset() override
    {
        m_widget = nullptr;
        m_clean.clear();
    }

private:
    QByteArray currentState() const { return m_widget && m_spec.state ? m_spec.state(m_widget) : QByteArray(); }

    Spec m_spec;
    QPointer<QWidget> m_widget;
    QByteArray m_clean;
};

} // namespace kai::ui
