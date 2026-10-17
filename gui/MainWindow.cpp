#include "MainWindow.h"
#include "ui_MainWindow.h"
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMimeData>
#include <QTimer>
#include <QUrl>
#include <QLocale>

namespace {
std::filesystem::path pathOf(const QString& text) { return std::filesystem::path(text.toStdWString()); }
QString bytes(std::uint64_t count) { return QLocale().toString(static_cast<qulonglong>(count)) + " bytes"; }
}
MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), ui_(std::make_unique<Ui::MainWindow>()) {
    ui_->setupUi(this);
    setAcceptDrops(true);
    setWindowIcon(QIcon(":/bitfold.png"));
    qRegisterMetaType<bitfold::Progress>();
    qRegisterMetaType<bitfold::OperationResult>();
    connect(ui_->inputBrowse, &QPushButton::clicked, this, [this] {
        const auto path = QFileDialog::getOpenFileName(this, "Select input file");
        if (!path.isEmpty()) selectInput(path);
    });
    connect(ui_->inputPath, &QLineEdit::editingFinished, this, [this] { selectInput(ui_->inputPath->text()); });
    connect(ui_->outputBrowse, &QPushButton::clicked, this, [this] {
        const auto path = QFileDialog::getSaveFileName(this, "Choose a NEW output filename", ui_->outputPath->text(),
                                                      "All files (*)", nullptr, QFileDialog::DontConfirmOverwrite);
        if (path.isEmpty()) return;
        if (QFileInfo::exists(path)) { ui_->statusLabel->setText("That output already exists. Choose a new filename."); return; }
        ui_->outputPath->setText(path);
    });
    connect(ui_->mode, &QComboBox::currentIndexChanged, this, [this] { suggestOutput(); });
    connect(ui_->startButton, &QPushButton::clicked, this, &MainWindow::start);
    connect(ui_->cancelButton, &QPushButton::clicked, this, &MainWindow::cancel);
    setBusy(false);
    setStyleSheet("QMainWindow { background: #101820; } QWidget { color: #eaf0f5; font-size: 14px; }"
                  "QLabel#title { font-size: 30px; font-weight: 700; } QLabel#subtitle { color: #a7b8c8; }"
                  "QLineEdit, QComboBox, QTextEdit { background: #1d2a36; border: 1px solid #435566; border-radius: 6px; padding: 8px; }"
                  "QPushButton { background: #263b4c; border: 1px solid #52697c; border-radius: 6px; padding: 10px 16px; }"
                  "QPushButton:hover { background: #36536a; } QPushButton:disabled { color: #71808d; border-color: #303d49; }"
                  "QPushButton#startButton { background: #167b70; font-weight: 600; }"
                  "QProgressBar { border: 1px solid #435566; border-radius: 5px; text-align: center; min-height: 22px; }"
                  "QProgressBar::chunk { background: #167b70; } QTextEdit { font-family: 'Segoe UI'; }");
}
MainWindow::~MainWindow() {
    // Normal closure is asynchronous. This fallback also protects programmatic destruction.
    if (thread_) { cancel_->store(true); thread_->quit(); thread_->wait(); }
}
void MainWindow::selectInput(const QString& path) {
    if (thread_) return;
    ui_->inputPath->setText(path);
    QFile file(path);
    bool huf = false;
    if (file.open(QIODevice::ReadOnly)) huf = file.read(4) == "HUF1";
    ui_->mode->setCurrentIndex(huf || path.endsWith(".huf", Qt::CaseInsensitive) ? 1 : 0);
    suggestOutput();
    ui_->statusLabel->setText(huf ? "HUF1 detected. Ready to restore." : "Ready. Files are never overwritten.");
}
void MainWindow::suggestOutput() {
    if (thread_ || ui_->inputPath->text().isEmpty()) return;
    QString base = ui_->inputPath->text();
    if (ui_->mode->currentIndex() == 0) base += ".huf";
    else if (base.endsWith(".huf", Qt::CaseInsensitive)) base.chop(4);
    else base += ".decoded";
    if (QFileInfo(base).fileName().isEmpty()) base += "restored";
    QString candidate = base;
    int suffix = 1;
    while (QFileInfo::exists(candidate)) candidate = base + "." + QString::number(suffix++);
    ui_->outputPath->setText(candidate);
}
void MainWindow::setBusy(bool busy) {
    ui_->inputPath->setEnabled(!busy); ui_->outputPath->setEnabled(!busy);
    ui_->inputBrowse->setEnabled(!busy); ui_->outputBrowse->setEnabled(!busy);
    ui_->mode->setEnabled(!busy); ui_->startButton->setEnabled(!busy);
    ui_->cancelButton->setEnabled(busy);
}
void MainWindow::start() {
    if (thread_) return;
    const auto source = ui_->inputPath->text();
    const auto destination = ui_->outputPath->text();
    if (!QFileInfo(source).isFile() || destination.isEmpty()) {
        ui_->statusLabel->setText("Choose a readable input file and a new output filename."); return;
    }
    if (QFileInfo::exists(destination)) { ui_->statusLabel->setText("Output exists. Choose a new filename."); return; }
    runningDecode_ = ui_->mode->currentIndex() == 1;
    cancel_ = std::make_shared<std::atomic_bool>(false);
    thread_ = new QThread(this);
    auto* worker = new Worker(runningDecode_, pathOf(source), pathOf(destination), cancel_);
    worker->moveToThread(thread_);
    connect(thread_, &QThread::started, worker, &Worker::run);
    connect(worker, &Worker::progress, this, [this](const bitfold::Progress& p) {
        ui_->progressBar->setValue(p.percent);
        if (!cancel_->load()) ui_->statusLabel->setText(QString::fromLatin1(bitfold::stageName(p.stage)) + "...");
    });
    connect(worker, &Worker::result, this, &MainWindow::showResult);
    // quit() is thread-safe; direct delivery avoids relying on the GUI event loop at shutdown.
    connect(worker, &Worker::finished, thread_, &QThread::quit, Qt::DirectConnection);
    connect(thread_, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread_, &QThread::finished, this, [this] {
        thread_->wait();
        thread_->deleteLater(); thread_ = nullptr;
        setBusy(false);
        if (closing_) QTimer::singleShot(0, this, &QWidget::close);
    });
    ui_->results->clear(); ui_->progressBar->setValue(0);
    ui_->statusLabel->setText("Starting...");
    setBusy(true); thread_->start();
}
void MainWindow::cancel() {
    if (!thread_) return;
    cancel_->store(true, std::memory_order_relaxed);
    ui_->cancelButton->setEnabled(false); ui_->statusLabel->setText("Cancelling... waiting for safe cleanup.");
}
void MainWindow::showResult(const bitfold::OperationResult& r) {
    ui_->statusLabel->setText(QString::fromStdString(r.message));
    if (r.status != bitfold::Status::Success) {
        QString detail = QString::fromStdString(r.message);
        if (!r.leftoverTemporary.empty()) detail += "\nTemporary file: " + QString::fromStdWString(r.leftoverTemporary.native());
        ui_->results->setPlainText(detail); return;
    }
    const auto original = runningDecode_ ? r.outputBytes : r.inputBytes;
    const auto archive = runningDecode_ ? r.inputBytes : r.outputBytes;
    QString ratio = "N/A", saving = "N/A";
    if (original) {
        const double percent = static_cast<double>(archive) / static_cast<double>(original) * 100;
        ratio = QString::number(percent, 'f', 2) + "%";
        saving = QString::number(100 - percent, 'f', 2) + "%";
    }
    ui_->progressBar->setValue(100);
    ui_->results->setPlainText("Original: " + bytes(original) + "\nArchive (including header): " + bytes(archive) +
        "\nArchive / original: " + ratio + "\nSpace saved: " + saving +
        "\nEngine time: " + QString::number(r.elapsedSeconds, 'f', 3) + " s\n\nSaved to: " + ui_->outputPath->text() +
        (archive > original ? "\n\nThis file grew. Small or already-compressed inputs may not shrink." : ""));
}
void MainWindow::closeEvent(QCloseEvent* event) {
    if (thread_) { closing_ = true; cancel(); event->ignore(); }
    else event->accept();
}
void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (!thread_ && event->mimeData()->hasUrls()) event->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent* event) {
    if (thread_) return;
    const auto urls = event->mimeData()->urls();
    if (urls.size() != 1 || !urls.front().isLocalFile() || !QFileInfo(urls.front().toLocalFile()).isFile()) {
        ui_->statusLabel->setText("Drop exactly one local file. Folders are not supported."); return;
    }
    selectInput(urls.front().toLocalFile()); event->acceptProposedAction();
}
