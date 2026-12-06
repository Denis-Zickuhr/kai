#include <QtTest/QtTest>

#include "ui/features/command-editor/hooks-editor-widget.h"

using kai::core::Hooks;
using kai::ui::HooksEditorWidget;

class TestHooksEditorWidget : public QObject {
    Q_OBJECT

private slots:
    void untouchedHooksRoundTripExactly()
    {
        Hooks hooks;
        hooks.pre = {QStringLiteral("a"), QStringLiteral("b")};
        hooks.post = {QStringLiteral("b"), QStringLiteral("a")};
        hooks.hidden = {QStringLiteral("b")};
        HooksEditorWidget widget;
        widget.setHooks(hooks);
        QCOMPARE(widget.hooks().pre, hooks.pre);
        QCOMPARE(widget.hooks().post, hooks.post);
        QCOMPARE(widget.hooks().hidden, hooks.hidden);
        QCOMPARE(widget.totalCount(), 4);
    }

    void oneRowPerCommandAndMovingChangesTheOrder()
    {
        Hooks hooks;
        hooks.pre = {QStringLiteral("a"), QStringLiteral("b")};
        hooks.cleanup = {QStringLiteral("a")};
        HooksEditorWidget widget;
        widget.setHooks(hooks);
        QCOMPARE(widget.rows().size(), 2);
        widget.moveRow(1, 0);
        QCOMPARE(widget.hooks().pre, QStringList({QStringLiteral("b"), QStringLiteral("a")}));
        QCOMPARE(widget.hooks().cleanup, QStringList({QStringLiteral("a")}));
        widget.removeRow(0);
        QCOMPARE(widget.hooks().pre, QStringList({QStringLiteral("a")}));
    }

    void hiddenSurvivesJson()
    {
        Hooks hooks;
        hooks.pre = {QStringLiteral("a")};
        hooks.hidden = {QStringLiteral("a")};
        QCOMPARE(Hooks::fromJson(hooks.toJson()).hidden, hooks.hidden);
    }
};

QTEST_MAIN(TestHooksEditorWidget)
#include "test_hooks_editor_widget.moc"
