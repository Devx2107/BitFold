#include "BatchController.h"
#include "Preparation.h"
#include <QDesktopServices>
#include <QGuiApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QElapsedTimer>
#include <QUrl>
#include <QStyleHints>
#include <algorithm>

namespace {
std::filesystem::path pathOf(const QString& text) { return std::filesystem::path(text.toStdWString()); }
QString bytes(quint64 count) { return QLocale().toString(count) + " bytes"; }

QString folderPath(const QString& text) { const QUrl url(text); return url.isLocalFile() ? url.toLocalFile() : text.trimmed(); }
}

JobQueueModel::JobQueueModel(QObject* parent) : QAbstractListModel(parent) {}
int JobQueueModel::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : static_cast<int>(jobs_.size()); }
QVariant JobQueueModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(jobs_.size())) return {};
    const auto& job = jobs_[index.row()];
    const auto state = [&] {
        switch (job.state) { case Job::Pending: return QString("Queued"); case Job::Running: return QString("Processing");
        case Job::Completed: return QString("Completed"); case Job::Failed: return QString("Failed"); case Job::Cancelled: return QString("Cancelled"); }
        return QString{};
    }();
    switch (role) {
    case IdRole: return job.id.toString(QUuid::WithoutBraces); case NameRole: return QFileInfo(job.input).fileName();
    case InputRole: return job.input; case OutputRole: return job.output; case SizeRole: return job.size;
    case SizeTextRole: return QLocale().formattedDataSize(job.size); case OperationRole: return job.decode ? "Restore" : "Compress";
    case StateRole: return state; case StatusRole: return job.state == Job::Running ? state + " " + QString::number(job.progress) + "%" : state;
    case ProgressRole: return job.progress; case DetailRole: return job.detail;
    case CanEditRole: return job.state == Job::Pending || job.state == Job::Failed || job.state == Job::Cancelled;
    case IsActiveRole: return job.id.toString(QUuid::WithoutBraces) == activeId_; case OriginalBytesRole: return QVariant::fromValue(job.originalBytes);
    case ArchiveBytesRole: return QVariant::fromValue(job.archiveBytes); case ElapsedRole: return job.elapsed;
    case SavingsRole: return job.originalBytes ? (100.0 - static_cast<double>(job.archiveBytes) / job.originalBytes * 100.0) : 0.0;
    default: return {};
    }
}
QHash<int, QByteArray> JobQueueModel::roleNames() const { return {{IdRole,"jobId"},{NameRole,"name"},{InputRole,"inputPath"},{OutputRole,"outputPath"},{SizeRole,"size"},{SizeTextRole,"sizeText"},{OperationRole,"operation"},{StateRole,"state"},{StatusRole,"status"},{ProgressRole,"progress"},{DetailRole,"detail"},{CanEditRole,"canEdit"},{IsActiveRole,"isActive"},{OriginalBytesRole,"originalBytes"},{ArchiveBytesRole,"archiveBytes"},{ElapsedRole,"elapsed"},{SavingsRole,"savings"}}; }
const JobQueueModel::Job* JobQueueModel::job(const QString& id) const { for (const auto& item : jobs_) if (item.id.toString(QUuid::WithoutBraces) == id) return &item; return nullptr; }
JobQueueModel::Job* JobQueueModel::job(const QString& id) { for (auto& item : jobs_) if (item.id.toString(QUuid::WithoutBraces) == id) return &item; return nullptr; }
void JobQueueModel::refresh() { if (!jobs_.empty()) emit dataChanged(index(0), index(rowCount() - 1)); }
void JobQueueModel::refreshJob(const QString& id) {
    for (int row = 0; row < rowCount(); ++row) {
        if (jobs_[row].id.toString(QUuid::WithoutBraces) == id) {
            emit dataChanged(index(row), index(row));
            return;
        }
    }
}
void JobQueueModel::append(Job job) {
    const int row = rowCount();
    beginInsertRows({}, row, row);
    jobs_.push_back(std::move(job));
    endInsertRows();
}
void JobQueueModel::applyPrepared(std::vector<Job> jobs) {
    const auto previous = jobs_.size();
    Q_ASSERT(jobs.size() >= previous);
    bool changed = false;
    for (std::size_t i = 0; i < previous; ++i) {
        const auto& old = jobs_[i]; const auto& next = jobs[i];
        Q_ASSERT(old.id == next.id);
        changed = changed || old.output != next.output || old.detail != next.detail || old.decode != next.decode ||
            old.state != next.state || old.progress != next.progress || old.originalBytes != next.originalBytes ||
            old.archiveBytes != next.archiveBytes || old.elapsed != next.elapsed;
        jobs_[i] = std::move(jobs[i]);
    }
    if (changed && previous) emit dataChanged(index(0), index(static_cast<int>(previous) - 1));
    if (jobs.size() > previous) {
        beginInsertRows({}, static_cast<int>(previous), static_cast<int>(jobs.size()) - 1);
        jobs_.insert(jobs_.end(), std::make_move_iterator(jobs.begin() + previous), std::make_move_iterator(jobs.end()));
        endInsertRows();
    }
}
void JobQueueModel::replace(std::vector<Job> jobs) { beginResetModel(); jobs_ = std::move(jobs); endResetModel(); }
void JobQueueModel::removeIds(const QStringList& ids) {
    for (int row = rowCount() - 1; row >= 0; --row) {
        if (!ids.contains(jobs_[row].id.toString(QUuid::WithoutBraces))) continue;
        beginRemoveRows({}, row, row);
        jobs_.erase(jobs_.begin() + row);
        endRemoveRows();
    }
}
void JobQueueModel::clearCompleted() {
    for (int row = rowCount() - 1; row >= 0; --row) {
        if (jobs_[row].state != Job::Completed) continue;
        beginRemoveRows({}, row, row);
        jobs_.erase(jobs_.begin() + row);
        endRemoveRows();
    }
}
void JobQueueModel::setActiveId(const QString& id) {
    if (id == activeId_) return;
    const auto previous = activeId_;
    activeId_ = id;
    refreshJob(previous);
    refreshJob(id);
}
QVariantMap JobQueueModel::getById(const QString& id) const {
    for (int row = 0; row < rowCount(); ++row)
        if (jobs_[row].id.toString(QUuid::WithoutBraces) == id) return get(row);
    return {};
}
QVariantMap JobQueueModel::get(int row) const {
    QVariantMap result; const auto item = index(row);
    if (!item.isValid()) return result;
    const auto roles = roleNames();
    for (auto it = roles.cbegin(); it != roles.cend(); ++it) result[QString::fromLatin1(it.value())] = data(item, it.key());
    return result;
}

BatchController::BatchController(QObject* parent) : QObject(parent), queue_(this) {}
BatchController::~BatchController() { if (thread_) { cancel_->store(true); thread_->quit(); thread_->wait(); } }
bool BatchController::canStart() const { return !busy_ && pendingCount() > 0; }
int BatchController::pendingCount() const { int count=0; for (const auto& job : queue_.jobs()) if (job.state == JobQueueModel::Job::Pending) ++count; return count; }
int BatchController::cancelledCount() const { int count=0; for (const auto& job : queue_.jobs()) if (job.state == JobQueueModel::Job::Cancelled) ++count; return count; }
int BatchController::successCount() const {
    return static_cast<int>(std::count_if(queue_.jobs().begin(), queue_.jobs().end(),
        [](const auto& job) { return job.state == JobQueueModel::Job::Completed; }));
}
int BatchController::failedCount() const {
    return static_cast<int>(std::count_if(queue_.jobs().begin(), queue_.jobs().end(),
        [](const auto& job) { return job.state == JobQueueModel::Job::Failed; }));
}
QString BatchController::activeName() const { const auto* job = queue_.job(activeId_); return job ? QFileInfo(job->input).fileName() : QString{}; }
int BatchController::overallProgress() const {
    if (preparing_) return 0;
    if (!total_) return 0;
    const auto* active = queue_.job(activeId_);
    // complete() has already counted terminal jobs in done_. Never count them twice.
    const int current = active && active->state == JobQueueModel::Job::Running ? active->progress : 0;
    return static_cast<int>(std::clamp((qint64(done_) * 100 + current) / total_, qint64(0), qint64(100)));
}
void BatchController::setOutputFolder(const QString& folder) {
    if (busy_) return;
    const auto normalized = folderPath(folder);
    if (normalized == outputFolder_) return;
    if (!pendingCount()) { outputFolder_ = normalized; ++settingsRevision_; emit stateChanged(); return; }
    prepare(Prepare::Settings, {}, normalized, operation_);
}
void BatchController::setOperation(int value) {
    if (busy_ || value == operation_ || value < Compress || value > Auto) return;
    if (!pendingCount()) { operation_ = value; ++settingsRevision_; emit stateChanged(); return; }
    prepare(Prepare::Settings, {}, outputFolder_, value);
}
void BatchController::addFiles(const QStringList& files) {
    if (busy_ || files.isEmpty()) return;
    prepare(Prepare::Add, files, outputFolder_, operation_);
}
void BatchController::addUrls(const QList<QUrl>& urls) {
    QStringList paths;
    paths.reserve(urls.size());
    for (const auto& url : urls)
        if (url.isLocalFile()) paths.push_back(url.toLocalFile());
    addFiles(paths);
}
void BatchController::requestClose() {
    closing_ = true;
    if (busy_) cancel(); else emit closeReady();
}
void BatchController::prepare(Prepare kind, const QStringList& files, const QString& folder, int operation, bool startAfter) {
    if (busy_) return;
    PreparationRequest request;
    request.jobs = queue_.jobs(); request.files = files; request.folder = folder; request.operation = operation;
    request.revision = settingsRevision_ + (folder != outputFolder_ || operation != operation_ ? 1 : 0);
    request.kind = static_cast<PreparationKind>(kind);
    const auto revision = request.revision;
    auto result = std::make_shared<PreparationResult>();
    cancel_ = std::make_shared<std::atomic_bool>(false);
    const auto token = cancel_;
    preparing_ = true; preparationProgress_ = 0; preparationFolder_ = folder; preparationOperation_ = operation;
    stopRequested_ = false; status_ = "Preparing files…";
    auto* task = QThread::create([this, request = std::move(request), result, token]() mutable {
        QElapsedTimer throttle; throttle.start();
        *result = prepareQueue(std::move(request), *token, [this, &throttle](int percent) {
            if (percent != 100 && throttle.elapsed() < 100) return;
            throttle.restart();
            QMetaObject::invokeMethod(this, [this, percent] {
                if (!preparing_ || stopRequested_) return;
                preparationProgress_ = percent; status_ = QString("Preparing files · %1%").arg(percent); emit stateChanged();
            }, Qt::QueuedConnection);
        });
    });
    thread_ = task;
    task->setParent(this);
    connect(task, &QThread::finished, this, [this, task, result, folder, operation, revision, kind, startAfter] {
        task->wait(); thread_ = nullptr; task->deleteLater(); preparing_ = false;
        if (stopRequested_ || result->cancelled || !result->error.isEmpty()) {
            status_ = !result->error.isEmpty() && !stopRequested_ ? result->error : "Preparation cancelled. Queue unchanged.";
            setBusy(false);
            if (closing_) emit closeReady();
            return;
        }
        outputFolder_ = folder; operation_ = operation; settingsRevision_ = revision;
        queue_.applyPrepared(std::move(result->jobs)); total_ = done_ = 0;
        if (startAfter && pendingCount()) {
            total_ = pendingCount(); successCount_ = failedCount_ = 0;
            emit stateChanged(); beginNext(); return;
        }
        if (kind == Prepare::Add)
            status_ = result->added ? QString("%1 file(s) added%2.").arg(result->added).arg(result->skipped ? QString(" %1 skipped.").arg(result->skipped) : QString{}) : "No new readable files were added.";
        else if (kind == Prepare::Retry) status_ = "Unsuccessful files are queued with the current settings.";
        else status_ = "Pending output names were regenerated.";
        setBusy(false);
    });
    setBusy(true); task->start();
}
void BatchController::remove(const QStringList& ids) { if (!busy_) { queue_.removeIds(ids); total_=done_=0; status_=queueCount() ? "Selected files removed." : "Add files to get started."; emit stateChanged(); } }
void BatchController::clearCompleted() { if (!busy_) { queue_.clearCompleted(); total_=done_=0; status_=queueCount() ? "Completed files cleared." : "Add files to get started."; emit stateChanged(); } }
void BatchController::retryUnsuccessful() {
    if (busy_) return;
    prepare(Prepare::Retry, {}, outputFolder_, operation_);
}
void BatchController::setOutput(const QString& id, const QString& output) {
    auto* job = queue_.job(id);
    if (busy_ || !job || job->state == JobQueueModel::Job::Completed) return;
    const QUrl url(output);
    const auto normalized = url.isLocalFile() ? url.toLocalFile() : output;
    if (job->output == normalized) return;
    job->output = normalized;
    job->customOutput = true; job->settingsRevision = settingsRevision_;
    job->decode = operation_ == Restore || (operation_ == Auto && job->archiveDetected);
    job->state = JobQueueModel::Job::Pending;
    job->progress = 0; job->detail.clear();
    job->originalBytes = job->archiveBytes = 0; job->elapsed = 0;
    total_ = done_ = 0;
    queue_.refreshJob(id);
    status_ = "Output updated. Ready to retry.";
    emit stateChanged();
}
void BatchController::setBusy(bool value) { if (busy_ == value) return; busy_=value; emit busyChanged(); emit stateChanged(); }
void BatchController::start() { startWithOutputFolder(outputFolder_); }
void BatchController::startWithOutputFolder(const QString& folder) {
    if (busy_) return;
    if (!canStart()) { status_ = "Add files or retry unsuccessful items to start a batch."; emit stateChanged(); return; }
    prepare(Prepare::Start, {}, folderPath(folder), operation_, true);
}
void BatchController::beginNext() {
    if (stopRequested_) { finish(); return; } activeId_.clear();
    for (const auto& job : queue_.jobs()) if (job.state == JobQueueModel::Job::Pending) { activeId_=job.id.toString(QUuid::WithoutBraces); break; }
    if (activeId_.isEmpty()) { finish(); return; }
    auto* job=queue_.job(activeId_); job->state=JobQueueModel::Job::Running; job->progress=0; job->detail.clear(); queue_.setActiveId(activeId_); status_="Starting "+QFileInfo(job->input).fileName()+"..."; emit stateChanged();
    if (stopRequested_) {
        bitfold::OperationResult result; result.status = bitfold::Status::Cancelled; result.message = "Operation cancelled.";
        complete(result); QMetaObject::invokeMethod(this, &BatchController::beginNext, Qt::QueuedConnection); return;
    }
    QString error; if (job->output.isEmpty()) error="Choose a new output filename."; else for (const auto& other: queue_.jobs()) if (job->outputKey==other.inputKey) { error="Output conflicts with a queued source."; break; }
    if (!error.isEmpty()) { bitfold::OperationResult result; result.message=error.toStdString(); complete(result); QMetaObject::invokeMethod(this,&BatchController::beginNext,Qt::QueuedConnection); return; }
    cancel_=std::make_shared<std::atomic_bool>(false); thread_=new QThread(this); auto* worker=new Worker(job->decode,pathOf(job->input),pathOf(job->output),cancel_); worker->moveToThread(thread_);
    connect(thread_,&QThread::started,worker,&Worker::run); connect(worker,&Worker::progress,this,[this](const bitfold::Progress& progress){ auto* active=queue_.job(activeId_); if (!active || active->state != JobQueueModel::Job::Running) return; active->progress=std::clamp(progress.percent,0,100); if (!stopRequested_) status_=QString::fromLatin1(bitfold::stageName(progress.stage))+" · "+QFileInfo(active->input).fileName(); queue_.refreshJob(activeId_); emit stateChanged(); });
    connect(worker,&Worker::result,this,&BatchController::complete); connect(worker,&Worker::finished,thread_,&QThread::quit,Qt::DirectConnection); connect(thread_,&QThread::finished,worker,&QObject::deleteLater); connect(thread_,&QThread::finished,this,[this]{ thread_->wait(); thread_->deleteLater(); thread_=nullptr; beginNext(); }); thread_->start();
}
void BatchController::complete(const bitfold::OperationResult& result) {
    auto* job = queue_.job(activeId_);
    if (!job || job->state != JobQueueModel::Job::Running) return;
    ++done_;
    job->elapsed = result.elapsedSeconds;
    if (result.status != bitfold::Status::Success) {
        job->state = result.status == bitfold::Status::Cancelled ? JobQueueModel::Job::Cancelled : JobQueueModel::Job::Failed;
        if (job->state == JobQueueModel::Job::Failed) ++failedCount_;
        job->detail = QString::fromStdString(result.message);
        if (!result.leftoverTemporary.empty())
            job->detail += "\nTemporary file: " + QString::fromStdWString(result.leftoverTemporary.native());
    } else {
        ++successCount_;
        job->state = JobQueueModel::Job::Completed;
        job->progress = 100;
        lastOutput_ = job->output;
        job->originalBytes = job->decode ? result.outputBytes : result.inputBytes;
        job->archiveBytes = job->decode ? result.inputBytes : result.outputBytes;
        job->detail = "Original: " + bytes(job->originalBytes) + "\nArchive: " + bytes(job->archiveBytes) +
            "\nEngine time: " + QString::number(job->elapsed,'f',3) + " s\nSaved to: " + job->output;
    }
    queue_.refreshJob(activeId_);
    emit stateChanged();
}
void BatchController::finish() { queue_.setActiveId({}); const int cancelled=done_-successCount_-failedCount_; status_=stopRequested_?QString("Batch cancelled. %1 complete, %2 failed, %3 cancelled.").arg(successCount_).arg(failedCount_).arg(cancelled):QString("Batch complete. %1 complete, %2 failed.").arg(successCount_).arg(failedCount_); activeId_.clear(); setBusy(false); if (closing_) emit closeReady(); }
void BatchController::cancel() { if (busy_) { stopRequested_=true; if (cancel_) cancel_->store(true); status_=preparing_ ? "Cancelling preparation…" : "Cancelling current file…"; emit stateChanged(); } }
void BatchController::openOutputFolder(const QString& id) { const auto* job=queue_.job(id); const auto target=job && job->state==JobQueueModel::Job::Completed?job->output:lastOutput_; if (!target.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(target).absolutePath())); }
void BatchController::copyOutputPath(const QString& id) { if (const auto* job = queue_.job(id)) QGuiApplication::clipboard()->setText(job->output); }
void BatchController::setTheme(const QString& value) {
    if (value != "system" && value != "light" && value != "dark") return;
    // Fluent controls also need the application scheme; changing only our panel
    // palette leaves their native assets and placeholder colors in the old theme.
    if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
        app->styleHints()->setColorScheme(value == "dark" ? Qt::ColorScheme::Dark :
                                         value == "light" ? Qt::ColorScheme::Light : Qt::ColorScheme::Unknown);
    QSettings().setValue("theme",value);
}
QString BatchController::theme() const { return QSettings().value("theme","system").toString(); }
