#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// 搜索索引与超级模糊打分排序（纯逻辑，不依赖界面与配置）
struct SearchEntry {
    QString id;
    QString name;
    QString path;
    QString args;
    QString group;

    QString nameKey;
    QString nameLower;
    QString initials;
    QString mixed;
    QStringList nameWords;

    QString fileOrig;
    QString fileKey;
    QString fileLower;
    QString fileInitials;
    QString fileMixed;
    QStringList fileWords;

    QString groupKey;
    QString groupLower;
    QString groupInitials;
    QString groupMixed;

    QString pathOrig;
    QString pathKey;
};

SearchEntry makeSearchEntry(const QString &id, const QString &name, const QString &path,
                            const QString &args, const QString &group);

QString normalizeQuery(const QString &query);

// 0 表示不匹配；分数越高排越前（支持多关键词空格 AND）
int matchScore(const SearchEntry &entry, const QString &rawQuery);

QVector<int> rankEntries(const QVector<SearchEntry> &entries, const QString &query,
                         int limit = 50);
