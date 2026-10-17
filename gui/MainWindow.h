#pragma once
#include "Worker.h"
#include <QMainWindow>
#include <QThread>
#include <QStringList>
#include <memory>
#include <vector>
QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE
class MainWindow final : public QMainWindow {
    Q_OBJECT
    enum class JobState { Pending, Running, Completed, Failed, Cancelled };
    struct Job {
        QString input, output, detail;
        bool decode = false;
        JobState state = JobState::Pending;
        int percent = 0;
    };
    std::unique_ptr<Ui::MainWindow> ui_;
    std::vector<Job> jobs_;
    QThread* thread_ = nullptr;
    std::shared_ptr<std::atomic_bool> cancel_;
    bool closing_ = false;
    bool batchRunning_ = false;
    bool stopRequested_ = false;
    int activeRow_ = -1;
    int batchTotal_ = 0, batchDone_ = 0, batchSuccess_ = 0, batchFailed_ = 0;
    QString lastOutput_;
    QString appliedFolder_;
    void selectInput(const QString& path);
    void addFiles(const QStringList& paths);
    void suggestOutputs();
    void updateOutputFolder();
    void refreshQueue();
    void showSelection();
    void saveSelectedOutput();
    void setBusy(bool busy);
    void start();
    void startNext();
    void finishBatch();
    void cancel();
    void showResult(const bitfold::OperationResult& result);
protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;
};
