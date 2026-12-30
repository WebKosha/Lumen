// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "launch/LaunchStep.h"

class SyncGameLanguage final : public LaunchStep {
    Q_OBJECT
   public:
    explicit SyncGameLanguage(LaunchTask* parent) : LaunchStep(parent) {}
    void executeTask() override;
};
