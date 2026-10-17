#include "Worker.h"
#include <utility>
Worker::Worker(bool decode, std::filesystem::path input, std::filesystem::path output,
               std::shared_ptr<std::atomic_bool> cancel)
    : decode_(decode), input_(std::move(input)), output_(std::move(output)), cancel_(std::move(cancel)) {}
void Worker::run() {
    bitfold::OperationResult outcome;
    try {
        auto callback = [this](const bitfold::Progress& p) { emit progress(p); };
        outcome = decode_ ? bitfold::decompress(input_, output_, callback, *cancel_)
                          : bitfold::compress(input_, output_, callback, *cancel_);
    } catch (const std::exception& error) {
        outcome.error = bitfold::ErrorCode::InternalError; outcome.message = error.what();
    } catch (...) {
        outcome.error = bitfold::ErrorCode::InternalError; outcome.message = "Unexpected worker failure.";
    }
    emit result(outcome);
    emit finished();
}
