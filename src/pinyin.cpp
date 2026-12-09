#include "pinyin.h"

#include <QHash>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace Pinyin {

namespace {

#ifdef Q_OS_WIN
QChar lookupChineseInitial(ushort unicode)
{
    static QHash<ushort, QChar> cache;
    auto it = cache.constFind(unicode);
    if (it != cache.constEnd())
        return it.value();

    wchar_t wc = static_cast<wchar_t>(unicode);
    char buf[4] = {};
    BOOL usedDefault = FALSE;
    const int n = WideCharToMultiByte(936, WC_NO_BEST_FIT_CHARS, &wc, 1, buf, sizeof(buf),
                                      nullptr, &usedDefault);

    QChar result;
    if (n == 2 && !usedDefault) {
        const unsigned short code =
            (static_cast<unsigned short>(static_cast<unsigned char>(buf[0])) << 8)
            | static_cast<unsigned short>(static_cast<unsigned char>(buf[1]));

        // GB2312 一级汉字按拼音顺序分区的起始编码表
        struct Boundary {
            unsigned short code;
            char ch;
        };
        static constexpr Boundary kBoundaries[] = {
            {0xB0A1, 'a'}, {0xB0C5, 'b'}, {0xB2C1, 'c'}, {0xB4EE, 'd'},
            {0xB6EA, 'e'}, {0xB7A2, 'f'}, {0xB8C1, 'g'}, {0xB9FE, 'h'},
            {0xBBF7, 'j'}, {0xBFA6, 'k'}, {0xC0AC, 'l'}, {0xC2E8, 'm'},
            {0xC4C3, 'n'}, {0xC5B6, 'o'}, {0xC5BE, 'p'}, {0xC6DA, 'q'},
            {0xC8BB, 'r'}, {0xC8F6, 's'}, {0xCBFA, 't'}, {0xCDDA, 'w'},
            {0xCEF4, 'x'}, {0xD1B9, 'y'}, {0xD4D1, 'z'}
        };

        if (code >= 0xB0A1 && code <= 0xD7F9) {
            for (int i = int(sizeof(kBoundaries) / sizeof(kBoundaries[0])) - 1; i >= 0; --i) {
                if (code >= kBoundaries[i].code) {
                    result = QChar::fromLatin1(kBoundaries[i].ch);
                    break;
                }
            }
        }
    }

    if (cache.size() > 8192)
        cache.clear();
    cache.insert(unicode, result);
    return result;
}
#endif

bool isCjk(QChar c)
{
    const ushort u = c.unicode();
    return u >= 0x4E00 && u <= 0x9FA5;
}

} // namespace

QChar initialOf(QChar c)
{
    if (c.unicode() <= 0x7F) {
        if (c.isLetter())
            return c.toLower();
        if (c.isDigit())
            return c;
        return QChar();
    }

#ifdef Q_OS_WIN
    if (isCjk(c))
        return lookupChineseInitial(c.unicode());
#endif
    return QChar();
}

QString mixed(const QString &text)
{
    static QHash<QString, QString> cache;
    auto it = cache.constFind(text);
    if (it != cache.constEnd())
        return it.value();

    QString out;
    out.reserve(text.size());
    for (const QChar c : text) {
        if (c.unicode() <= 0x7F) {
            if (c.isLetterOrNumber())
                out.append(c.toLower());
        } else if (isCjk(c)) {
            const QChar py = initialOf(c);
            out.append(py.isNull() ? c : py);
        }
    }

    if (cache.size() > 4096)
        cache.clear();
    cache.insert(text, out);
    return out;
}

QString initials(const QString &text)
{
    static QHash<QString, QString> cache;
    auto it = cache.constFind(text);
    if (it != cache.constEnd())
        return it.value();

    enum Kind { None, Lower, Upper, Digit };
    Kind prev = None;

    QString out;
    out.reserve(text.size());
    for (const QChar c : text) {
        if (c.unicode() <= 0x7F) {
            if (c.isLetter()) {
                const bool isUpper = c.isUpper();
                const bool isWordStart = (prev != Lower && prev != Upper)
                    || (isUpper && prev == Lower);
                if (isWordStart)
                    out.append(c.toLower());
                prev = isUpper ? Upper : Lower;
            } else if (c.isDigit()) {
                if (prev != Digit)
                    out.append(c);
                prev = Digit;
            } else {
                prev = None;
            }
        } else if (isCjk(c)) {
            const QChar py = initialOf(c);
            out.append(py.isNull() ? c : py);
            prev = None;
        } else {
            prev = None;
        }
    }

    if (cache.size() > 4096)
        cache.clear();
    cache.insert(text, out);
    return out;
}

} // namespace Pinyin
