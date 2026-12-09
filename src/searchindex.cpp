#include "searchindex.h"

#include "pinyin.h"

#include <QFileInfo>
#include <QSet>
#include <QStringView>

#include <algorithm>

namespace {

bool isCjkChar(QChar c)
{
    const ushort u = c.unicode();
    return u >= 0x4E00 && u <= 0x9FA5;
}

bool isSeparatorChar(QChar c)
{
    if (c.isSpace())
        return true;
    return !c.isLetterOrNumber() && !isCjkChar(c);
}

bool isWordBoundaryAt(const QString &orig, int pos)
{
    if (pos <= 0 || pos >= orig.size())
        return pos == 0;
    const QChar prev = orig.at(pos - 1);
    const QChar cur = orig.at(pos);
    if (isSeparatorChar(prev))
        return true;
    if (prev.isLower() && cur.isUpper())
        return true;
    if (prev.isDigit() != cur.isDigit())
        return true;
    return false;
}

// 按分隔符、驼峰大小写转换、数字与非数字边界、ASCII/CJK 边界切出小写词列表（长度 >= 2，去重）
QStringList extractWords(const QString &orig)
{
    QStringList words;
    QSet<QString> seen;
    QString current;

    auto flushWord = [&] {
        if (current.size() >= 2) {
            const QString low = current.toLower();
            if (!seen.contains(low)) {
                seen.insert(low);
                words.append(low);
            }
        }
        current.clear();
    };

    for (int i = 0; i < orig.size(); ++i) {
        const QChar c = orig.at(i);
        if (isSeparatorChar(c)) {
            flushWord();
            continue;
        }
        if (!current.isEmpty()) {
            const QChar prev = orig.at(i - 1);
            const bool camel = prev.isLower() && c.isUpper();
            const bool digitSwitch = prev.isDigit() != c.isDigit();
            const bool scriptSwitch = isCjkChar(prev) != isCjkChar(c);
            if (camel || digitSwitch || scriptSwitch)
                flushWord();
        }
        current.append(c);
    }
    flushWord();
    return words;
}

QString extractMeaningfulPath(const QString &path, QString *outOrig)
{
    if (path.startsWith(QLatin1String("shell:"), Qt::CaseInsensitive))
        return QString();

    static const QSet<QString> kStopDirs = {
        QStringLiteral("users"),
        QStringLiteral("appdata"),
        QStringLiteral("roaming"),
        QStringLiteral("local"),
        QStringLiteral("programdata"),
        QStringLiteral("program files"),
        QStringLiteral("program files (x86)"),
        QStringLiteral("microsoft"),
        QStringLiteral("windows"),
        QStringLiteral("start menu"),
        QStringLiteral("programs"),
        QStringLiteral("desktop"),
        QStringLiteral("startup"),
        QStringLiteral("bin"),
        QStringLiteral("application"),
        QStringLiteral("cn"),
        QStringLiteral("en"),
    };

    const QString dirPath = QFileInfo(path).path();
    if (dirPath.isEmpty() || dirPath == QLatin1String("."))
        return QString();

    const QStringList rawParts = dirPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList kept;
    for (const QString &rawPart : rawParts) {
        const QStringList subParts = rawPart.split(QLatin1Char('\\'), Qt::SkipEmptyParts);
        for (const QString &part : subParts) {
            if (part.endsWith(QLatin1Char(':')))
                continue;
            const QString low = part.toLower();
            if (kStopDirs.contains(low))
                continue;
            kept.append(part);
        }
    }

    if (kept.isEmpty())
        return QString();

    const int start = qMax(0, kept.size() - 2);
    const QStringList tail = kept.mid(start);
    if (outOrig)
        *outOrig = tail.join(QLatin1Char(' '));
    return tail.join(QLatin1Char(' ')).toLower();
}

bool containsAtBoundary(const QString &lower, const QString &orig, const QString &needle)
{
    int pos = lower.indexOf(needle);
    while (pos >= 0) {
        if (isWordBoundaryAt(orig, pos))
            return true;
        pos = lower.indexOf(needle, pos + 1);
    }
    return false;
}

// 有序子序列模糊打分，命中返回 [440, 680]，否则返回 0
int fuzzySubsequenceScore(const QString &hayLower, const QString &hayOrig, const QString &needle)
{
    const int m = needle.size();
    if (m == 0 || hayLower.isEmpty())
        return 0;

    if (m > 32)
        return hayLower.contains(needle) ? 560 : 0;

    const int n = qMin(hayLower.size(), 128);

    // 先做 O(n) 子序列快速判定
    int matched = 0;
    for (int j = 0; j < n && matched < m; ++j) {
        if (hayLower.at(j) == needle.at(matched))
            ++matched;
    }
    if (matched < m)
        return 0;

    QVector<bool> isBoundary(n, false);
    for (int j = 0; j < n; ++j)
        isBoundary[j] = isWordBoundaryAt(hayOrig, j);

    constexpr int kNegInf = -1000000;
    QVector<int> prevRow(n, kNegInf);
    QVector<int> curRow(n, kNegInf);

    const QChar firstCh = needle.at(0);
    for (int j = 0; j < n; ++j) {
        if (hayLower.at(j) == firstCh) {
            const int bonus = (j == 0) ? 25 : (isBoundary.at(j) ? 20 : 0);
            curRow[j] = 10 + bonus - qMin(j, 15);
        }
    }

    for (int i = 1; i < m; ++i) {
        std::swap(prevRow, curRow);
        std::fill(curRow.begin(), curRow.end(), kNegInf);

        const QChar ch = needle.at(i);
        int maxPrevPlus2k = kNegInf;
        for (int j = 0; j < n; ++j) {
            if (j >= 2 && prevRow.at(j - 2) > kNegInf)
                maxPrevPlus2k = qMax(maxPrevPlus2k, prevRow.at(j - 2) + 2 * (j - 2));

            if (hayLower.at(j) != ch)
                continue;

            int best = kNegInf;
            if (j >= 1 && prevRow.at(j - 1) > kNegInf) {
                const int bBonus = isBoundary.at(j) ? 10 : 0;
                best = qMax(best, prevRow.at(j - 1) + 28 + bBonus);
            }
            if (maxPrevPlus2k > kNegInf) {
                const int bBonus = isBoundary.at(j) ? 20 : 0;
                best = qMax(best, maxPrevPlus2k - 2 * (j - 1) + 10 + bBonus);
            }
            curRow[j] = best;
        }
    }

    int bestRaw = kNegInf;
    for (int j = 0; j < n; ++j)
        bestRaw = qMax(bestRaw, curRow.at(j));
    if (bestRaw <= kNegInf / 2)
        return 0;

    const int avg = bestRaw / m;
    return qBound(440, 480 + avg * 6 - qMin(n - m, 30), 680);
}

// 含相邻换位的编辑距离（OSA / Damerau-Levenshtein），超过 maxDist 提前剪枝返回 maxDist + 1
int damerauDistance(QStringView a, QStringView b, int maxDist)
{
    const int la = a.size();
    const int lb = b.size();
    if (qAbs(la - lb) > maxDist)
        return maxDist + 1;
    if (la == 0)
        return lb;
    if (lb == 0)
        return la;

    QVector<int> prevPrev(lb + 1, 0);
    QVector<int> prev(lb + 1, 0);
    QVector<int> curr(lb + 1, 0);

    for (int j = 0; j <= lb; ++j)
        prev[j] = j;

    for (int i = 1; i <= la; ++i) {
        curr[0] = i;
        int rowMin = curr[0];
        const QChar ca = a.at(i - 1);

        for (int j = 1; j <= lb; ++j) {
            const QChar cb = b.at(j - 1);
            const int cost = (ca == cb) ? 0 : 1;
            int d = qMin(prev[j] + 1, qMin(curr[j - 1] + 1, prev[j - 1] + cost));
            if (i > 1 && j > 1 && ca == b.at(j - 2) && a.at(i - 2) == cb)
                d = qMin(d, prevPrev[j - 2] + 1);
            curr[j] = d;
            if (d < rowMin)
                rowMin = d;
        }

        if (rowMin > maxDist)
            return maxDist + 1;

        std::swap(prevPrev, prev);
        std::swap(prev, curr);
    }

    return prev[lb] <= maxDist ? prev[lb] : (maxDist + 1);
}

int typoScore(const QString &needle, const QString &fullKey, const QStringList &words)
{
    if (needle.size() < 3)
        return 0;

    const int maxDist = (needle.size() >= 7) ? 2 : 1;
    int best = 0;

    auto checkCand = [&](const QString &cand) {
        if (cand.isEmpty())
            return;
        const int d = damerauDistance(needle, cand, maxDist);
        if (d <= maxDist)
            best = qMax(best, d == 1 ? 340 : 250);

        if (needle.size() >= 4 && cand.size() >= needle.size()) {
            const int pd = damerauDistance(needle, QStringView(cand).left(needle.size()), 1);
            if (pd <= 1)
                best = qMax(best, 310);
        }
    };

    checkCand(fullKey);
    for (const QString &w : words)
        checkCand(w);
    return best;
}

int scoreField(const QString &t, const QString &key, const QString &orig, const QString &lower,
               const QString &initials, const QString &mixed, const QStringList &words,
               bool allowTypo)
{
    if (key.isEmpty() && lower.isEmpty())
        return 0;

    if (key == t)
        return 1000;
    if (key.startsWith(t))
        return 920;
    if (initials == t)
        return 910;
    if (initials.startsWith(t))
        return 870;
    if (mixed.startsWith(t))
        return 850;
    if (key.contains(t)) {
        const int bonus = containsAtBoundary(lower, orig, t) ? 25 : 0;
        return 780 + bonus;
    }
    if (initials.contains(t) || mixed.contains(t))
        return 710;

    int bestFuzzy = fuzzySubsequenceScore(lower, orig, t);
    if (!mixed.isEmpty()) {
        const int mScore = fuzzySubsequenceScore(mixed, mixed, t);
        if (mScore > 0)
            bestFuzzy = qMax(bestFuzzy, mScore - 10);
    }
    if (bestFuzzy > 0)
        return bestFuzzy;

    if (allowTypo)
        return typoScore(t, key, words);
    return 0;
}

int scoreSingleToken(const SearchEntry &e, const QString &t)
{
    if (t.isEmpty())
        return 0;

    int best = scoreField(t, e.nameKey, e.name, e.nameLower, e.initials, e.mixed, e.nameWords,
                          true);

    if (!e.fileKey.isEmpty()) {
        const int fs = scoreField(t, e.fileKey, e.fileOrig, e.fileLower, e.fileInitials,
                                  e.fileMixed, e.fileWords, true);
        if (fs > 0)
            best = qMax(best, qRound(fs * 0.88));
    }

    if (!e.groupKey.isEmpty()) {
        const int gs = scoreField(t, e.groupKey, e.group, e.groupLower, e.groupInitials,
                                  e.groupMixed, {}, false);
        if (gs > 0)
            best = qMax(best, qRound(gs * 0.62));
    }

    if (!e.pathKey.isEmpty()) {
        int ps = 0;
        if (e.pathKey.contains(t)) {
            const int bonus = containsAtBoundary(e.pathKey, e.pathOrig, t) ? 25 : 0;
            ps = 780 + bonus;
        } else {
            ps = fuzzySubsequenceScore(e.pathKey, e.pathOrig, t);
        }
        if (ps > 0)
            best = qMax(best, qRound(ps * 0.48));
    }

    return best;
}

} // namespace

QString normalizeQuery(const QString &query)
{
    QString out;
    out.reserve(query.size());
    for (const QChar c : query) {
        if (!c.isSpace())
            out.append(c.toLower());
    }
    return out;
}

SearchEntry makeSearchEntry(const QString &id, const QString &name, const QString &path,
                            const QString &args, const QString &group)
{
    SearchEntry e;
    e.id = id;
    e.name = name;
    e.path = path;
    e.args = args;
    e.group = group;

    e.nameKey = normalizeQuery(name);
    e.nameLower = name.toLower();
    e.initials = Pinyin::initials(name);
    e.mixed = Pinyin::mixed(name);
    e.nameWords = extractWords(name);

    if (!path.startsWith(QLatin1String("shell:"), Qt::CaseInsensitive)) {
        e.fileOrig = QFileInfo(path).completeBaseName();
        e.fileKey = normalizeQuery(e.fileOrig);
        e.fileLower = e.fileOrig.toLower();
        e.fileInitials = Pinyin::initials(e.fileOrig);
        e.fileMixed = Pinyin::mixed(e.fileOrig);
        e.fileWords = extractWords(e.fileOrig);
    }

    if (!group.isEmpty()) {
        e.groupKey = normalizeQuery(group);
        e.groupLower = group.toLower();
        e.groupInitials = Pinyin::initials(group);
        e.groupMixed = Pinyin::mixed(group);
    }

    e.pathKey = extractMeaningfulPath(path, &e.pathOrig);
    return e;
}

int matchScore(const SearchEntry &entry, const QString &rawQuery)
{
    const QString whole = normalizeQuery(rawQuery);
    if (whole.isEmpty())
        return 0;

    int best = scoreSingleToken(entry, whole);

    QStringList tokens;
    QString current;
    for (const QChar c : rawQuery) {
        if (c.isSpace()) {
            if (!current.isEmpty()) {
                tokens.append(current);
                current.clear();
            }
        } else {
            current.append(c.toLower());
        }
    }
    if (!current.isEmpty())
        tokens.append(current);

    if (tokens.size() >= 2) {
        int sum = 0;
        bool allMatched = true;
        for (const QString &tok : tokens) {
            const int s = scoreSingleToken(entry, tok);
            if (s <= 0) {
                allMatched = false;
                break;
            }
            sum += s;
        }
        if (allMatched)
            best = qMax(best, sum / tokens.size() + 40);
    }

    return best;
}

QVector<int> rankEntries(const QVector<SearchEntry> &entries, const QString &query, int limit)
{
    if (normalizeQuery(query).isEmpty())
        return {};

    struct Hit {
        int index;
        int score;
    };

    QVector<Hit> hits;
    hits.reserve(entries.size());
    for (int i = 0; i < entries.size(); ++i) {
        const int s = matchScore(entries.at(i), query);
        if (s > 0)
            hits.append(Hit{i, s});
    }

    std::sort(hits.begin(), hits.end(), [&entries](const Hit &a, const Hit &b) {
        if (a.score != b.score)
            return a.score > b.score;
        const QString &na = entries.at(a.index).name;
        const QString &nb = entries.at(b.index).name;
        if (na.size() != nb.size())
            return na.size() < nb.size();
        return na.compare(nb, Qt::CaseInsensitive) < 0;
    });

    const int take = (limit > 0) ? qMin(limit, hits.size()) : hits.size();
    QVector<int> out;
    out.reserve(take);
    for (int i = 0; i < take; ++i)
        out.append(hits.at(i).index);
    return out;
}
