#include "BatchController.h"
#include <QDesktopServices>
#include <QGuiApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QUrl>
#include <algorithm>

namespace {
std::filesystem::path pathOf(const QString& text) { return std::filesystem::path(text.toStdWString()); }
QString bytes(quint64 count) { return QLocale().toString(count) + " bytes"; }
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
    case ProgressRole: return job.progress; case DetailRole: return job.detail; case CanEditRole: return job.state == Job::Pending;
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
void JobQueueModel::append(Job job) {
    const int row = rowCount();
    beginInsertRows({}, row, row);
    jobs_.push_back(std::move(job));
    endInsertRows();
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
void JobQueueModel::setActiveId(const QString& id) { activeId_ = id; refresh(); }
QVariantMap JobQueueModel::get(int row) const {
    QVariantMap result; const auto item = index(row);
    if (!item.isValid()) return result;
    const auto roles = roleNames();
    for (auto it = roles.cbegin(); it != roles.cend(); ++it) result[QString::fromLatin1(it.value())] = data(item, it.key());
    return result;
}

BatchController::BatchController(QObject* parent) : QObject(parent), queue_(this) {}
BatchController::~BatchController() { if (thread_) { cancel_->store(true); thread_->quit(); thread_->wait(); } }
bool BatchController::isArchive(const QString& path) { QFile file(path); return (file.open(QIODevice::ReadOnly) && file.read(4) == "HUF1") || path.endsWith(".huf", Qt::CaseInsensitive); }
QString BatchController::pathKey(const QString& path) { QFileInfo info(path); const auto canonical = info.canonicalFilePath(); return QDir::cleanPath(canonical.isEmpty() ? info.absoluteFilePath() : canonical).toCaseFolded(); }
QString BatchController::sizeText(qint64 size) { return QLocale().formattedDataSize(size); }
bool BatchController::canStart() const { return !busy_ && pendingCount() > 0; }
int BatchController::pendingCount() const { int count=0; for (const auto& job : queue_.jobs()) if (job.state == JobQueueModel::Job::Pending) ++count; return count; }
int BatchController::cancelledCount() const { int count=0; for (const auto& job : queue_.jobs()) if (job.state == JobQueueModel::Job::Cancelled) ++count; return count; }
QString BatchController::activeName() const { const auto* job = queue_.job(activeId_); return job ? QFileInfo(job->input).fileName() : QString{}; }
int BatchController::overallProgress() const { return total_ ? (done_ * 100 + (queue_.job(activeId_) ? queue_.job(activeId_)->progress : 0)) / total_ : 0; }
void BatchController::setOutputFolder(const QString& folder) {
    if (busy_) return;
    const QUrl url(folder);
    const QString normalized = url.isLocalFile() ? url.toLocalFile() : folder.trimmed();
    if (normalized == outputFolder_) return;
    outputFolder_ = normalized;
    for (auto& job : queue_.jobs())
        if (job.state == JobQueueModel::Job::Pending) job.output.clear();
    regenerateOutputs();
    status_ = "Output folder changed; pending output names were regenerated.";
    emit stateChanged();
}
void BatchController::setOperation(int value) {
    if (busy_ || value == operation_) return;
    operation_ = value;
    for (auto& job : queue_.jobs()) {
        if (job.state != JobQueueModel::Job::Pending) continue;
        job.decode = operation_ == Restore || (operation_ == Auto && isArchive(job.input));
        job.output.clear();
    }
    regenerateOutputs();
    status_ = "Operation changed; pending output names were regenerated.";
    emit stateChanged();
}
void BatchController::addFiles(const QStringList& files) {
    if (busy_) return;
    QSet<QString> known; for (const auto& job : queue_.jobs()) known.insert(pathKey(job.input));
    int added=0, skipped=0;
    for (const auto& item : files) { const QString path = item.startsWith("file:") ? QUrl(item).toLocalFile() : item; QFileInfo info(path); if (!info.isFile() || known.contains(pathKey(path))) { ++skipped; continue; }
        JobQueueModel::Job job; job.input=info.absoluteFilePath(); job.size=info.size(); job.decode=operation_ == Restore || (operation_ == Auto && isArchive(path)); queue_.append(std::move(job)); known.insert(pathKey(path)); ++added; }
    regenerateOutputs(); status_ = added ? QString("%1 file(s) added%2.").arg(added).arg(skipped ? QString(" %1 skipped.").arg(skipped) : QString{}) : "No new readable files were added."; emit stateChanged();
}
void BatchController::addUrls(const QVariantList& urls) {
    QStringList paths;
    for (const auto& value : urls) {
        const QUrl url(value.toString());
        paths.push_back(url.isLocalFile() ? url.toLocalFile() : value.toString());
    }
    addFiles(paths);
}
void BatchController::requestClose() {
    closing_ = true;
    if (busy_) cancel(); else emit closeReady();
}
void BatchController::regenerateOutputs() {
    if (busy_) return;
    QSet<QString> reserved;
    for (const auto& job : queue_.jobs()) { reserved.insert(pathKey(job.input)); if (job.state != JobQueueModel::Job::Pending || !job.output.isEmpty()) reserved.insert(pathKey(job.output)); }
    for (auto& job : queue_.jobs()) if (job.state == JobQueueModel::Job::Pending && job.output.isEmpty()) {
        QString name = QFileInfo(job.input).fileName(); if (!job.decode) name += ".huf"; else if (name.endsWith(".huf", Qt::CaseInsensitive)) name.chop(4); else name += ".decoded";
        const QString base=QDir(outputFolder_.isEmpty()? QFileInfo(job.input).absolutePath():outputFolder_).absoluteFilePath(name.isEmpty()?"restored":name); QString candidate=base; int suffix=1;
        while (QFileInfo::exists(candidate) || reserved.contains(pathKey(candidate))) candidate=base+"."+QString::number(suffix++);
        job.output=candidate; reserved.insert(pathKey(candidate)); }
    queue_.refresh();
}
void BatchController::remove(const QStringList& ids) { if (!busy_) { queue_.removeIds(ids); emit stateChanged(); } }
void BatchController::clearCompleted() { if (!busy_) { queue_.clearCompleted(); emit stateChanged(); } }
void BatchController::retryUnsuccessful() { if (busy_) return; for (auto& job : queue_.jobs()) if (job.state == JobQueueModel::Job::Failed || job.state == JobQueueModel::Job::Cancelled) { job.state=JobQueueModel::Job::Pending; job.progress=0; job.detail.clear(); } queue_.refresh(); status_="Unsuccessful files are queued again."; emit stateChanged(); }
void BatchController::setOutput(const QString& id, const QString& output) { auto* job=queue_.job(id); if (!busy_ && job && job->state == JobQueueModel::Job::Pending) { job->output=output.trimmed(); queue_.refresh(); } }
void BatchController::setBusy(bool value) { if (busy_ == value) return; busy_=value; emit busyChanged(); emit stateChanged(); }
void BatchController::start() { if (!canStart()) { status_="Add files or retry unsuccessful items to start a batch."; emit stateChanged(); return; } if (!outputFolder_.isEmpty() && !QFileInfo(outputFolder_).isDir()) { status_="Choose an existing output folder, or leave it empty."; emit stateChanged(); return; } total_=pendingCount(); done_=successCount_=failedCount_=0; stopRequested_=false; setBusy(true); beginNext(); }
void BatchController::beginNext() {
    if (stopRequested_) { finish(); return; } activeId_.clear();
    for (const auto& job : queue_.jobs()) if (job.state == JobQueueModel::Job::Pending) { activeId_=job.id.toString(QUuid::WithoutBraces); break; }
    if (activeId_.isEmpty()) { finish(); return; }
    auto* job=queue_.job(activeId_); job->state=JobQueueModel::Job::Running; job->progress=0; job->detail.clear(); queue_.setActiveId(activeId_); status_="Starting "+QFileInfo(job->input).fileName()+"..."; emit stateChanged();
    QString error; if (job->output.isEmpty()) error="Choose a new output filename."; else if (QFileInfo::exists(job->output)) error="Output exists. Choose a new filename."; else for (const auto& other: queue_.jobs()) if (pathKey(job->output)==pathKey(other.input)) { error="Output conflicts with a queued source."; break; }
    if (!error.isEmpty()) { bitfold::OperationResult result; result.message=error.toStdString(); complete(result); QMetaObject::invokeMethod(this,&BatchController::beginNext,Qt::QueuedConnection); return; }
    cancel_=std::make_shared<std::atomic_bool>(false); thread_=new QThread(this); auto* worker=new Worker(job->decode,pathOf(job->input),pathOf(job->output),cancel_); worker->moveToThread(thread_);
    connect(thread_,&QThread::started,worker,&Worker::run); connect(worker,&Worker::progress,this,[this](const bitfold::Progress& progress){ auto* active=queue_.job(activeId_); if (!active) return; active->progress=progress.percent; status_=QString::fromLatin1(bitfold::stageName(progress.stage))+" · "+QFileInfo(active->input).fileName(); queue_.refresh(); emit stateChanged(); });
    connect(worker,&Worker::result,this,&BatchController::complete); connect(worker,&Worker::finished,thread_,&QThread::quit,Qt::DirectConnection); connect(thread_,&QThread::finished,worker,&QObject::deleteLater); connect(thread_,&QThread::finished,this,[this]{ thread_->wait(); thread_->deleteLater(); thread_=nullptr; beginNext(); }); thread_->start();
}
void BatchController::complete(const bitfold::OperationResult& result) { auto* job=queue_.job(activeId_); if (!job) return; ++done_; if (result.status != bitfold::Status::Success) { job->state=result.status==bitfold::Status::Cancelled?JobQueueModel::Job::Cancelled:JobQueueModel::Job::Failed; if (job->state==JobQueueModel::Job::Failed) ++failedCount_; job->detail=QString::fromStdString(result.message); } else { ++successCount_; job->state=JobQueueModel::Job::Completed; job->progress=100; lastOutput_=job->output; job->originalBytes=job->decode?result.outputBytes:result.inputBytes; job->archiveBytes=job->decode?result.inputBytes:result.outputBytes; job->elapsed=result.elapsedSeconds; job->detail="Original: "+bytes(job->originalBytes)+"\nArchive: "+bytes(job->archiveBytes)+"\nEngine time: "+QString::number(job->elapsed,'f',3)+" s\nSaved to: "+job->output; } queue_.refresh(); emit stateChanged(); }
void BatchController::finish() { queue_.setActiveId({}); const int cancelled=done_-successCount_-failedCount_; status_=stopRequested_?QString("Batch cancelled. %1 complete, %2 failed, %3 cancelled.").arg(successCount_).arg(failedCount_).arg(cancelled):QString("Batch complete. %1 complete, %2 failed.").arg(successCount_).arg(failedCount_); activeId_.clear(); setBusy(false); if (closing_) emit closeReady(); }
void BatchController::cancel() { if (busy_) { stopRequested_=true; if (cancel_) cancel_->store(true); status_="Cancelling current file…"; emit stateChanged(); } }
void BatchController::openOutputFolder(const QString& id) { const auto* job=queue_.job(id); const auto target=job && job->state==JobQueueModel::Job::Completed?job->output:lastOutput_; if (!target.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(target).absolutePath())); }
void BatchController::copyOutputPath(const QString& id) { if (const auto* job = queue_.job(id)) QGuiApplication::clipboard()->setText(job->output); }
void BatchController::setTheme(const QString& value) { QSettings().setValue("theme",value); }
QString BatchController::theme() const { return QSettings().value("theme","system").toString(); }
