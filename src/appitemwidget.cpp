#include "appitemwidget.h"

#include "iconprovider.h"
#include "metrics.h"
#include "theme.h"

#include <QPainter>

AppItemWidget::AppItemWidget(const QString &id, const QString &name, const QString &path,
                             QWidget *parent)
    : ItemWidget(id, parent)
    , m_name(name)
    , m_path(path)
    , m_icon(IconProvider::instance().iconOrRequest(path))
{
    setFixedSize(Metrics::kCellW, Metrics::kCellH);
    setToolTip(path);

    connect(&IconProvider::instance(), &IconProvider::iconReady, this,
            [this](const QString &p) {
                if (p == m_path) {
                    m_icon = IconProvider::instance().iconOrRequest(m_path);
                    update();
                }
            });
}

void AppItemWidget::setDisplayName(const QString &name)
{
    if (m_name == name)
        return;
    m_name = name;
    update();
}

void AppItemWidget::setPath(const QString &path)
{
    if (m_path == path)
        return;
    m_path = path;
    setToolTip(path);
    m_icon = IconProvider::instance().iconOrRequest(path);
    update();
}

void AppItemWidget::updateFrom(const QString &name, const QString &path)
{
    if (m_name != name)
        setDisplayName(name);
    if (m_path != path)
        setPath(path);
}

void AppItemWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const Theme &th = Theme::instance();
    const QRect cell = rect().adjusted(1, 1, -1, -1);

    if (underMouse()) {
        QColor bg = th.color("surfaceHover");
        bg.setAlpha(190);
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawRoundedRect(cell, 8, 8);
    }

    const int side = Metrics::kIconSize;
    const QRect iconRect(cell.center().x() - side / 2, cell.top() + Metrics::kIconTop,
                         side, side);
    if (!m_icon.isNull()) {
        const qreal dpr = devicePixelRatioF();
        QPixmap pm = m_icon.pixmap(QSize(side, side) * dpr);
        if (!pm.isNull()) {
            pm.setDevicePixelRatio(dpr);
            p.drawPixmap(iconRect, pm);
        }
    } else {
        // 后台还在取图标时先画个淡色占位方块
        QColor placeholder = th.color("surfaceHover");
        placeholder.setAlpha(120);
        p.setPen(Qt::NoPen);
        p.setBrush(placeholder);
        p.drawRoundedRect(iconRect, 8, 8);
    }

    QFont f = font();
    f.setPixelSize(11);
    p.setFont(f);
    p.setPen(th.color("text"));
    const QRect textRect(cell.left() + 2, cell.bottom() - 20, cell.width() - 4, 18);
    const QFontMetrics fm(f);
    p.drawText(textRect, Qt::AlignCenter,
               fm.elidedText(m_name, Qt::ElideRight, textRect.width()));

    paintHighlight(p, 8);
}
