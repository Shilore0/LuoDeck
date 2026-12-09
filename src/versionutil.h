#pragma once

#include <QString>
#include <QStringList>

// 语义版本号比较（支持可选的 "v" 前缀，按 "." 分段比较整数）：
// 返回 > 0 表示 a 比 b 新，< 0 表示 a 比 b 旧，0 表示相等
inline int compareVersions(QString a, QString b)
{
    a = a.trimmed();
    b = b.trimmed();
    if (a.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
        a.remove(0, 1);
    if (b.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
        b.remove(0, 1);

    const QStringList pa = a.split(QLatin1Char('.'));
    const QStringList pb = b.split(QLatin1Char('.'));
    const int n = qMax(pa.size(), pb.size());
    for (int i = 0; i < n; ++i) {
        const int va = i < pa.size() ? pa.at(i).toInt() : 0;
        const int vb = i < pb.size() ? pb.at(i).toInt() : 0;
        if (va != vb)
            return va - vb;
    }
    return 0;
}
