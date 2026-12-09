#include "updatechecker.h"

#include "version.h"
#include "versionutil.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

UpdateChecker::UpdateChecker(QObject *parent)
    : QObject(parent)
{
}

void UpdateChecker::check(bool manual)
{
    if (m_checking)
        return;
    m_checking = true;

    QNetworkRequest req(
        QUrl(QStringLiteral("https://api.github.com/repos/Shilore0/LuoDeck/releases/latest")));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("LuoDeck/" LUODECK_VERSION));
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setTransferTimeout(10000);

    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, manual] {
        m_checking = false;

        if (reply->error() != QNetworkReply::NoError) {
            emit failed(reply->errorString(), manual);
            reply->deleteLater();
            return;
        }

        const QByteArray raw = reply->readAll();
        reply->deleteLater();

        const QJsonDocument doc = QJsonDocument::fromJson(raw);
        if (!doc.isObject()) {
            emit failed(QStringLiteral("Invalid JSON response"), manual);
            return;
        }

        const QJsonObject obj = doc.object();
        QString ver = obj.value(QStringLiteral("tag_name")).toString().trimmed();
        if (ver.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
            ver.remove(0, 1);
        if (ver.isEmpty()) {
            emit failed(QStringLiteral("Missing tag_name"), manual);
            return;
        }

        QString url = obj.value(QStringLiteral("html_url")).toString().trimmed();
        if (url.isEmpty())
            url = QStringLiteral("https://github.com/Shilore0/LuoDeck/releases/latest");

        if (compareVersions(ver, QStringLiteral(LUODECK_VERSION)) > 0)
            emit updateAvailable(ver, url, manual);
        else
            emit upToDate(QStringLiteral(LUODECK_VERSION), manual);
    });
}
