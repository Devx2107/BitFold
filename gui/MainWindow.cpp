#include "MainWindow.h"
#include "ui_MainWindow.h"
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QLocale>
#include <QMimeData>
#include <QSet>
#include <QSignalBlocker>
#include <QTimer>
#include <QUrl>
#include <algorithm>

namespace {
std::filesystem::path pathOf(const QString& text) { return std::filesystem::path(text.toStdWString()); }
QString bytes(std::uint64_t count) { return QLocale().toString(static_cast<qulonglong>(count)) + " bytes"; }
QString readableSize(qint64 size) { return QLocale().formattedDataSize(size); }
QString pathKey(const QString& path) {
    const QFileInfo info(path);
    const auto canonical = info.canonicalFilePath();
    return QDir::cleanPath(canonical.isEmpty() ? info.absoluteFilePath() : canonical).toCaseFolded();
}
bool isArchive(const QString& path) {
    QFile file(path);
    return (file.open(QIODevice::ReadOnly) && file.read(4) == "HUF1") || path.endsWith(".huf", Qt::CaseInsensitive);
}
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), ui_(std::make_unique<Ui::MainWindow>()) {
    ui_->setupUi(this);
    setAcceptDrops(true);
    setWindowIcon(QIcon(":/bitfold.png"));
    qRegisterMetaType<bitfold::Progress>();
    qRegisterMetaType<bitfold::OperationResult>();
    ui_->queueTable->verticalHeader()->hide();
    ui_->queueTable->verticalHeader()->setDefaultSectionSize(48);
    ui_->queueTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < 4; ++column)
        ui_->queueTable->horizontalHeader()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    ui_->queueTable->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    ui_->queueTable->setWordWrap(false);
    ui_->queueTable->setTextElideMode(Qt::ElideMiddle);
    // Let file drops reach the window instead of inserting URLs into text fields.
    for (auto* edit : {ui_->inputPath, ui_->outputPath, ui_->outputFolder}) edit->setAcceptDrops(false);
    ui_->results->setAcceptDrops(false);
    ui_->queueTable->setAcceptDrops(false);
    connect(ui_->inputBrowse, &QPushButton::clicked, this, [this] {
        addFiles(QFileDialog::getOpenFileNames(this, "Add files to queue"));
    });
    connect(ui_->inputPath, &QLineEdit::editingFinished, this, [this] {
        const int row = ui_->queueTable->currentRow();
        if (row < 0 || ui_->inputPath->text() != jobs_[row].input) selectInput(ui_->inputPath->text());
    });
    connect(ui_->outputPath, &QLineEdit::editingFinished, this, &MainWindow::saveSelectedOutput);
    connect(ui_->outputBrowse, &QPushButton::clicked, this, [this] {
        const auto path = QFileDialog::getSaveFileName(this, "Choose a new output filename", ui_->outputPath->text(),
                                                      "All files (*)", nullptr, QFileDialog::DontConfirmOverwrite);
        if (path.isEmpty()) return;
        if (QFileInfo::exists(path)) { ui_->statusLabel->setText("Output exists. Choose a new filename."); return; }
        ui_->outputPath->setText(path);
        saveSelectedOutput();
    });
    connect(ui_->folderBrowse, &QPushButton::clicked, this, [this] {
        const auto folder = QFileDialog::getExistingDirectory(this, "Save batch outputs to", ui_->outputFolder->text());
        if (!folder.isEmpty()) {
            ui_->outputFolder->setText(folder);
            updateOutputFolder();
        }
    });
    connect(ui_->outputFolder, &QLineEdit::editingFinished, this, &MainWindow::updateOutputFolder);
    connect(ui_->mode, &QComboBox::currentIndexChanged, this, [this] {
        if (batchRunning_ || jobs_.empty()) return;
        for (auto& job : jobs_) if (job.state == JobState::Pending) {
            job.decode = ui_->mode->currentIndex() == 1 || (ui_->mode->currentIndex() == 2 && isArchive(job.input));
            job.output.clear();
        }
        suggestOutputs();
    });
    connect(ui_->queueTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::showSelection);
    connect(ui_->removeButton, &QPushButton::clicked, this, [this] {
        auto rows = ui_->queueTable->selectionModel()->selectedRows();
        std::sort(rows.begin(), rows.end(), [](const QModelIndex& a, const QModelIndex& b) { return a.row() > b.row(); });
        for (const auto& row : rows) jobs_.erase(jobs_.begin() + row.row());
        refreshQueue(); showSelection();
    });
    connect(ui_->clearButton, &QPushButton::clicked, this, [this] {
        jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(), [](const Job& job) {
            return job.state == JobState::Completed;
        }), jobs_.end());
        refreshQueue(); showSelection();
    });
    connect(ui_->retryButton, &QPushButton::clicked, this, [this] {
        for (auto& job : jobs_) if (job.state == JobState::Failed || job.state == JobState::Cancelled) {
            job.state = JobState::Pending; job.percent = 0; job.detail.clear();
        }
        // Keep user-selected output names. Collisions are reported without overwriting.
        refreshQueue(); showSelection();
        ui_->statusLabel->setText("Unsuccessful files are queued again. Review their outputs, then start the batch.");
    });
    connect(ui_->openOutputButton, &QPushButton::clicked, this, [this] {
        const int row = ui_->queueTable->currentRow();
        const auto output = row >= 0 && jobs_[row].state == JobState::Completed ? jobs_[row].output : lastOutput_;
        if (!output.isEmpty() && !QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(output).absolutePath())))
            ui_->statusLabel->setText("Could not open the output folder. You can copy the output path below.");
    });
    connect(ui_->startButton, &QPushButton::clicked, this, &MainWindow::start);
    connect(ui_->cancelButton, &QPushButton::clicked, this, &MainWindow::cancel);
    setStyleSheet(R"(
        QMainWindow, QWidget#centralwidget, QWidget#workspace, QScrollArea { background: #101715; }
        QWidget { color: #e6ede9; font-family: 'Segoe UI'; font-size: 13px; }
        QLabel#title { font-size: 38px; font-weight: 700; }
        QLabel#subtitle { color: #9aafa5; font-size: 14px; }
        QLabel#localBadge { color: #83e6c1; background: #1c3028; border: 1px solid #335346; border-radius: 8px; padding: 10px 14px; font-size: 11px; font-weight: 600; }
        QFrame#settingsCard, QFrame#queueCard, QFrame#activityCard { background: #18221e; border: 1px solid #2d3c34; border-radius: 12px; }
        QLabel#queueTitle, QLabel#activityTitle { font-size: 17px; font-weight: 600; }
        QLabel#modeLabel, QLabel#folderLabel { color: #afc2b7; font-size: 12px; font-weight: 600; }
        QLabel#queueSummary, QLabel#batchSummary, QLabel#dropHint, QLabel#footer { color: #99afa2; font-size: 12px; }
        QLabel#statusLabel { color: #c7d8ce; }
        QLineEdit, QComboBox, QTextEdit { background: #111b16; border: 1px solid #3b4e42; border-radius: 6px; padding: 9px; selection-background-color: #315c46; }
        QLineEdit#inputPath, QLineEdit#outputPath { padding: 6px 9px; }
        QLineEdit:focus, QComboBox:focus, QTextEdit:focus { border: 1px solid #83e6c1; }
        QLineEdit:disabled, QComboBox:disabled { color: #718778; background: #19241d; }
        QComboBox { min-height: 20px; }
        QComboBox::drop-down { width: 24px; border: none; }
        QComboBox::down-arrow { image: url(:/chevron.xpm); width: 12px; height: 8px; }
        QComboBox QAbstractItemView { background: #203027; color: #e6ede9; selection-background-color: #315c46; }
        QPushButton { background: #25372c; border: 1px solid #3f5747; border-radius: 7px; padding: 10px 14px; font-weight: 600; }
        QPushButton#outputBrowse, QPushButton#openOutputButton { padding: 7px 14px; }
        QPushButton:hover { background: #314c3c; border-color: #6d9c81; }
        QPushButton:pressed { background: #182b20; }
        QPushButton:focus { border: 2px solid #a8f4d4; }
        QPushButton#startButton { background: #83e6c1; color: #102a1e; border-color: #83e6c1; }
        QPushButton#startButton:hover { background: #acf2d7; }
        QPushButton#startButton:pressed { background: #60cfa5; }
        QPushButton#removeButton, QPushButton#clearButton, QPushButton#retryButton { background: transparent; }
        QPushButton:disabled, QPushButton#startButton:disabled { color: #6d8274; background: #1e2b23; border-color: #2e4034; }
        QTableWidget { background: #18221e; alternate-background-color: #1c2821; border: none; selection-background-color: #2b4b39; selection-color: #f2fff7; outline: 0; }
        QTableWidget::item { padding: 8px; border-bottom: 1px solid #293b30; }
        QTableWidget::item:focus { border: 1px solid #83e6c1; }
        QHeaderView::section { background: #18221e; color: #8fa998; border: none; border-bottom: 1px solid #3b4e42; padding: 10px 8px; font-size: 11px; font-weight: 600; }
        QProgressBar { background: #101a14; border: none; border-radius: 5px; text-align: center; min-height: 19px; color: #f4fff8; font-size: 11px; }
        QProgressBar::chunk { background: #327457; border-radius: 5px; }
        QTextEdit { background: #131e17; color: #b9cec0; border: none; padding: 8px; font-size: 12px; }
        QScrollBar:vertical { background: #111b16; width: 12px; margin: 0; }
        QScrollBar::handle:vertical { background: #405d4c; min-height: 24px; border-radius: 5px; }
        QScrollBar:horizontal { background: #111b16; height: 12px; margin: 0; }
        QScrollBar::handle:horizontal { background: #405d4c; min-width: 24px; border-radius: 5px; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
        QScrollBar::add-page, QScrollBar::sub-page { background: none; }
        QToolTip { background: #283d30; color: #effff4; border: 1px solid #6d9c81; padding: 6px; }
    )");
    refreshQueue();
    setBusy(false);
}

MainWindow::~MainWindow() {
    if (thread_) { cancel_->store(true); thread_->quit(); thread_->wait(); }
}

void MainWindow::selectInput(const QString& path) {
    if (batchRunning_ || path.isEmpty()) return;
    if (!QFileInfo(path).isFile()) {
        ui_->statusLabel->setText("Choose a readable local file. Folders are not supported."); return;
    }
    addFiles({path});
    const auto key = pathKey(path);
    for (int row = 0; row < static_cast<int>(jobs_.size()); ++row)
        if (pathKey(jobs_[row].input) == key) { ui_->queueTable->selectRow(row); break; }
}

void MainWindow::addFiles(const QStringList& paths) {
    if (batchRunning_ || paths.isEmpty()) return;
    updateOutputFolder();
    QSet<QString> known;
    for (const auto& job : jobs_) known.insert(pathKey(job.input));
    int added = 0, skipped = 0;
    for (const auto& path : paths) {
        const QFileInfo info(path);
        if (!info.isFile() || known.contains(pathKey(path))) { ++skipped; continue; }
        Job job;
        job.input = info.absoluteFilePath();
        job.decode = ui_->mode->currentIndex() == 1 || (ui_->mode->currentIndex() == 2 && isArchive(path));
        jobs_.push_back(job); known.insert(pathKey(path)); ++added;
    }
    // Generate names only for newly added files, preserving existing custom outputs.
    suggestOutputs();
    if (added) ui_->queueTable->selectRow(static_cast<int>(jobs_.size()) - added);
    ui_->statusLabel->setText(QString("%1 file(s) added%2. Originals are always kept.").arg(added)
        .arg(skipped ? QString("; %1 duplicate or unsupported item(s) skipped").arg(skipped) : QString()));
}

void MainWindow::updateOutputFolder() {
    if (batchRunning_) return;
    const auto folder = ui_->outputFolder->text().trimmed();
    if (folder == appliedFolder_) return;
    appliedFolder_ = folder;
    for (auto& job : jobs_) if (job.state == JobState::Pending) job.output.clear();
    suggestOutputs();
}

void MainWindow::suggestOutputs() {
    if (batchRunning_) return;
    QSet<QString> reserved;
    for (const auto& job : jobs_) {
        reserved.insert(pathKey(job.input));
        if (job.state != JobState::Pending || !job.output.isEmpty()) reserved.insert(pathKey(job.output));
    }
    for (auto& job : jobs_) {
        if (job.state != JobState::Pending || !job.output.isEmpty()) continue;
        QString name = QFileInfo(job.input).fileName();
        if (!job.decode) name += ".huf";
        else if (name.endsWith(".huf", Qt::CaseInsensitive)) name.chop(4);
        else name += ".decoded";
        if (name.isEmpty()) name = "restored";
        const auto folder = ui_->outputFolder->text().trimmed();
        const QString base = QDir(folder.isEmpty() ? QFileInfo(job.input).absolutePath() : folder).absoluteFilePath(name);
        QString candidate = base;
        int suffix = 1;
        while (QFileInfo::exists(candidate) || reserved.contains(pathKey(candidate))) candidate = base + "." + QString::number(suffix++);
        job.output = candidate; reserved.insert(pathKey(candidate));
    }
    refreshQueue(); showSelection();
}

void MainWindow::refreshQueue() {
    const QSignalBlocker blocker(ui_->queueTable);
    const int selected = ui_->queueTable->currentRow();
    ui_->queueTable->setRowCount(static_cast<int>(jobs_.size()));
    qint64 totalSize = 0;
    int pending = 0;
    bool retryable = false, completed = false;
    for (int row = 0; row < static_cast<int>(jobs_.size()); ++row) {
        const auto& job = jobs_[row];
        const QFileInfo info(job.input);
        totalSize += info.size();
        QString status;
        QColor color("#a3b9ab");
        switch (job.state) {
        case JobState::Pending: status = "Queued"; ++pending; break;
        case JobState::Running: status = QString("Processing  %1%").arg(job.percent); color = QColor("#83e6c1"); break;
        case JobState::Completed: status = "Completed"; completed = true; color = QColor("#83e6c1"); break;
        case JobState::Failed: status = "Failed"; retryable = true; color = QColor("#ffb3a6"); break;
        case JobState::Cancelled: status = "Cancelled"; retryable = true; color = QColor("#e7ca8c"); break;
        }
        const QStringList values{info.fileName(), readableSize(info.size()), job.decode ? "Restore" : "Compress", status};
        for (int column = 0; column < 4; ++column) {
            auto* item = ui_->queueTable->item(row, column);
            if (!item) { item = new QTableWidgetItem; ui_->queueTable->setItem(row, column, item); }
            item->setText(values[column]);
            item->setToolTip(column == 3 && !job.detail.isEmpty() ? job.detail : job.input + "\nOutput: " + job.output);
            if (column == 3) item->setForeground(color);
        }
    }
    if (selected >= 0 && selected < static_cast<int>(jobs_.size())) ui_->queueTable->setCurrentCell(selected, 0, QItemSelectionModel::NoUpdate);
    ui_->queueSummary->setText(QString("%1 files  /  %2").arg(jobs_.size()).arg(readableSize(totalSize)));
    ui_->dropHint->setText(jobs_.empty() ? "Your queue is empty. Drop files here or click + Add files to get started."
        : "Each file is processed separately. Select a row to inspect its output and results.");
    ui_->retryButton->setEnabled(!batchRunning_ && retryable);
    ui_->clearButton->setEnabled(!batchRunning_ && completed);
    ui_->removeButton->setEnabled(!batchRunning_ && !ui_->queueTable->selectionModel()->selectedRows().isEmpty());
    ui_->startButton->setText(pending ? QString("&Start batch (%1)").arg(pending) : "&Start batch");
}

void MainWindow::showSelection() {
    const int row = ui_->queueTable->currentRow();
    if (row < 0 || row >= static_cast<int>(jobs_.size())) {
        ui_->inputPath->clear(); ui_->outputPath->clear(); ui_->results->clear();
    } else {
        const auto& job = jobs_[row];
        ui_->inputPath->setText(job.input); ui_->outputPath->setText(job.output);
        ui_->results->setPlainText(job.detail);
    }
    const bool editable = !batchRunning_ && (row < 0 || jobs_[row].state == JobState::Pending);
    ui_->outputPath->setReadOnly(!editable);
    ui_->outputBrowse->setEnabled(editable);
    ui_->openOutputButton->setEnabled(!lastOutput_.isEmpty());
    ui_->removeButton->setEnabled(!batchRunning_ && !ui_->queueTable->selectionModel()->selectedRows().isEmpty());
}

void MainWindow::saveSelectedOutput() {
    const int row = ui_->queueTable->currentRow();
    if (!batchRunning_ && row >= 0 && jobs_[row].state == JobState::Pending) jobs_[row].output = ui_->outputPath->text().trimmed();
}

void MainWindow::setBusy(bool busy) {
    batchRunning_ = busy;
    ui_->inputPath->setReadOnly(true);
    ui_->inputBrowse->setEnabled(!busy);
    ui_->outputFolder->setEnabled(!busy); ui_->folderBrowse->setEnabled(!busy);
    ui_->mode->setEnabled(!busy); ui_->startButton->setEnabled(!busy);
    ui_->cancelButton->setEnabled(busy);
    refreshQueue(); showSelection();
}

void MainWindow::start() {
    if (batchRunning_) return;
    // A manually entered source is also a convenient single-file workflow.
    const auto source = ui_->inputPath->text().trimmed();
    const auto destination = ui_->outputPath->text().trimmed();
    const int row = ui_->queueTable->currentRow();
    if (!source.isEmpty() && (row < 0 || pathKey(source) != pathKey(jobs_[row].input))) {
        if (!QFileInfo(source).isFile()) { ui_->statusLabel->setText("Choose a readable input file."); return; }
        selectInput(source);
        if (!destination.isEmpty()) { ui_->outputPath->setText(destination); saveSelectedOutput(); }
    } else saveSelectedOutput();
    batchTotal_ = 0;
    for (const auto& job : jobs_) if (job.state == JobState::Pending) ++batchTotal_;
    if (!batchTotal_) { ui_->statusLabel->setText("Add files or retry unsuccessful items to start a batch."); return; }
    const auto folder = ui_->outputFolder->text().trimmed();
    if (!folder.isEmpty() && !QFileInfo(folder).isDir()) {
        ui_->statusLabel->setText("Choose an existing output folder, or leave it empty to save beside each source."); return;
    }
    batchDone_ = batchSuccess_ = batchFailed_ = 0;
    stopRequested_ = false;
    ui_->progressBar->setValue(0);
    setBusy(true);
    startNext();
}

void MainWindow::startNext() {
    if (stopRequested_) { finishBatch(); return; }
    activeRow_ = -1;
    for (int row = 0; row < static_cast<int>(jobs_.size()); ++row)
        if (jobs_[row].state == JobState::Pending) { activeRow_ = row; break; }
    if (activeRow_ < 0) { finishBatch(); return; }
    auto& job = jobs_[activeRow_];
    job.state = JobState::Running; job.percent = 0; job.detail.clear();
    refreshQueue(); ui_->queueTable->selectRow(activeRow_); showSelection();
    ui_->batchSummary->setText(QString("File %1 of %2").arg(batchDone_ + 1).arg(batchTotal_));
    ui_->statusLabel->setText("Starting " + QFileInfo(job.input).fileName() + "...");
    // Validate against every source as well as existing outputs before creating a worker.
    QString error;
    if (job.output.isEmpty()) error = "Choose a new output filename.";
    else if (QFileInfo::exists(job.output)) error = "Output exists. Choose a new filename.";
    else for (const auto& other : jobs_) if (pathKey(job.output) == pathKey(other.input)) {
        error = "Output conflicts with a queued source. Choose a new filename."; break;
    }
    if (!error.isEmpty()) {
        bitfold::OperationResult result; result.message = error.toStdString(); showResult(result);
        QTimer::singleShot(0, this, &MainWindow::startNext); return;
    }
    cancel_ = std::make_shared<std::atomic_bool>(false);
    thread_ = new QThread(this);
    auto* worker = new Worker(job.decode, pathOf(job.input), pathOf(job.output), cancel_);
    worker->moveToThread(thread_);
    connect(thread_, &QThread::started, worker, &Worker::run);
    connect(worker, &Worker::progress, this, [this](const bitfold::Progress& p) {
        jobs_[activeRow_].percent = p.percent;
        ui_->queueTable->item(activeRow_, 3)->setText(QString("Processing  %1%").arg(p.percent));
        ui_->progressBar->setValue((batchDone_ * 100 + p.percent) / batchTotal_);
        if (!stopRequested_) ui_->statusLabel->setText(QString::fromLatin1(bitfold::stageName(p.stage)) + " - " + QFileInfo(jobs_[activeRow_].input).fileName());
    });
    connect(worker, &Worker::result, this, &MainWindow::showResult);
    connect(worker, &Worker::finished, thread_, &QThread::quit, Qt::DirectConnection);
    connect(thread_, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread_, &QThread::finished, this, [this] {
        thread_->wait(); thread_->deleteLater(); thread_ = nullptr;
        startNext();
    });
    thread_->start();
}

void MainWindow::finishBatch() {
    const QString summary = QString("%1 completed / %2 failed / %3 cancelled / %4 queued")
        .arg(batchSuccess_).arg(batchFailed_).arg(batchDone_ - batchSuccess_ - batchFailed_).arg(batchTotal_ - batchDone_);
    ui_->batchSummary->setText(summary);
    if (stopRequested_) ui_->statusLabel->setText("Batch cancelled. " + summary + ". Queued files can be started later.");
    else if (batchFailed_) ui_->statusLabel->setText("Batch finished with errors. Select a failed file for details. " + summary);
    else ui_->statusLabel->setText("Batch complete. " + summary);
    if (!stopRequested_) ui_->progressBar->setValue(100);
    activeRow_ = -1;
    setBusy(false);
    if (closing_) QTimer::singleShot(0, this, &QWidget::close);
}

void MainWindow::cancel() {
    if (!batchRunning_) return;
    stopRequested_ = true;
    if (cancel_) cancel_->store(true, std::memory_order_relaxed);
    ui_->cancelButton->setEnabled(false);
    ui_->statusLabel->setText("Cancelling current file... waiting for safe cleanup. Remaining files will stay queued.");
}

void MainWindow::showResult(const bitfold::OperationResult& r) {
    auto& job = jobs_[activeRow_];
    ++batchDone_;
    if (r.status != bitfold::Status::Success) {
        job.state = r.status == bitfold::Status::Cancelled ? JobState::Cancelled : JobState::Failed;
        if (r.status != bitfold::Status::Cancelled) ++batchFailed_;
        job.detail = QString::fromStdString(r.message);
        if (!r.leftoverTemporary.empty()) job.detail += "\nTemporary file: " + QString::fromStdWString(r.leftoverTemporary.native());
    } else {
        ++batchSuccess_; job.state = JobState::Completed; job.percent = 100; lastOutput_ = job.output;
        const auto original = job.decode ? r.outputBytes : r.inputBytes;
        const auto archive = job.decode ? r.inputBytes : r.outputBytes;
        QString ratio = "N/A", saving = "N/A";
        if (original) {
            const double percent = static_cast<double>(archive) / static_cast<double>(original) * 100;
            ratio = QString::number(percent, 'f', 2) + "%";
            saving = QString::number(100 - percent, 'f', 2) + "%";
        }
        job.detail = "Original: " + bytes(original) + "\nArchive (including header): " + bytes(archive) +
            "\nArchive / original: " + ratio + "    Space saved: " + saving +
            "\nEngine time: " + QString::number(r.elapsedSeconds, 'f', 3) + " s\nSaved to: " + job.output +
            (archive > original ? "\nThis file grew. Small or already-compressed inputs may not shrink." : "");
    }
    ui_->progressBar->setValue(batchDone_ * 100 / batchTotal_);
    refreshQueue(); showSelection();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (batchRunning_) { closing_ = true; cancel(); event->ignore(); }
    else event->accept();
}
void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (!batchRunning_ && event->mimeData()->hasUrls()) event->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent* event) {
    if (batchRunning_) return;
    QStringList paths;
    for (const auto& url : event->mimeData()->urls()) if (url.isLocalFile()) paths.append(url.toLocalFile());
    addFiles(paths);
    if (!paths.isEmpty()) event->acceptProposedAction();
}
