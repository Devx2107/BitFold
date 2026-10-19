#pragma once
#include "BatchController.h"
#include <functional>

enum class PreparationKind { Add, Settings, Retry, Start };
struct PreparationRequest {
    std::vector<JobQueueModel::Job> jobs;
    QStringList files;
    QString folder;
    int operation = BatchController::Auto;
    quint64 revision = 0;
    PreparationKind kind = PreparationKind::Add;
};
struct PreparationResult {
    std::vector<JobQueueModel::Job> jobs;
    int added = 0, skipped = 0;
    bool cancelled = false;
    QString error;
};
PreparationResult prepareQueue(PreparationRequest request, const std::atomic_bool& cancel,
    const std::function<void(int)>& progress);
