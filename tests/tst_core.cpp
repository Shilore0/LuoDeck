#include <QtTest>

#include "layoutengine.h"
#include "pinyin.h"
#include "searchindex.h"
#include "versionutil.h"

class TstCore : public QObject
{
    Q_OBJECT

private slots:
    void layoutSnapAndSizes()
    {
        // 格点原点为 16，步长为 74 / 82
        QCOMPARE(LayoutEngine::snap(QPoint(18, 20)), QPoint(16, 16));
        QCOMPARE(LayoutEngine::snap(QPoint(95, 102)), QPoint(16 + 74, 16 + 82));
        QCOMPARE(LayoutEngine::groupWidth(3), 210);
        QCOMPARE(LayoutEngine::groupHeight(2), 152);
    }

    void layoutFreeSpot()
    {
        QVector<QRect> occupied;
        occupied.append(QRect(16, 16, LayoutEngine::groupWidth(3), LayoutEngine::groupHeight(2)));
        occupied.append(QRect(16 + 74 * 3, 16, 62, 70));

        const QSize sz(62, 70);
        const QPoint spot = LayoutEngine::findFreeSpot(occupied, sz, 720);
        const QRect placed(spot, sz);
        for (const QRect &r : occupied)
            QVERIFY(!placed.intersects(r));
    }

    void pinyinInitialsAndMixed()
    {
        QCOMPARE(Pinyin::initials(QStringLiteral("微信")), QStringLiteral("wx"));
        QCOMPARE(Pinyin::initials(QStringLiteral("网易云音乐")), QStringLiteral("wyyyl"));
        QCOMPARE(Pinyin::mixed(QStringLiteral("腾讯QQ")), QStringLiteral("txqq"));
        QCOMPARE(Pinyin::initials(QStringLiteral("Visual Studio Code")), QStringLiteral("vsc"));
        QCOMPARE(Pinyin::initials(QStringLiteral("WeChat")), QStringLiteral("wc"));
    }

    void searchRanking()
    {
        QVector<SearchEntry> entries;
        entries.append(makeSearchEntry(QStringLiteral("1"), QStringLiteral("微信"),
                                       QStringLiteral("C:/Apps/WeChat.exe"), QString(), QString()));
        entries.append(makeSearchEntry(QStringLiteral("2"), QStringLiteral("网易云音乐"),
                                       QStringLiteral("C:/Apps/cloudmusic.exe"), QString(), QString()));
        entries.append(makeSearchEntry(QStringLiteral("3"), QStringLiteral("Visual Studio Code"),
                                       QStringLiteral("C:/Apps/Code.exe"), QString(), QString()));
        entries.append(makeSearchEntry(QStringLiteral("4"), QStringLiteral("记事本"),
                                       QStringLiteral("C:/Windows/notepad.exe"), QString(), QString()));

        const QVector<int> wx = rankEntries(entries, QStringLiteral("wx"));
        QVERIFY(!wx.isEmpty());
        QCOMPARE(wx.first(), 0);

        const QVector<int> vsc = rankEntries(entries, QStringLiteral("vsc"));
        QVERIFY(!vsc.isEmpty());
        QCOMPARE(vsc.first(), 2);

        const QVector<int> code = rankEntries(entries, QStringLiteral("code"));
        QVERIFY(code.contains(2));

        QVERIFY(rankEntries(entries, QStringLiteral("zzz")).isEmpty());
        QVERIFY(rankEntries(entries, QString()).isEmpty());
    }

    void superFuzzySearch()
    {
        QVector<SearchEntry> entries;
        // 0: Weixin
        entries.append(makeSearchEntry(QStringLiteral("0"), QStringLiteral("Weixin"),
                                       QStringLiteral("C:/Program Files/Tencent/Weixin/Weixin.exe"),
                                       QString(), QStringLiteral("文件夹 7")));
        // 1: office (PowerPoint.lnk, Office)
        entries.append(makeSearchEntry(QStringLiteral("1"), QStringLiteral("office"),
                                       QStringLiteral("C:/ProgramData/Microsoft/Windows/Start Menu/Programs/PowerPoint.lnk"),
                                       QString(), QStringLiteral("Office")));
        // 2: office (Word.lnk, Office)
        entries.append(makeSearchEntry(QStringLiteral("2"), QStringLiteral("office"),
                                       QStringLiteral("C:/ProgramData/Microsoft/Windows/Start Menu/Programs/Word.lnk"),
                                       QString(), QStringLiteral("Office")));
        // 3: 崩坏服务器切换器
        entries.append(makeSearchEntry(QStringLiteral("3"), QStringLiteral("崩坏服务器切换器"),
                                       QStringLiteral("C:/Users/w1817/AppData/Roaming/Microsoft/Windows/Start Menu/Programs/崩坏服务器切换器.lnk"),
                                       QString(), QStringLiteral("BT")));
        // 4: MobaXterm
        entries.append(makeSearchEntry(QStringLiteral("4"), QStringLiteral("MobaXterm"),
                                       QStringLiteral("C:/Users/w1817/AppData/Roaming/Microsoft/Windows/Start Menu/Programs/MobaXterm.lnk"),
                                       QString(), QStringLiteral("网络")));
        // 5: easytier-gui
        entries.append(makeSearchEntry(QStringLiteral("5"), QStringLiteral("easytier-gui"),
                                       QStringLiteral("C:/Users/w1817/AppData/Local/easytier-gui/easytier-gui.exe"),
                                       QString(), QStringLiteral("好用的工具")));
        // 6: Wireshark
        entries.append(makeSearchEntry(QStringLiteral("6"), QStringLiteral("Wireshark"),
                                       QStringLiteral("C:/Users/w1817/AppData/Roaming/Microsoft/Windows/Start Menu/Programs/Wireshark.lnk"),
                                       QString(), QStringLiteral("网络")));
        // 7: Google Chrome
        entries.append(makeSearchEntry(QStringLiteral("7"), QStringLiteral("Google Chrome"),
                                       QStringLiteral("C:/Users/Public/Desktop/Google Chrome.lnk"),
                                       QString(), QString()));
        // 8: steam
        entries.append(makeSearchEntry(QStringLiteral("8"), QStringLiteral("steam"),
                                       QStringLiteral("C:/Program Files (x86)/Steam/steam.exe"),
                                       QString(), QStringLiteral("steam")));
        // 9: 启动 Basalt 去审查
        entries.append(makeSearchEntry(QStringLiteral("9"), QStringLiteral("启动 Basalt 去审查"),
                                       QStringLiteral("C:/AI/Basalt/启动 Basalt 去审查.bat"),
                                       QString(), QString()));
        // 10: 夸克 (group: 网盘)
        entries.append(makeSearchEntry(QStringLiteral("10"), QStringLiteral("夸克"),
                                       QStringLiteral("C:/ProgramData/Microsoft/Windows/Start Menu/Programs/夸克.lnk"),
                                       QString(), QStringLiteral("网盘")));

        // 跳字子序列 & 不误匹配
        const QVector<int> wx = rankEntries(entries, QStringLiteral("wx"));
        QVERIFY(wx.contains(0));
        QVERIFY(!wx.contains(6));

        QVERIFY(rankEntries(entries, QStringLiteral("ppt")).contains(1));
        QVERIFY(rankEntries(entries, QStringLiteral("bhqh")).contains(3));
        QVERIFY(rankEntries(entries, QStringLiteral("mxt")).contains(4));
        QVERIFY(rankEntries(entries, QStringLiteral("etg")).contains(5));

        // 拼写容错
        QVERIFY(rankEntries(entries, QStringLiteral("wexin")).contains(0));
        QVERIFY(rankEntries(entries, QStringLiteral("chorme")).contains(7));
        QVERIFY(rankEntries(entries, QStringLiteral("stema")).contains(8));
        QVERIFY(rankEntries(entries, QStringLiteral("wriesh")).contains(6));

        // 多词空格 AND
        const QVector<int> ow = rankEntries(entries, QStringLiteral("office word"));
        QVERIFY(ow.contains(2));
        QVERIFY(!ow.contains(1));
        QVERIFY(rankEntries(entries, QStringLiteral("basalt qsc")).contains(9));

        // 分组与路径匹配
        QVERIFY(rankEntries(entries, QStringLiteral("wp")).contains(10));
        QVERIFY(rankEntries(entries, QStringLiteral("tencent")).contains(0));

        // 排序优先级：精确/前缀 > 词首/拼音 > 子序列 > 拼写容错
        QVector<SearchEntry> prio;
        prio.append(makeSearchEntry(QStringLiteral("p0"), QStringLiteral("abxdefg"),
                                    QString(), QString(), QString())); // 拼写容错 (abcdefg)
        prio.append(makeSearchEntry(QStringLiteral("p1"), QStringLiteral("axbcdexfg"),
                                    QString(), QString(), QString())); // 子序列 (abcdefg)
        prio.append(makeSearchEntry(QStringLiteral("p2"), QStringLiteral("Alpha Beta Gamma"),
                                    QString(), QString(), QString())); // 词首/首字母 (abg)
        prio.append(makeSearchEntry(QStringLiteral("p3"), QStringLiteral("abgApp"),
                                    QString(), QString(), QString())); // 前缀 (abg)
        prio.append(makeSearchEntry(QStringLiteral("p4"), QStringLiteral("abg"),
                                    QString(), QString(), QString())); // 精确 (abg)

        const QVector<int> r1 = rankEntries(prio, QStringLiteral("abg"));
        QVERIFY(r1.size() >= 3);
        QCOMPARE(r1.at(0), 4); // 精确
        QCOMPARE(r1.at(1), 3); // 前缀
        QCOMPARE(r1.at(2), 2); // 词首

        QVector<SearchEntry> prio2;
        prio2.append(makeSearchEntry(QStringLiteral("q0"), QStringLiteral("steamx"),
                                     QString(), QString(), QString())); // 前缀 (steam)
        prio2.append(makeSearchEntry(QStringLiteral("q1"), QStringLiteral("st1e2a3m"),
                                     QString(), QString(), QString())); // 子序列 (steam)
        prio2.append(makeSearchEntry(QStringLiteral("q2"), QStringLiteral("stema"),
                                     QString(), QString(), QString())); // 拼写容错 (steam)
        const QVector<int> r2 = rankEntries(prio2, QStringLiteral("steam"));
        QCOMPARE(r2, QVector<int>({0, 1, 2}));

        QVERIFY(rankEntries(entries, QStringLiteral("zzz")).isEmpty());
    }

    void versionComparison()
    {
        QVERIFY(compareVersions(QStringLiteral("1.04"), QStringLiteral("1.03")) > 0);
        QCOMPARE(compareVersions(QStringLiteral("v1.03"), QStringLiteral("1.03")), 0);
        QVERIFY(compareVersions(QStringLiteral("1.10"), QStringLiteral("1.9")) > 0);
    }
};

QTEST_MAIN(TstCore)
#include "tst_core.moc"
