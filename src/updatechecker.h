#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

// 检查 GitHub Releases 最新版本（只做版本查询，不自动下载或安装）
class UpdateChecker : public QObject
{
    Q_OBJECT
public:
    explicit UpdateChecker(QObject *parent = nullptr);

    void check(bool manual = false);

signals:
    void updateAvailable(const QString &version, const QString &url, bool manual);
    void upToDate(const QString &currentVersion, bool manual);
    void failed(const QString &error, bool manual);

private:
    QNetworkAccessManager m_nam;
    bool m_checking = false;
};
