#pragma once
#include "Worker.h"
#include <QMainWindow>
#include <QThread>
#include <memory>
QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE
class MainWindow final : public QMainWindow {
    Q_OBJECT
    std::unique_ptr<Ui::MainWindow> ui_;
    QThread* thread_ = nullptr;
    std::shared_ptr<std::atomic_bool> cancel_;
    bool closing_ = false;
    bool runningDecode_ = false;
    void selectInput(const QString& path);
    void suggestOutput();
    void setBusy(bool busy);
    void start();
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
