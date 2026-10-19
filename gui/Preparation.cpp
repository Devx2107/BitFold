#include "Preparation.h"
#include "platform/windows_files.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace {
using Job = JobQueueModel::Job;
void check(const std::atomic_bool& cancel) {
    if (cancel.load(std::memory_order_relaxed))
        throw bitfold::Error(bitfold::ErrorCode::Cancelled, "Preparation cancelled.");
}
bool isArchive(const QString& path) {
    QFile file(path);
    return (file.open(QIODevice::ReadOnly) && file.read(4) == "HUF1") || path.endsWith(".huf", Qt::CaseInsensitive);
}
QString inputKey(const QString& path) {
    QFileInfo info(path);
    const auto canonical = info.canonicalFilePath();
    return QDir::cleanPath(canonical.isEmpty() ? info.absoluteFilePath() : canonical).toCaseFolded();
}
QString restoredName(QString name) {
    static const QRegularExpression suffix(QStringLiteral("\\.huf(?:\\.[0-9]+)?$"), QRegularExpression::CaseInsensitiveOption);
    const auto match = suffix.match(name);
    if (match.hasMatch()) name.truncate(match.capturedStart()); else name += ".decoded";
    return name.isEmpty() ? QStringLiteral("restored") : name;
}
void reset(Job& job) {
    job.state = Job::Pending; job.progress = 0; job.detail.clear();
    job.originalBytes = job.archiveBytes = 0; job.elapsed = 0;
}
class Names {
    struct Folder { QString key; qsizetype limit; };
    QHash<QString, Folder> folders_;
    QHash<QString, quint64> next_;
    QSet<QString> reserved_;
    const std::atomic_bool& cancel_;
    Folder folder(const QString& path) {
        const auto absolute = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
        const auto lookup = absolute.toCaseFolded();
        auto found = folders_.constFind(lookup);
        if (found != folders_.cend()) return *found;
        QFileInfo info(absolute);
        if (!info.isDir()) throw bitfold::Error(bitfold::ErrorCode::InvalidPath, "Choose an existing output directory.");
        const auto canonical = info.canonicalFilePath();
        Folder value{(canonical.isEmpty() ? absolute : canonical).toCaseFolded(),
            static_cast<qsizetype>(bitfold::outputNameLimit(std::filesystem::path(absolute.toStdWString())))};
        folders_.insert(lookup, value);
        return value;
    }
    static QString fit(const QString& name, const QString& archiveSuffix, quint64 number, qsizetype limit) {
        const auto dot = name.lastIndexOf('.');
        const auto split = dot > 0 ? dot : name.size();
        const auto suffix = (number ? " (" + QString::number(number) + ")" : QString{}) + name.mid(split) + archiveSuffix;
        const auto budget = limit - suffix.size();
        if (budget < 1) throw bitfold::Error(bitfold::ErrorCode::InvalidPath,
            "The filename extension is too long. Choose a shorter output filename.");
        auto stem = name.left(std::min(split, budget));
        if (!stem.isEmpty() && stem.at(stem.size() - 1).isHighSurrogate()) stem.chop(1);
        if (stem.isEmpty()) throw bitfold::Error(bitfold::ErrorCode::InvalidPath, "Choose a shorter output filename.");
        return stem + suffix;
    }
public:
    explicit Names(const std::atomic_bool& cancel) : cancel_(cancel) {}
    QString key(const QString& path) {
        const QFileInfo info(path);
        // Canonicalize each directory once, not each unused collision candidate.
        const auto dir = folder(info.absolutePath());
        return dir.key + '/' + info.fileName().toCaseFolded();
    }
    void reserveKey(const QString& key) { reserved_.insert(key); }
    QString allocate(const Job& job, const QString& destination) {
        const auto sourceName = QFileInfo(job.input).fileName();
        const auto name = job.decode ? restoredName(sourceName) : sourceName;
        const QString suffix = job.decode ? QString{} : QStringLiteral(".huf");
        const QDir dir(destination.isEmpty() ? QFileInfo(job.input).absolutePath() : destination);
        const auto constraints = folder(dir.absolutePath());
        const auto group = constraints.key + '/' + fit(name, suffix, 0, constraints.limit).toCaseFolded();
        auto& next = next_[group];
        for (;;) {
            check(cancel_);
            const auto filename = fit(name, suffix, next++, constraints.limit);
            const auto key = constraints.key + '/' + filename.toCaseFolded();
            if (reserved_.contains(key)) continue;
            const auto candidate = dir.absoluteFilePath(filename);
            const QFileInfo info(candidate);
            if (info.exists() || info.isSymLink()) continue;
            reserved_.insert(key);
            return candidate;
        }
    }
};
}
PreparationResult prepareQueue(PreparationRequest request, const std::atomic_bool& cancel,
    const std::function<void(int)>& progress) {
    PreparationResult result;
    try {
        Names names(cancel);
        QSet<QString> known;
        const auto originalCount = request.jobs.size();
        const auto units = std::max<qsizetype>(1, static_cast<qsizetype>(originalCount) * 2 + request.files.size() * 2);
        qsizetype done = 0;
        auto tick = [&] { check(cancel); progress(static_cast<int>(std::min<qsizetype>(99, ++done * 100 / units))); };
        for (auto& job : request.jobs) {
            check(cancel);
            job.inputKey = inputKey(job.input);
            known.insert(job.inputKey); names.reserveKey(job.inputKey);
            const bool retry = request.kind == PreparationKind::Retry && (job.state == Job::Failed || job.state == Job::Cancelled);
            if (retry) reset(job);
            if (job.state == Job::Pending && (retry || job.settingsRevision != request.revision)) {
                job.archiveDetected = isArchive(job.input);
                job.decode = request.operation == BatchController::Restore ||
                    (request.operation == BatchController::Auto && job.archiveDetected);
                if (job.settingsRevision != request.revision || !job.customOutput) {
                    job.output.clear(); job.customOutput = false;
                }
                job.settingsRevision = request.revision;
            }
            tick();
        }
        for (const auto& item : request.files) {
            check(cancel);
            const auto path = item.startsWith("file:") ? QUrl(item).toLocalFile() : item;
            const QFileInfo info(path);
            if (!info.isFile()) { ++result.skipped; tick(); continue; }
            const auto key = inputKey(path);
            if (known.contains(key)) { ++result.skipped; tick(); continue; }
            Job job; job.input = info.absoluteFilePath(); job.inputKey = key; job.size = info.size();
            job.archiveDetected = isArchive(path);
            job.decode = request.operation == BatchController::Restore || (request.operation == BatchController::Auto && job.archiveDetected);
            job.settingsRevision = request.revision;
            known.insert(key); names.reserveKey(key); request.jobs.push_back(std::move(job)); ++result.added; tick();
        }
        // Reserve every pre-existing destination before assigning any new one.
        for (auto& job : request.jobs) {
            check(cancel);
            if (!job.output.isEmpty()) {
                try { job.outputKey = names.key(job.output); }
                catch (const bitfold::Error&) {
                    // Let the operation report invalid explicit destinations individually.
                    job.outputKey = QDir::cleanPath(QFileInfo(job.output).absoluteFilePath()).toCaseFolded();
                }
                names.reserveKey(job.outputKey);
            }
        }
        for (auto& job : request.jobs) {
            check(cancel);
            if (job.state == Job::Pending && job.output.isEmpty() && !job.customOutput) {
                try { job.output = names.allocate(job, request.folder); job.outputKey = names.key(job.output); }
                catch (const bitfold::Error& error) {
                    if (error.code == bitfold::ErrorCode::Cancelled) throw;
                    job.state = Job::Failed; job.detail = QString::fromStdString(error.what());
                }
            }
            tick();
        }
        result.jobs = std::move(request.jobs);
        progress(100);
    } catch (const bitfold::Error& error) {
        result.cancelled = error.code == bitfold::ErrorCode::Cancelled;
        if (!result.cancelled) result.error = QString::fromStdString(error.what());
    } catch (const std::exception& error) { result.error = QString::fromUtf8(error.what()); }
    catch (...) { result.error = "Could not prepare the file queue."; }
    return result;
}
