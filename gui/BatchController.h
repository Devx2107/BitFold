#pragma once

#include "Worker.h"
#include <QAbstractListModel>
#include <QSettings>
#include <QThread>
#include <QUuid>
#include <QUrl>
#include <memory>
#include <vector>

class JobQueueModel final : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, InputRole, OutputRole, SizeRole,
                SizeTextRole, OperationRole, StateRole, StatusRole, ProgressRole,
                DetailRole, CanEditRole, IsActiveRole, OriginalBytesRole, ArchiveBytesRole,
                ElapsedRole, SavingsRole };
    struct Job {
        QUuid id = QUuid::createUuid();
        QString input, output, detail;
        qint64 size = 0;
        bool decode = false;
        bool archiveDetected = false, customOutput = false;
        quint64 settingsRevision = 0;
        QString inputKey, outputKey;
        enum State { Pending, Running, Completed, Failed, Cancelled } state = Pending;
        int progress = 0;
        quint64 originalBytes = 0, archiveBytes = 0;
        double elapsed = 0.0;
    };

    explicit JobQueueModel(QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    const Job* job(const QString& id) const;
    Job* job(const QString& id);
    std::vector<Job>& jobs() { return jobs_; }
    const std::vector<Job>& jobs() const { return jobs_; }
    void append(Job job);
    void applyPrepared(std::vector<Job> jobs);
    void refresh();
    void refreshJob(const QString& id);
    void replace(std::vector<Job> jobs);
    void removeIds(const QStringList& ids);
    void clearCompleted();
    void setActiveId(const QString& id);
    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE QVariantMap getById(const QString& id) const;

private:
    std::vector<Job> jobs_;
    QString activeId_;
};

class BatchController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(JobQueueModel* queue READ queue CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool preparing READ preparing NOTIFY stateChanged)
    Q_PROPERTY(int preparationProgress READ preparationProgress NOTIFY stateChanged)
    Q_PROPERTY(bool cancelling READ cancelling NOTIFY stateChanged)
    Q_PROPERTY(bool canStart READ canStart NOTIFY stateChanged)
    Q_PROPERTY(QString status READ status NOTIFY stateChanged)
    Q_PROPERTY(QString activeName READ activeName NOTIFY stateChanged)
    Q_PROPERTY(int overallProgress READ overallProgress NOTIFY stateChanged)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY stateChanged)
    Q_PROPERTY(int queueCount READ queueCount NOTIFY stateChanged)
    Q_PROPERTY(int successCount READ successCount NOTIFY stateChanged)
    Q_PROPERTY(int failedCount READ failedCount NOTIFY stateChanged)
    Q_PROPERTY(int cancelledCount READ cancelledCount NOTIFY stateChanged)
    Q_PROPERTY(QString outputFolder READ outputFolder WRITE setOutputFolder NOTIFY stateChanged)
    Q_PROPERTY(int operation READ operation WRITE setOperation NOTIFY stateChanged)
public:
    enum Operation { Compress = 0, Restore = 1, Auto = 2 };
    Q_ENUM(Operation)
    explicit BatchController(QObject* parent = nullptr);
    ~BatchController() override;
    JobQueueModel* queue() { return &queue_; }
    bool busy() const { return busy_; }
    bool preparing() const { return preparing_; }
    int preparationProgress() const { return preparationProgress_; }
    bool cancelling() const { return busy_ && stopRequested_; }
    bool canStart() const;
    QString status() const { return status_; }
    QString activeName() const;
    int overallProgress() const;
    int pendingCount() const;
    int queueCount() const { return queue_.rowCount(); }
    int successCount() const;
    int failedCount() const;
    int cancelledCount() const;
    QString outputFolder() const { return preparing_ ? preparationFolder_ : outputFolder_; }
    int operation() const { return preparing_ ? preparationOperation_ : operation_; }
    void setOutputFolder(const QString& folder);
    void setOperation(int operation);
    Q_INVOKABLE void addFiles(const QStringList& files);
    Q_INVOKABLE void addUrls(const QList<QUrl>& urls);
    Q_INVOKABLE void requestClose();
    Q_INVOKABLE void remove(const QStringList& ids);
    Q_INVOKABLE void clearCompleted();
    Q_INVOKABLE void retryUnsuccessful();
    Q_INVOKABLE void setOutput(const QString& id, const QString& output);
    Q_INVOKABLE void start();
    Q_INVOKABLE void startWithOutputFolder(const QString& folder);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void openOutputFolder(const QString& id);
    Q_INVOKABLE void copyOutputPath(const QString& id);
    Q_INVOKABLE void setTheme(const QString& theme);
    Q_INVOKABLE QString theme() const;
signals:
    void stateChanged();
    void busyChanged();
    void closeReady();
private:
    JobQueueModel queue_;
    QThread* thread_ = nullptr;
    std::shared_ptr<std::atomic_bool> cancel_;
    QString activeId_, lastOutput_, outputFolder_, status_ = "Add files to get started.";
    int operation_ = Auto, total_ = 0, done_ = 0, successCount_ = 0, failedCount_ = 0;
    bool busy_ = false, stopRequested_ = false, closing_ = false;
    bool preparing_ = false;
    int preparationProgress_ = 0, preparationOperation_ = Auto;
    QString preparationFolder_;
    quint64 settingsRevision_ = 0;
    enum class Prepare { Add, Settings, Retry, Start };
    void prepare(Prepare kind, const QStringList& files, const QString& folder, int operation, bool startAfter = false);
    void beginNext();
    void finish();
    void setBusy(bool busy);
    void complete(const bitfold::OperationResult& result);
};
