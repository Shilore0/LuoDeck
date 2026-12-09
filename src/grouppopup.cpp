#include "grouppopup.h"

#include "iconprovider.h"
#include "icontile.h"
#include "i18n.h"
#include "launcher.h"
#include "metrics.h"
#include "searchindex.h"
#include "theme.h"

#include <QApplication>
#include <QEvent>
#include <QCursor>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QScreen>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

namespace {

constexpr int kMaxVisibleRows = 8; // 超过这么多行就出滚动条

QString popupTitle(const LayoutItem &group)
{
    if (group.isDesktopFrame())
        return I18n::instance().t("group.desktop");
    if (group.isStartMenuFrame())
        return I18n::instance().t("group.startmenu");
    return group.name;
}

} // namespace

GroupPopup::GroupPopup(const LayoutItem &group, QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                         | Qt::NoDropShadowWindowHint)
    , m_group(group)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_DeleteOnClose, true);
    setFocusPolicy(Qt::StrongFocus);

    m_allowAutoClose = false;
    QTimer::singleShot(400, this, [this] { m_allowAutoClose = true; });
}

void GroupPopup::buildUi()
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(Metrics::kGroupPad + 3, Metrics::kGroupPad + 2,
                              Metrics::kGroupPad + 3, Metrics::kGroupPad + 4);
    outer->setSpacing(4);

    auto *title = new QLabel(popupTitle(m_group), this);
    QFont tf = title->font();
    tf.setPixelSize(12);
    tf.setBold(true);
    title->setFont(tf);
    title->setStyleSheet(QString("color: %1; padding-left: 2px;")
                             .arg(Theme::instance().color("textMuted").name(QColor::HexRgb)));
    outer->addWidget(title);

    // 项多了给个搜索框：开始菜单一进来就是上百项，没搜索基本没法用
    if (m_group.children.size() > 8) {
        m_search = new QLineEdit(this);
        m_search->setPlaceholderText(I18n::instance().t("popup.search"));
        m_search->setClearButtonEnabled(true);
        m_search->installEventFilter(this);
        connect(m_search, &QLineEdit::textChanged, this,
                [this](const QString &text) { populate(text); });
        outer->addWidget(m_search);
    }

    m_gridHost = new QWidget(this);
    m_grid = new QGridLayout(m_gridHost);
    m_grid->setContentsMargins(0, 2, 0, 0);
    m_grid->setHorizontalSpacing(Metrics::kGroupGap);
    m_grid->setVerticalSpacing(Metrics::kGroupGap);

    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setWidget(m_gridHost);
    m_scroll->viewport()->setAutoFillBackground(false);
    m_scroll->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget"
                            " { background: transparent; }");
    outer->addWidget(m_scroll);
}

void GroupPopup::populate(const QString &filter)
{
    // 清掉旧图标
    while (QLayoutItem *item = m_grid->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }
    m_tiles.clear();
    m_tileChildIds.clear();
    m_kbIndex = -1;
    m_dragTileIndex = -1;
    m_dropTileIndex = -1;

    const QString needle = filter.trimmed();
    const int cols = qBound(1, m_group.cols, 6);
    m_cols = cols;

    QVector<int> order;
    if (needle.isEmpty()) {
        order.reserve(m_group.children.size());
        for (int i = 0; i < m_group.children.size(); ++i)
            order.append(i);
    } else {
        QVector<SearchEntry> entries;
        entries.reserve(m_group.children.size());
        for (const LayoutItem &child : m_group.children) {
            entries.append(makeSearchEntry(child.id, child.name, child.path, child.args,
                                           QString()));
        }
        order = rankEntries(entries, needle, 0);
    }

    int shown = 0;
    for (int idx : order) {
        const LayoutItem &child = m_group.children.at(idx);

        auto *tile = new IconTile(m_gridHost);
        tile->setLabel(child.name);
        tile->setPath(child.path);
        loadIconAsync(tile, child.path, shown * 6);

        const QString path = child.path;
        const QString childArgs = child.args;
        const QString childId = child.id;
        connect(tile, &IconTile::clicked, this, [this, path, childArgs] {
            emit childLaunchRequested(path, childArgs);
            close();
        });

        connect(tile, &IconTile::contextRequested, this,
                [this, path, childArgs](const QPoint &globalPos) {
                    // 弹 QMenu 会让本窗口失去激活，而这边默认"失活就关"，
                    // 开菜单期间先自己把自动关闭按住
                    const bool wasAllowed = m_allowAutoClose;
                    m_allowAutoClose = false;

                    // 动作先记下来，等 exec() 返回后再启动 / 关窗：
                    // 在菜单的嵌套事件循环里 close()，弹层会在循环里被 deleteLater 掉，
                    // 连同还在执行 exec 的菜单一起销毁，很容易炸
                    int chosenAction = 0; // 0 = 什么都没选，1 = 打开，2 = 提权
                    {
                        QMenu menu(this);
                        QAction *openAct = menu.addAction(I18n::instance().t("item.open"));
                        QAction *adminAct =
                            menu.addAction(I18n::instance().t("item.run_as_admin"));
                        menu.addAction(I18n::instance().t("item.reveal"), this, [path] {
                            Launcher::revealInExplorer(path);
                        });

                        QAction *picked = menu.exec(globalPos);
                        if (picked == openAct)
                            chosenAction = 1;
                        else if (picked == adminAct)
                            chosenAction = 2;
                    }

                    m_allowAutoClose = wasAllowed;

                    if (chosenAction == 1) {
                        emit childLaunchRequested(path, childArgs);
                        close();
                    } else if (chosenAction == 2) {
                        emit childAdminLaunchRequested(path, childArgs);
                        close();
                    }
                });

        // 弹层里也能整理顺序；只改显示顺序，不动磁盘上的文件
        {
            const int tileIndex = shown;
            connect(tile, &IconTile::dragMoved, this,
                    [this, tileIndex](const QPoint &, const QPoint &currentGlobal) {
                        m_dragTileIndex = tileIndex;
                        setDropIndex(tileIndexAt(mapFromGlobal(currentGlobal)));
                    });
            connect(tile, &IconTile::dragEnded, this, [this] { finishTileDrag(); });
        }

        m_grid->addWidget(tile, shown / cols, shown % cols);
        m_tiles.append(tile);
        m_tileChildIds.append(childId);
        ++shown;
    }

    if (shown == 0) {
        auto *empty = new QLabel(needle.isEmpty() ? I18n::instance().t("popup.empty")
                                                  : I18n::instance().t("popup.no_match"),
                                 m_gridHost);
        empty->setStyleSheet(QString("color: %1; padding: 10px;")
                                 .arg(Theme::instance().color("textMuted").name(QColor::HexRgb)));
        m_grid->addWidget(empty, 0, 0);
        ++shown;
    }

    // 高度：内容少就贴着内容，多了固定高度出滚动条
    const int rows = (shown + cols - 1) / cols;
    const int rowPx = Metrics::kGroupCellH + Metrics::kGroupGap;
    const int contentH = rows * rowPx + 6;

    QScreen *screen = QGuiApplication::screenAt(m_anchor);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
    const int maxH = qMax(200, qMin(avail.height() - 180, kMaxVisibleRows * rowPx + 6));

    m_scroll->setFixedHeight(qBound(rowPx, contentH, maxH));
    m_scroll->setFixedWidth(cols * (Metrics::kGroupCellW + Metrics::kGroupGap) + 2);

    relayoutToContent(m_anchor);

    if (!needle.isEmpty() && !m_tileChildIds.isEmpty())
        setKeyboardIndex(0);
}

void GroupPopup::setKeyboardIndex(int index)
{
    if (index < -1 || index >= m_tiles.size())
        index = -1;
    if (m_kbIndex == index)
        return;

    if (m_kbIndex >= 0 && m_kbIndex < m_tiles.size())
        m_tiles.at(m_kbIndex)->setKeyboardFocus(false);
    m_kbIndex = index;
    if (m_kbIndex >= 0 && m_kbIndex < m_tiles.size()) {
        m_tiles.at(m_kbIndex)->setKeyboardFocus(true);
        if (m_scroll)
            m_scroll->ensureWidgetVisible(m_tiles.at(m_kbIndex));
    }
}

int GroupPopup::tileIndexAt(const QPoint &localPos) const
{
    for (int i = 0; i < m_tiles.size(); ++i) {
        if (m_tiles.at(i)->geometry().contains(localPos))
            return i;
    }
    return -1;
}

void GroupPopup::setDropIndex(int index)
{
    if (index == m_dragTileIndex)
        index = -1;
    if (index == m_dropTileIndex)
        return;

    if (m_dropTileIndex >= 0 && m_dropTileIndex < m_tiles.size())
        m_tiles.at(m_dropTileIndex)->setDropTarget(false);
    m_dropTileIndex = index;
    if (m_dropTileIndex >= 0 && m_dropTileIndex < m_tiles.size())
        m_tiles.at(m_dropTileIndex)->setDropTarget(true);
}

void GroupPopup::finishTileDrag()
{
    const int from = m_dragTileIndex;
    m_dragTileIndex = -1;
    setDropIndex(-1);
    if (from < 0 || from >= m_tileChildIds.size())
        return;

    const int to = tileIndexAt(mapFromGlobal(QCursor::pos()));
    if (to < 0 || to == from || to >= m_tileChildIds.size())
        return;

    const QString fromId = m_tileChildIds.at(from);
    const QString toId = m_tileChildIds.at(to);

    const LayoutItem *group = AppConfig::instance().findById(m_group.id);
    if (!group)
        return;

    int fromChild = -1;
    int toChild = -1;
    for (int i = 0; i < group->children.size(); ++i) {
        if (group->children.at(i).id == fromId)
            fromChild = i;
        if (group->children.at(i).id == toId)
            toChild = i;
    }
    if (fromChild < 0 || toChild < 0 || fromChild == toChild)
        return;

    if (!AppConfig::instance().moveChildToIndex(m_group.id, fromChild, toChild))
        return;

    if (const LayoutItem *updated = AppConfig::instance().findById(m_group.id))
        m_group = *updated;

    // 顺序变了就地重排弹层（保持打开），不用关掉重开
    populate(m_search ? m_search->text() : QString());
}

void GroupPopup::relayoutToContent(const QPoint &globalPos)
{
    adjustSize();

    QScreen *screen = QGuiApplication::screenAt(globalPos);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);

    int x = globalPos.x() - width() / 2;
    int y = globalPos.y() - height() / 2;
    x = qBound(avail.left() + 8, x, qMax(avail.left() + 8, avail.right() - width() - 8));
    y = qBound(avail.top() + 8, y, qMax(avail.top() + 8, avail.bottom() - height() - 8));

    move(x, y);
}

void GroupPopup::popupAt(const QPoint &globalPos)
{
    m_anchor = globalPos;
    buildUi();
    populate(QString());

    show();
    raise();
    activateWindow();
    if (m_search)
        m_search->setFocus();
    else
        setFocus();
}

void GroupPopup::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const Theme &th = Theme::instance();
    QColor bg = th.color("surface");
    bg.setAlpha(248);
    QColor border = th.color("border");
    border.setAlpha(170);

    p.setPen(QPen(border, 1));
    p.setBrush(bg);
    p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 8, 8);
}

void GroupPopup::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    if (event->key() == Qt::Key_F5) {
        emit arrangeRequested();
        close();
        return;
    }
    if (!m_tiles.isEmpty()) {
        switch (event->key()) {
        case Qt::Key_Left:
            setKeyboardIndex(m_kbIndex < 0 ? 0 : qMax(0, m_kbIndex - 1));
            return;
        case Qt::Key_Right:
            setKeyboardIndex(m_kbIndex < 0 ? 0 : qMin(m_tiles.size() - 1, m_kbIndex + 1));
            return;
        case Qt::Key_Down:
            setKeyboardIndex(m_kbIndex < 0 ? 0 : qMin(m_tiles.size() - 1, m_kbIndex + m_cols));
            return;
        case Qt::Key_Up:
            if (m_kbIndex >= 0 && m_kbIndex < m_cols && m_search) {
                setKeyboardIndex(-1);
                m_search->setFocus();
            } else {
                setKeyboardIndex(m_kbIndex < 0 ? 0 : qMax(0, m_kbIndex - m_cols));
            }
            return;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (m_kbIndex >= 0 && m_kbIndex < m_tiles.size()) {
                emit m_tiles.at(m_kbIndex)->clicked();
                return;
            }
            break;
        default:
            break;
        }
    }
    QWidget::keyPressEvent(event);
}

bool GroupPopup::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == m_search && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Down && !m_tiles.isEmpty()) {
            setKeyboardIndex(0);
            setFocus();
            return true;
        }
        if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) && !m_tiles.isEmpty()) {
            const int idx = (m_kbIndex >= 0 && m_kbIndex < m_tiles.size()) ? m_kbIndex : 0;
            emit m_tiles.at(idx)->clicked();
            return true;
        }
    }
    return QWidget::eventFilter(obj, event);
}

bool GroupPopup::event(QEvent *event)
{
    if (event->type() == QEvent::WindowDeactivate && m_allowAutoClose) {
        // 右键菜单 / 对话框开着时不算"用户离开了弹层"，否则菜单一弹出来弹层就没了
        if (QApplication::activePopupWidget() || QApplication::activeModalWidget())
            return QWidget::event(event);
        close();
        return true;
    }
    return QWidget::event(event);
}
