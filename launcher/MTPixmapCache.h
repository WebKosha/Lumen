#pragma once

#include <QCoreApplication>
#include <QDebug>
#include <QPixmapCache>
#include <QThread>
#include <QTime>
#include <algorithm>
#include <limits>

#define GET_TYPE()                           \
    Qt::ConnectionType type;                 \
    if (!QThread::isMainThread())            \
        type = Qt::BlockingQueuedConnection; \
    else                                     \
        type = Qt::DirectConnection;

#define DEFINE_FUNC_NO_PARAM(NAME, RET_TYPE, RET_DEF)                                        \
    static RET_TYPE NAME()                                                                   \
    {                                                                                        \
        RET_TYPE ret = RET_DEF;                                                              \
        GET_TYPE()                                                                           \
        QMetaObject::invokeMethod(s_instance, "_" #NAME, type, Q_RETURN_ARG(RET_TYPE, ret)); \
        return ret;                                                                          \
    }
#define DEFINE_FUNC_ONE_PARAM(NAME, RET_TYPE, RET_DEF, PARAM_1_TYPE)                                                  \
    static RET_TYPE NAME(PARAM_1_TYPE p1)                                                                             \
    {                                                                                                                 \
        RET_TYPE ret = RET_DEF;                                                                                       \
        GET_TYPE()                                                                                                    \
        QMetaObject::invokeMethod(s_instance, "_" #NAME, type, Q_RETURN_ARG(RET_TYPE, ret), Q_ARG(PARAM_1_TYPE, p1)); \
        return ret;                                                                                                   \
    }
#define DEFINE_FUNC_TWO_PARAM(NAME, RET_TYPE, RET_DEF, PARAM_1_TYPE, PARAM_2_TYPE)                                   \
    static RET_TYPE NAME(PARAM_1_TYPE p1, PARAM_2_TYPE p2)                                                           \
    {                                                                                                                \
        RET_TYPE ret = RET_DEF;                                                                                      \
        GET_TYPE()                                                                                                   \
        QMetaObject::invokeMethod(s_instance, "_" #NAME, type, Q_RETURN_ARG(RET_TYPE, ret), Q_ARG(PARAM_1_TYPE, p1), \
                                  Q_ARG(PARAM_2_TYPE, p2));                                                          \
        return ret;                                                                                                  \
    }

/** A wrapper around QPixmapCache with thread affinity with the main thread.
 */
class PixmapCache final : public QObject {
    Q_OBJECT

   public:
    explicit PixmapCache(QObject* parent) : QObject(parent) {}
    ~PixmapCache() override = default;

    static PixmapCache& instance() { return *s_instance; }
    static void setInstance(PixmapCache* i) { s_instance = i; }

   public:
    DEFINE_FUNC_NO_PARAM(cacheLimit, int, -1)
    DEFINE_FUNC_NO_PARAM(clear, bool, false)
    DEFINE_FUNC_TWO_PARAM(find, bool, false, const QString&, QPixmap*)
    DEFINE_FUNC_TWO_PARAM(find, bool, false, const QPixmapCache::Key&, QPixmap*)
    DEFINE_FUNC_TWO_PARAM(insert, bool, false, const QString&, const QPixmap&)
    DEFINE_FUNC_ONE_PARAM(insert, QPixmapCache::Key, {}, const QPixmap&)
    DEFINE_FUNC_ONE_PARAM(remove, bool, false, const QString&)
    DEFINE_FUNC_ONE_PARAM(remove, bool, false, const QPixmapCache::Key&)
    DEFINE_FUNC_TWO_PARAM(replace, bool, false, const QPixmapCache::Key&, const QPixmap&)
    DEFINE_FUNC_ONE_PARAM(setCacheLimit, bool, false, int)
    DEFINE_FUNC_ONE_PARAM(setMemoryLimitMiB, bool, false, int)
    DEFINE_FUNC_NO_PARAM(markCacheMissByEviciton, bool, false)
    DEFINE_FUNC_ONE_PARAM(setFastEvictionThreshold, bool, false, int)

    // NOTE: Every function returns something non-void to simplify the macros.
   private slots:
    int _cacheLimit() { return QPixmapCache::cacheLimit(); }
    bool _clear()
    {
        QPixmapCache::clear();
        return true;
    }
    bool _find(const QString& key, QPixmap* pixmap) { return QPixmapCache::find(key, pixmap); }
    bool _find(const QPixmapCache::Key& key, QPixmap* pixmap) { return QPixmapCache::find(key, pixmap); }
    bool _insert(const QString& key, const QPixmap& pixmap) { return QPixmapCache::insert(key, pixmap); }
    QPixmapCache::Key _insert(const QPixmap& pixmap) { return QPixmapCache::insert(pixmap); }
    bool _remove(const QString& key)
    {
        QPixmapCache::remove(key);
        return true;
    }
    bool _remove(const QPixmapCache::Key& key)
    {
        QPixmapCache::remove(key);
        return true;
    }
    bool _replace(const QPixmapCache::Key& key, const QPixmap& pixmap)
    {
        if (!key.isValid()) {
            return false;
        }
        remove(key);
        const_cast<QPixmapCache::Key&>(key) = insert(pixmap);
        return key.isValid();
    }
    bool _setCacheLimit(int n)
    {
        QPixmapCache::setCacheLimit(std::clamp(n, 1024, m_maximumKiB));
        return true;
    }

    bool _setMemoryLimitMiB(int mib)
    {
        m_maximumKiB = std::clamp(mib, 4, 256) * 1024;
        return _setCacheLimit(std::min(_cacheLimit(), m_maximumKiB));
    }

    /**
     *  Mark that a cache miss occurred because of a eviction if too many of these occur too fast the cache size is increased
     * @return if the cache size was increased
     */
    bool _markCacheMissByEviciton()
    {
        static constexpr uint s_step = 10240;
        static constexpr int s_oneSecond = 1000;

        auto now = QTime::currentTime();
        if (!m_lastCacheMissByEviciton.isNull()) {
            auto diff = m_lastCacheMissByEviciton.msecsTo(now);
            if (diff < s_oneSecond) {  // less than a second ago
                ++m_consecutiveFastEvicitons;
            } else {
                m_consecutiveFastEvicitons = 0;
            }
        }
        m_lastCacheMissByEviciton = now;
        if (m_consecutiveFastEvicitons >= m_consecutiveFastEvicitonsThreshold) {
            // increase the cache size
            const auto newSize = std::min(static_cast<uint>(_cacheLimit()) + s_step, static_cast<uint>(m_maximumKiB));
            const bool increased = newSize > static_cast<uint>(_cacheLimit());
            _setCacheLimit(static_cast<int>(newSize));
            m_consecutiveFastEvicitons = 0;
            return increased;
        }
        return false;
    }

    bool _setFastEvictionThreshold(int threshold)
    {
        m_consecutiveFastEvicitonsThreshold = threshold;
        return true;
    }

   private:
    static PixmapCache* s_instance;
    QTime m_lastCacheMissByEviciton;
    int m_consecutiveFastEvicitons = 0;
    int m_consecutiveFastEvicitonsThreshold = 15;
    int m_maximumKiB = 32 * 1024;
};
