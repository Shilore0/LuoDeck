#pragma once

#include <QFileIconProvider>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QString>
#include <QThreadPool>

// 系统图标提取 + 缓存。内存缓存之外还有一份磁盘缓存：
// .lnk 的图标要走 shell 解析，几百个能拖慢启动好几秒，缓存后第二次起基本零成本。
// 取图标时刻意不带「快捷方式」小箭头，并裁掉四周的透明边（见 iconprovider.cpp）。
class IconProvider : public QObject
{
    Q_OBJECT
public:
    static IconProvider &instance();

    // 内存或磁盘缓存命中就立即返回；没命中返回空 QIcon，同时丢到后台线程去取，取完发 iconReady(path)
    QIcon iconOrRequest(const QString &path);
    void clear();
    // aboutToQuit 时调用：清空队列并等待最多 3 秒
    void shutdown();

signals:
    void iconReady(const QString &path);

private:
    IconProvider();

    QString cachePathFor(const QString &key) const;
    void pruneDiskCache(const QString &cacheDir) const;
    void cacheIcon(const QString &key, const QIcon &ico);
    void finish(const QString &key, const QString &path, const QString &cached,
                const QImage &workerImg);

    QFileIconProvider m_provider;
    QHash<QString, QIcon> m_cache;
    // LRU：m_lru 队首是最久没用到的 key，超上限先淘汰它，
    // 否则缓存键里带 lastModified，文件一变就多一份，内存会一直涨
    QStringList m_lru;
    QThreadPool m_pool;
    QSet<QString> m_pending;
    bool m_diskPruned = false;
    bool m_shuttingDown = false;
};
