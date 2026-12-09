#pragma once

#include <QVector>
#include <QWidget>

#include "searchindex.h"

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;

// 面板内打字搜索浮层：覆盖整个主面板，支持名称与拼音首字母匹配
class SearchOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit SearchOverlay(QWidget *parent = nullptr);

    void open(const QString &initialText = QString());
    void dismiss();
    bool isActive() const { return isVisible(); }

    void retranslateUi();

signals:
    void launchRequested(const QString &path, const QString &args, bool admin);
    void dismissed();

protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void rebuildIndex();
    void refresh();
    void moveSelection(int delta);
    void launchItem(QListWidgetItem *item, bool admin);

    QLineEdit *m_input = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_hint = nullptr;
    QVector<SearchEntry> m_entries;
};
