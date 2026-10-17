#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include "MainWindow.h"
#include "core/format.h"
#include <QtTest>
#include <QComboBox>
#include <QDropEvent>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QElapsedTimer>
#include <QFile>
#include <QFontDatabase>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTimer>

class GuiTests final : public QObject {
    Q_OBJECT
    static bool write(const QString& path, const QByteArray& data) {
        QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(data)==data.size() && f.flush();
    }
    static QByteArray read(const QString& path) { QFile f(path); if (!f.open(QIODevice::ReadOnly)) return {}; return f.readAll(); }
    static void setup(MainWindow& w, const QString& in, const QString& out, bool decode=false) {
        w.findChild<QLineEdit*>("inputPath")->setText(in);
        w.findChild<QComboBox*>("mode")->setCurrentIndex(decode?1:0);
        w.findChild<QLineEdit*>("outputPath")->setText(out);
    }
    static QPushButton* start(MainWindow& w) { return w.findChild<QPushButton*>("startButton"); }
private slots:
    void initTestCase() {
        // The offscreen platform does not enumerate Windows system fonts itself.
        if (QGuiApplication::platformName()=="offscreen") {
            QVERIFY(QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf")>=0);
            QApplication::setFont(QFont("Segoe UI",10));
        }
    }
    void roundtripAndScreenshot() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto source=dir.filePath(QString::fromUtf8("sample-λ.txt")), archive=dir.filePath("sample.huf"), restored=dir.filePath("restored.txt");
        const QByteArray data("Huffman coding is lossless.\n"); QVERIFY(write(source,data));
        MainWindow w; w.show(); setup(w,source,archive);
        start(w)->click(); QVERIFY(!start(w)->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(start(w)->isEnabled(),10000);
        QVERIFY(QFile::exists(archive));
        QCOMPARE(w.findChild<QProgressBar*>("progressBar")->value(),100);
        setup(w,archive,restored,true); start(w)->click();
        QTRY_VERIFY_WITH_TIMEOUT(start(w)->isEnabled(),10000);
        QCOMPARE(read(restored),data);
        QVERIFY(w.findChild<QTextEdit*>("results")->toPlainText().contains("Archive (including header)"));
        const auto screenshot=qEnvironmentVariable("BITFOLD_SCREENSHOT");
        if(!screenshot.isEmpty()) QVERIFY(w.grab().save(screenshot));
    }
    void invalidArchiveAndExistingOutput() {
        QTemporaryDir dir;
        auto source=dir.filePath("bad.huf"), output=dir.filePath("restored"); QVERIFY(write(source,"bad input"));
        MainWindow w; setup(w,source,output,true); start(w)->click();
        QTRY_VERIFY_WITH_TIMEOUT(start(w)->isEnabled(),10000);
        QVERIFY(!QFile::exists(output));
        QVERIFY(!w.findChild<QLabel*>("statusLabel")->text().contains("Completed"));
        QVERIFY(write(output,"preserve me"));
        start(w)->click(); QCOMPARE(read(output),QByteArray("preserve me"));
        QVERIFY(w.findChild<QLabel*>("statusLabel")->text().contains("exists"));
    }
    void dropDetectionAndModeOverride() {
        QTemporaryDir dir;
        const auto source=dir.filePath("renamed.bin"); QVERIFY(write(source,"HUF1test"));
        MainWindow w;
        QMimeData mime; mime.setUrls({QUrl::fromLocalFile(source)});
        QDragEnterEvent enter(QPoint(10,10),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&w,&enter); QVERIFY(enter.isAccepted());
        QDropEvent drop(QPointF(10,10),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&w,&drop);
        QCOMPARE(w.findChild<QComboBox*>("mode")->currentIndex(),1);
        QVERIFY(w.findChild<QLineEdit*>("outputPath")->text().endsWith(".decoded"));
        w.findChild<QComboBox*>("mode")->setCurrentIndex(0);
        QVERIFY(w.findChild<QLineEdit*>("outputPath")->text().endsWith(".huf"));
        mime.setUrls({QUrl::fromLocalFile(dir.path())});
        QDragEnterEvent folderEnter(QPoint(10,10),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&w,&folderEnter);
        QDropEvent folderDrop(QPointF(10,10),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&w,&folderDrop);
        QVERIFY(w.findChild<QLabel*>("statusLabel")->text().contains("exactly one local file"));
    }
    void emptyInputRatio() {
        QTemporaryDir dir; auto source=dir.filePath("empty"), output=dir.filePath("empty.huf"); QVERIFY(write(source,{}));
        MainWindow w; setup(w,source,output); start(w)->click();
        QTRY_VERIFY_WITH_TIMEOUT(start(w)->isEnabled(),10000);
        QVERIFY(w.findChild<QTextEdit*>("results")->toPlainText().contains("N/A"));
        QCOMPARE(QFileInfo(output).size(),qint64(bitfold::HeaderSize));
    }
    void cancelAndClose() {
        QTemporaryDir dir; auto source=dir.filePath("large"), output=dir.filePath("large.huf");
        QVERIFY(write(source,QByteArray(16*1024*1024,'A')));
        MainWindow w; w.show(); setup(w,source,output); start(w)->click();
        w.findChild<QPushButton*>("cancelButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(start(w)->isEnabled(),10000);
        QVERIFY(!QFile::exists(output));
        QVERIFY(w.findChild<QLabel*>("statusLabel")->text().contains("cancelled"));
        setup(w,source,output); start(w)->click(); w.close();
        QTRY_VERIFY_WITH_TIMEOUT(!w.isVisible(),10000);
        QVERIFY(!QFile::exists(output));
        QCOMPARE(QDir(dir.path()).entryList({"*.tmp"},QDir::Files|QDir::Hidden).size(),0);
    }
    void largeFileResponsiveness() {
        if(!qEnvironmentVariableIsSet("BITFOLD_LARGE_TEST")) QSKIP("Set BITFOLD_LARGE_TEST=1 for the 500 MiB acceptance run.");
        QTemporaryDir dir;
        const auto source=dir.filePath("500MiB.bin"), archive=dir.filePath("500MiB.huf"), restored=dir.filePath("restored.bin");
        QFile f(source); QVERIFY(f.open(QIODevice::WriteOnly));
        const QByteArray chunk(1024*1024,'A');
        for(int i=0;i<500;++i) QCOMPARE(f.write(chunk),qint64(chunk.size()));
        f.close();
        MainWindow w; w.show(); setup(w,source,archive);
        QElapsedTimer elapsed; elapsed.start();
        qint64 last=0, maxGap=0; int ticks=0; SIZE_T peak=0;
        QTimer heartbeat;
        connect(&heartbeat,&QTimer::timeout,this,[&] {
            const auto now=elapsed.elapsed(); maxGap=qMax(maxGap,now-last); last=now; ++ticks;
            PROCESS_MEMORY_COUNTERS counters{}; counters.cb=sizeof(counters);
            if(GetProcessMemoryInfo(GetCurrentProcess(),&counters,sizeof(counters))) peak=qMax(peak,counters.WorkingSetSize);
        });
        heartbeat.start(20); start(w)->click();
        QTRY_VERIFY_WITH_TIMEOUT(start(w)->isEnabled(),120000);
        QVERIFY(QFile::exists(archive)); const auto compressMs=elapsed.elapsed();
        setup(w,archive,restored,true); start(w)->click();
        QTRY_VERIFY_WITH_TIMEOUT(start(w)->isEnabled(),120000);
        heartbeat.stop();
        QVERIFY(QFile::exists(restored)); QCOMPARE(QFileInfo(restored).size(),qint64(500)*1024*1024);
        QFile check(restored); QVERIFY(check.open(QIODevice::ReadOnly));
        for(int i=0;i<500;++i) QCOMPARE(check.read(chunk.size()),chunk);
        check.close();
        QVERIFY(ticks>10); QVERIFY2(maxGap<1000,"GUI event loop stalled for one second or more");
        QVERIFY2(peak<256ULL*1024*1024,"Process working set unexpectedly exceeds 256 MiB");
        qInfo() << "500 MiB compression ms:" << compressMs << "total ms:" << elapsed.elapsed()
                << "GUI heartbeat ticks:" << ticks << "maximum gap ms:" << maxGap << "peak working set bytes:" << peak;
        const auto cancelled=dir.filePath("cancelled.huf"); setup(w,source,cancelled); start(w)->click();
        QTimer::singleShot(150,&w,[&]{w.findChild<QPushButton*>("cancelButton")->click();});
        QElapsedTimer cancellation; cancellation.start();
        QTRY_VERIFY_WITH_TIMEOUT(start(w)->isEnabled(),5000);
        QVERIFY(!QFile::exists(cancelled));
        qInfo() << "Cancel including 150 ms scheduled delay:" << cancellation.elapsed() << "ms";
    }
};
QTEST_MAIN(GuiTests)
#include "gui_tests.moc"
