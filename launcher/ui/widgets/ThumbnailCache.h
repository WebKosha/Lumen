// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>
#include <algorithm>
#include <limits>

// Workers exchange QImage, never QPixmap/QIcon. Lookups touch the LRU, so both
// reads and writes are protected by the same small lock.
class ThumbnailCache {
   public:
    explicit ThumbnailCache(int mib = 16) : m_images(std::clamp(mib, 1, 128) * 1024) {}
    bool get(const QString& key, QImage& image)
    {
        QMutexLocker lock(&m_mutex);
        const auto* found = m_images.object(key);
        if (!found)
            return false;
        image = *found;
        return true;
    }
    void insert(const QString& key, const QImage& image)
    {
        QMutexLocker lock(&m_mutex);
        const auto kib = (image.sizeInBytes() + 1023) / 1024;
        if (!image.isNull() && kib <= m_images.maxCost())
            m_images.insert(key, new QImage(image), static_cast<int>(kib));
    }
    void setLimitMiB(int mib)
    {
        QMutexLocker lock(&m_mutex);
        m_images.setMaxCost(std::clamp(mib, 1, 128) * 1024);
    }
    int costKiB() const
    {
        QMutexLocker lock(&m_mutex);
        return m_images.totalCost();
    }

   private:
    mutable QMutex m_mutex;
    QCache<QString, QImage> m_images;
};
