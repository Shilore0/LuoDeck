#include "searchoverlay.h"

#include "appconfig.h"
#include "i18n.h"
#include "iconprovider.h"
#include "theme.h"

#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QSet>
#include <QVBoxLayout>

namespace {

QString groupLabelFor(const LayoutItem &group)
{
    if (group.isDesktopFrame())
        return I18n::instance().t("group.desktop");
    if (group.isStartMenuFrame())
        return I18n::instance().t("group.startmenu");
    return group.name;
}

} // namespace

SearchOverlay::SearchOverlay(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground, true);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 12, 12, 12);
    outer->setSpacing(8);

    m_input = new QLineEdit(this);
    m_input->setClearButtonEnabled(true);
    m_input->installEventFilter(this);
    connect(m_input, &QLineEdit::textChanged, this, [this] { refresh(); });
    outer->addWidget(m_input);

    m_list = new QListWidget(this);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setIconSize(QSize(28, 28));
    m_list->setUniformItemSizes(true);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        const bool admin = (QGuiApplication::keyboardModifiers() & Qt::ControlModifier) != 0;
        launchItem(item, admin);
    });
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        const bool admin = (QGuiApplication::keyboardModifiers() & Qt::ControlModifier) != 0;
        launchItem(item, admin);
    });
    outer->addWidget(m_list, 1);

    m_hint = new QLabel(this);
    QFont hf = m_hint->font();
    hf.setPixelSize(11);
    m_hint->setFont(hf);
    outer->addWidget(m_hint);

    connect(&IconProvider::instance(), &IconProvider::iconReady, this,
            [this](const QString &path) {
                if (!isVisible())
                    return;
                for (int i = 0; i < m_list->count(); ++i) {
                    QListWidgetItem *it = m_list->item(i);
                    if (!it || !(it->flags() & Qt::ItemIsEnabled))
                        continue;
                    if (it->data(Qt::ToolTipRole).toString() == path && it->icon().isNull())
                        it->setIcon(IconProvider::instance().iconOrRequest(path));
                }
            });

    retranslateUi();
}

void SearchOverlay::retranslateUi()
{
    m_input->setPlaceholderText(I18n::instance().t("search.placeholder"));
    m_hint->setText(I18n::instance().t("search.hint"));
    m_hint->setStyleSheet(QStringLiteral("color: %1; background: transparent;")
                              .arg(Theme::instance().color("textMuted").name(QColor::HexRgb)));
}

void SearchOverlay::open(const QString &initialText)
{
    retranslateUi();
    rebuildIndex();
    show();
    raise();
    m_input->setText(initialText);
    m_input->setFocus();
    m_input->end(false);
    refresh();
}

void SearchOverlay::dismiss()
{
    if (!isVisible())
        return;
    hide();
    m_input->clear();
    m_list->clear();
    emit dismissed();
}

void SearchOverlay::rebuildIndex()
{
    m_entries.clear();
    const AppConfig &cfg = AppConfig::instance();
    QSet<QString> seen;

    auto appendUnique = [&](const LayoutItem &item, const QString &group) {
        const QString key = item.path.toLower() + QLatin1Char('\n') + item.args;
        if (seen.contains(key))
            return;
        seen.insert(key);
        m_entries.append(makeSearchEntry(item.id, item.name, item.path, item.args, group));
    };

    for (const LayoutItem &item : cfg.items()) {
        if (cfg.isHiddenItem(item))
            continue;
        if (item.isGroup()) {
            const QString grp = groupLabelFor(item);
            for (const LayoutItem &child : item.children)
                appendUnique(child, grp);
        } else {
            appendUnique(item, QString());
        }
    }
}

void SearchOverlay::refresh()
{
    m_list->clear();
    const QString text = m_input->text();

    QVector<int> indices;
    if (normalizeQuery(text).isEmpty()) {
        const int cap = qMin(50, m_entries.size());
        indices.reserve(cap);
        for (int i = 0; i < cap; ++i)
            indices.append(i);
    } else {
        indices = rankEntries(m_entries, text, 50);
    }

    if (indices.isEmpty()) {
        auto *empty = new QListWidgetItem(I18n::instance().t("search.no_match"), m_list);
        empty->setFlags(Qt::NoItemFlags);
        return;
    }

    for (int idx : indices) {
        const SearchEntry &e = m_entries.at(idx);
        QString label = e.name;
        if (!e.fileOrig.isEmpty()
            && e.fileOrig.compare(e.name, Qt::CaseInsensitive) != 0
            && QFileInfo(e.name).completeBaseName().compare(e.fileOrig, Qt::CaseInsensitive)
                   != 0) {
            label = QStringLiteral("%1 (%2)").arg(e.name, e.fileOrig);
        }
        if (!e.group.isEmpty())
            label += QStringLiteral("  ·  %1").arg(e.group);
        auto *item = new QListWidgetItem(label, m_list);
        item->setData(Qt::ToolTipRole, e.path);
        item->setData(Qt::UserRole, idx);
        const QIcon ico = IconProvider::instance().iconOrRequest(e.path);
        if (!ico.isNull())
            item->setIcon(ico);
    }

    m_list->setCurrentRow(0);
}

void SearchOverlay::moveSelection(int delta)
{
    const int count = m_list->count();
    if (count == 0)
        return;
    const QListWidgetItem *first = m_list->item(0);
    if (!first || !(first->flags() & Qt::ItemIsEnabled))
        return;

    int cur = m_list->currentRow();
    if (cur < 0)
        cur = 0;
    const int next = qBound(0, cur + delta, count - 1);
    m_list->setCurrentRow(next);
}

void SearchOverlay::launchItem(QListWidgetItem *item, bool admin)
{
    if (!item || !(item->flags() & Qt::ItemIsEnabled))
        return;
    const QVariant var = item->data(Qt::UserRole);
    if (!var.isValid())
        return;
    const int idx = var.toInt();
    if (idx < 0 || idx >= m_entries.size())
        return;

    const SearchEntry entry = m_entries.at(idx);
    emit launchRequested(entry.path, entry.args, admin);
}

void SearchOverlay::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const Theme &th = Theme::instance();
    QColor bg = th.color("window");
    bg.setAlpha(255);
    QColor border = th.color("border");
    border.setAlpha(140);

    p.setPen(QPen(border, 1));
    p.setBrush(bg);
    p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), th.radius(), th.radius());
}

bool SearchOverlay::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == m_input && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        switch (ke->key()) {
        case Qt::Key_Down:
            moveSelection(1);
            return true;
        case Qt::Key_Up:
            moveSelection(-1);
            return true;
        case Qt::Key_PageDown:
            moveSelection(5);
            return true;
        case Qt::Key_PageUp:
            moveSelection(-5);
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter: {
            const bool admin = (ke->modifiers() & Qt::ControlModifier) != 0;
            launchItem(m_list->currentItem(), admin);
            return true;
        }
        case Qt::Key_Escape:
            dismiss();
            return true;
        default:
            break;
        }
    }
    return QWidget::eventFilter(obj, event);
}
