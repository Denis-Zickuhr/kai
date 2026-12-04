#include "ui/features/screenshot/stamps.h"

#include <QImage>
#include <QPainter>

#include <memory>

#include "ui/shared/lucide-icons.h"
#include "utils/asset-paths.h"

namespace kai::ui {

QStringList stampNames()
{
    static const QStringList names = [] {
        QStringList all = {
            "check", "x", "circle-check", "circle-x", "circle-alert", "triangle-alert", "info", "circle-help",
            "star", "heart", "thumbs-up", "thumbs-down", "flag", "map-pin", "bug", "lock", "lock-open", "eye",
            "eye-off", "zap", "flame", "sparkles", "bell", "mouse-pointer-click", "pointer", "hand", "arrow-up",
            "arrow-down", "arrow-left", "arrow-right", "keyboard", "terminal", "code", "database", "server",
            "globe", "cloud", "shield-check", "bookmark", "clock", "calendar", "user"};
        QStringList available{kLogoStamp};
        for (const QString &name : all) {
            if (LucideIcons::has(name)) available << name;
        }
        return available;
    }();
    return names;
}

engine::StampPainter makeStampPainter()
{
    auto logo = std::make_shared<QImage>();
    return [logo](QPainter &painter, const QString &name, const QColor &color, const QRectF &rect) {
        if (name != kLogoStamp) {
            LucideIcons::paint(painter, name, color, rect);
            return;
        }
        if (logo->isNull()) {
            const QString dir = utils::assetDir(QStringLiteral("logo"));
            logo->load((dir.isEmpty() ? QStringLiteral("assets/logo") : dir) + QStringLiteral("/kai.png"));
        }
        if (logo->isNull()) return;
        QRectF target(QPointF(), QSizeF(logo->size()).scaled(rect.size(), Qt::KeepAspectRatio));
        target.moveCenter(rect.center());
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(target, *logo);
    };
}

} // namespace kai::ui
