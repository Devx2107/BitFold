#pragma once
#include "core/engine.h"
#include <QObject>
#include <memory>
Q_DECLARE_METATYPE(bitfold::Progress)
Q_DECLARE_METATYPE(bitfold::OperationResult)
class Worker final : public QObject {
    Q_OBJECT
    bool decode_;
    std::filesystem::path input_, output_;
    std::shared_ptr<std::atomic_bool> cancel_;
public:
    Worker(bool decode, std::filesystem::path input, std::filesystem::path output,
           std::shared_ptr<std::atomic_bool> cancel);
public slots:
    void run();
signals:
    void progress(bitfold::Progress progress);
    void result(bitfold::OperationResult result);
    void finished();
};
