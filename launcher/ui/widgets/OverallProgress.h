// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include "tasks/Task.h"

class OverallProgress {
   public:
    int update(qint64 completed, qint64 total, const TaskStepProgressList& active)
    {
        if (total <= 0)
            return m_value;
        double work = std::clamp(double(completed), 0.0, double(total));
        for (const auto& task : active) {
            if (task && task->state == TaskStepState::Running && task->total > 0)
                work += std::clamp(double(task->current) / double(task->total), 0.0, 1.0);
        }
        // Retried files and newly discovered totals must not move the UI
        // backwards. Reserve the final tick for the actual succeeded signal.
        m_value = std::max(m_value, std::clamp(int(std::floor(work / double(total) * 1000)), 0, 999));
        return m_value;
    }
    int value() const { return m_value; }
    void reset() { m_value = 0; }

   private:
    int m_value = 0;
};
