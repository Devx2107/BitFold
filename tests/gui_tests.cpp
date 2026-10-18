#include "BatchController.h"
#include "core/engine.h"
#include <QtTest>
#include <QFile>
#include <QDir>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTimer>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>

class GuiTests final : public QObject {
    Q_OBJECT
    static bool write(const QString& path, const QByteArray& data) {
        QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush();
    }
    static QByteArray read(const QString& path) { QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{}; }
private slots:
    void progressNeverDoubleCountsCompletedFile() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto source=dir.filePath("progress.txt"); QVERIFY(write(source,"progress"));
        BatchController controller; controller.addFiles({source});
        int maximum=0, previous=0; bool backwards=false;
        connect(&controller,&BatchController::stateChanged,this,[&] {
            const int value=controller.overallProgress();
            maximum=qMax(maximum,value); backwards=backwards || value<previous; previous=value;
        });
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.successCount(),1); QCOMPARE(maximum,100); QVERIFY(!backwards);
    }
    void countsFollowQueueAcrossBatchesAndClear() {
        QTemporaryDir dir; const auto first=dir.filePath("first.txt"), second=dir.filePath("second.txt");
        QVERIFY(write(first,"one")); QVERIFY(write(second,"two"));
        BatchController controller; controller.addFiles({first}); controller.start();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        controller.addFiles({second}); QCOMPARE(controller.overallProgress(),0);
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.successCount(),2);
        controller.clearCompleted(); QCOMPARE(controller.successCount(),0); QCOMPARE(controller.queueCount(),0);
        QCOMPARE(controller.overallProgress(),0);
    }
    void failedOutputCanBeEditedAndRequeued() {
        QTemporaryDir dir; const auto source=dir.filePath("input"), collision=dir.filePath("exists"), fixed=dir.filePath("fixed.huf");
        QVERIFY(write(source,"data")); QVERIFY(write(collision,"keep"));
        BatchController controller; controller.addFiles({source});
        const auto id=controller.queue()->get(0)["jobId"].toString();
        controller.setOutput(id,collision); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.failedCount(),1); QVERIFY(controller.queue()->getById(id)["canEdit"].toBool());
        controller.setOutput(id,fixed);
        QCOMPARE(controller.failedCount(),0); QCOMPARE(controller.pendingCount(),1); QVERIFY(controller.canStart());
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.successCount(),1); QCOMPARE(read(collision),QByteArray("keep"));
    }
    void invalidModeAndRetryCounts() {
        QTemporaryDir dir; const auto source=dir.filePath("invalid.huf"); QVERIFY(write(source,"not an archive"));
        BatchController controller; controller.setOperation(99); QCOMPARE(controller.operation(),int(BatchController::Auto));
        controller.addFiles({source}); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.failedCount(),1); controller.retryUnsuccessful();
        QCOMPARE(controller.failedCount(),0); QCOMPARE(controller.pendingCount(),1);
    }
    void progressRefreshesOnlyTheActiveRow() {
        QTemporaryDir dir; const auto a=dir.filePath("a"), b=dir.filePath("b");
        QVERIFY(write(a,QByteArray(1000000,'A'))); QVERIFY(write(b,"b"));
        BatchController controller; controller.addFiles({a,b});
        bool broadUpdate=false;
        connect(controller.queue(),&QAbstractItemModel::dataChanged,this,[&](const QModelIndex& top,const QModelIndex& bottom) {
            broadUpdate=broadUpdate || top.row()!=bottom.row();
        });
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.successCount(),2); QVERIFY(!broadUpdate);
    }
    void cancellationStatusRemainsVisible() {
        QTemporaryDir dir; const auto source=dir.filePath("cancel.bin"); QVERIFY(write(source,QByteArray(16000000,'A')));
        BatchController controller; controller.addFiles({source});
        bool wrongStatus=false;
        connect(&controller,&BatchController::stateChanged,this,[&] {
            if(controller.cancelling()) wrongStatus=wrongStatus || (!controller.status().startsWith("Cancelling") && !controller.status().startsWith("Batch cancelled"));
        });
        controller.start(); controller.cancel(); controller.start();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QVERIFY(!wrongStatus);
        QCOMPARE(controller.cancelledCount(),1); controller.retryUnsuccessful(); QCOMPARE(controller.cancelledCount(),0);
    }
    void mixedBatchAndUniqueNames() {
        QTemporaryDir dir; QVERIFY(dir.isValid()); QDir root(dir.path()); QVERIFY(root.mkdir("a")); QVERIFY(root.mkdir("b")); QVERIFY(root.mkdir("out"));
        const auto first=dir.filePath("a/same.txt"), second=dir.filePath("b/same.txt"), source=dir.filePath("source.txt"), archive=dir.filePath("restore.huf");
        QVERIFY(write(first,"one")); QVERIFY(write(second,"two")); QVERIFY(write(source,"restore"));
        std::atomic_bool cancelled{false}; QCOMPARE(bitfold::compress(std::filesystem::path(source.toStdWString()),std::filesystem::path(archive.toStdWString()),{},cancelled).status,bitfold::Status::Success);
        QVERIFY(write(dir.filePath("out/same.txt.huf"),"existing"));
        BatchController controller; controller.setOutputFolder(dir.filePath("out")); controller.addFiles({first,second,archive,first}); QCOMPARE(controller.queue()->rowCount(),3);
        QCOMPARE(controller.queue()->get(2)["operation"].toString(),QString("Restore")); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.successCount(),3); QCOMPARE(read(dir.filePath("out/same.txt.huf")),QByteArray("existing")); QVERIFY(QFile::exists(dir.filePath("out/same (1).txt.huf"))); QVERIFY(QFile::exists(dir.filePath("out/same (2).txt.huf"))); QCOMPARE(read(dir.filePath("out/restore")),QByteArray("restore"));
    }
    void restoreKeepsFileExtension_data() {
        QTest::addColumn<QString>("sourceName");
        QTest::addColumn<QString>("archiveName");
        QTest::addColumn<QString>("expectedName");
        QTest::addColumn<bool>("keepOriginal");
        QTest::newRow("pdf-with-original") << QStringLiteral("paper.pdf") << QStringLiteral("paper.pdf.huf") << QStringLiteral("paper (1).pdf") << true;
        QTest::newRow("pdf-without-original") << QStringLiteral("paper.pdf") << QStringLiteral("paper.pdf.huf") << QStringLiteral("paper.pdf") << false;
        QTest::newRow("multiple-dots") << QStringLiteral("paper.v2.pdf") << QStringLiteral("paper.v2.pdf.huf") << QStringLiteral("paper.v2 (1).pdf") << true;
        QTest::newRow("uppercase") << QStringLiteral("paper.PDF") << QStringLiteral("paper.PDF.HUF") << QStringLiteral("paper (1).PDF") << true;
        QTest::newRow("legacy-numbered-archive") << QStringLiteral("paper.pdf") << QStringLiteral("paper.pdf.huf.1") << QStringLiteral("paper (1).pdf") << true;
        QTest::newRow("legacy-uppercase-archive") << QStringLiteral("paper.pdf") << QStringLiteral("paper.pdf.HUF.12") << QStringLiteral("paper (1).pdf") << true;
        QTest::newRow("no-extension") << QStringLiteral("README") << QStringLiteral("README.huf") << QStringLiteral("README (1)") << true;
        QTest::newRow("dotfile") << QStringLiteral(".env") << QStringLiteral(".env.huf") << QStringLiteral(".env (1)") << true;
        QTest::newRow("empty-archive-stem") << QStringLiteral("source.bin") << QStringLiteral(".huf") << QStringLiteral("restored") << true;
        QTest::newRow("unknown-archive-name") << QStringLiteral("source.pdf") << QStringLiteral("renamed.bin") << QStringLiteral("renamed.bin.decoded") << true;
        const auto unicodeName = QString::fromUtf8("résumé & [final] 版本.pdf");
        QTest::newRow("unicode-and-special-characters") << unicodeName << unicodeName + ".huf"
            << QString::fromUtf8("résumé & [final] 版本 (1).pdf") << true;
    }
    void restoreKeepsFileExtension() {
        QFETCH(QString, sourceName); QFETCH(QString, archiveName);
        QFETCH(QString, expectedName); QFETCH(bool, keepOriginal);
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto source = dir.filePath(sourceName), archive = dir.filePath(archiveName);
        const QByteArray contents = QByteArray("%PDF-1.7\nRestoration byte fixture\n") + QByteArray::fromHex("00ff");
        QVERIFY(write(source, contents));
        std::atomic_bool cancelled{false};
        QCOMPARE(bitfold::compress(std::filesystem::path(source.toStdWString()),
            std::filesystem::path(archive.toStdWString()), {}, cancelled).status, bitfold::Status::Success);
        if (!keepOriginal) QVERIFY(QFile::remove(source));
        const auto archiveBytes = read(archive);
        BatchController controller; controller.addFiles({archive});
        QCOMPARE(controller.queue()->get(0)["operation"].toString(), QString("Restore"));
        const auto output = controller.queue()->get(0)["outputPath"].toString();
        QCOMPARE(output, dir.filePath(expectedName));
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 10000);
        QCOMPARE(controller.successCount(), 1);
        QCOMPARE(read(output), contents);
        QCOMPARE(read(archive), archiveBytes);
        if (keepOriginal) QCOMPARE(read(source), contents);
    }
    void numberedArchiveRestoresToRecognizableFilename() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto source = dir.filePath("report.v2.pdf"), existing = source + ".huf";
        QVERIFY(write(source, "PDF byte fixture")); QVERIFY(write(existing, "preserve existing archive"));
        BatchController controller; controller.addFiles({source});
        const auto archive = controller.queue()->get(0)["outputPath"].toString();
        QCOMPARE(archive, dir.filePath("report.v2 (1).pdf.huf"));
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 10000);
        QCOMPARE(controller.successCount(), 1);
        controller.clearCompleted(); controller.addFiles({archive});
        const auto restored = controller.queue()->get(0)["outputPath"].toString();
        QCOMPARE(restored, dir.filePath("report.v2 (1).pdf"));
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 10000);
        QCOMPARE(controller.successCount(), 1); QCOMPARE(read(restored), read(source));
        QCOMPARE(read(existing), QByteArray("preserve existing archive"));
    }
    void restoredBatchReservesNamesAndPreservesExistingFiles() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QDir root(dir.path()); QVERIFY(root.mkdir("a")); QVERIFY(root.mkdir("b")); QVERIFY(root.mkdir("out"));
        const auto first = dir.filePath("a/same.pdf"), second = dir.filePath("b/same.pdf");
        QVERIFY(write(first, "first PDF bytes")); QVERIFY(write(second, "second PDF bytes"));
        std::atomic_bool cancelled{false};
        for (const auto& source : {first, second})
            QCOMPARE(bitfold::compress(std::filesystem::path(source.toStdWString()),
                std::filesystem::path((source + ".huf").toStdWString()), {}, cancelled).status, bitfold::Status::Success);
        const auto existing = dir.filePath("out/same.pdf"), numbered = dir.filePath("out/same (1).pdf");
        QVERIFY(write(existing, "keep original")); QVERIFY(write(numbered, "keep prior restoration"));
        BatchController controller; controller.setOutputFolder(dir.filePath("out"));
        controller.addFiles({first + ".huf", second + ".huf"});
        QCOMPARE(controller.queue()->get(0)["outputPath"].toString(), dir.filePath("out/same (2).pdf"));
        QCOMPARE(controller.queue()->get(1)["outputPath"].toString(), dir.filePath("out/same (3).pdf"));
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 10000);
        QCOMPARE(controller.successCount(), 2);
        QCOMPARE(read(dir.filePath("out/same (2).pdf")), read(first));
        QCOMPARE(read(dir.filePath("out/same (3).pdf")), read(second));
        QCOMPARE(read(existing), QByteArray("keep original"));
        QCOMPARE(read(numbered), QByteArray("keep prior restoration"));
    }
    void outputCollisionAndRetry() {
        QTemporaryDir dir; const auto source=dir.filePath("source.txt"), output=dir.filePath("custom.huf"); QVERIFY(write(source,"contents"));
        BatchController controller; controller.addFiles({source}); const auto id=controller.queue()->get(0)["jobId"].toString(); controller.setOutput(id,output); QVERIFY(write(output,"preserve")); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.failedCount(),1); QCOMPARE(read(output),QByteArray("preserve")); QVERIFY(QFile::remove(output)); controller.retryUnsuccessful(); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QCOMPARE(controller.successCount(),1); QVERIFY(QFile::exists(output));
    }
    void lateOutputCreationAndStableIds() {
        QTemporaryDir dir; const auto source=dir.filePath("source.bin"); QVERIFY(write(source,"input"));
        BatchController controller; controller.addFiles({source});
        const auto job=controller.queue()->get(0); const auto id=job["jobId"].toString();
        QVERIFY(!job["outputPath"].toString().isEmpty());
        QVERIFY(write(job["outputPath"].toString(),"keep"));
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.queue()->get(0)["jobId"].toString(),id);
        QCOMPARE(controller.queue()->get(0)["state"].toString(),QString("Failed"));
        QCOMPARE(read(job["outputPath"].toString()),QByteArray("keep"));
    }
    void operationAndDestinationRegeneratePendingOutputs() {
        QTemporaryDir dir; const auto source=dir.filePath("archive.huf"); QVERIFY(write(source,"HUF1 marker"));
        BatchController controller; controller.addFiles({source});
        auto job=controller.queue()->get(0);
        QCOMPARE(job["operation"].toString(),QString("Restore"));
        QVERIFY(!job["outputPath"].toString().endsWith(".huf"));
        controller.setOperation(BatchController::Compress);
        job=controller.queue()->get(0);
        QCOMPARE(job["operation"].toString(),QString("Compress"));
        QVERIFY(job["outputPath"].toString().endsWith(".huf"));
        const auto folder=dir.filePath("out"); QVERIFY(QDir().mkpath(folder));
        controller.setOutputFolder(folder);
        QCOMPARE(QFileInfo(controller.queue()->get(0)["outputPath"].toString()).absolutePath(),QFileInfo(folder).absoluteFilePath());
        QVERIFY(controller.status().contains("regenerated"));
    }
    void cancellationLeavesQueuedFiles() {
        QTemporaryDir dir; const auto first=dir.filePath("first.bin"), second=dir.filePath("second.txt"); QVERIFY(write(first,QByteArray(16*1024*1024,'A'))); QVERIFY(write(second,"later"));
        BatchController controller; controller.addFiles({first,second}); controller.start(); controller.cancel(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QCOMPARE(controller.queue()->get(1)["state"].toString(),QString("Queued")); QVERIFY(!QFile::exists(second+".huf")); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QVERIFY(QFile::exists(second+".huf"));
    }
    void modelCarriesInspectorResults() {
        QTemporaryDir dir; const auto source=dir.filePath("one.txt"); QVERIFY(write(source,"hello")); BatchController controller; controller.addFiles({source}); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); const auto job=controller.queue()->get(0); QCOMPARE(job["state"].toString(),QString("Completed")); QVERIFY(job["originalBytes"].toULongLong()>0); QVERIFY(job["detail"].toString().contains("Saved to:"));
    }
    void closeWaitsForCancellation() {
        QTemporaryDir dir; const auto source=dir.filePath("large.bin"); QVERIFY(write(source,QByteArray(32*1024*1024,'A')));
        BatchController controller; controller.addFiles({source}); QSignalSpy closed(&controller,&BatchController::closeReady);
        controller.start(); controller.requestClose();
        QTRY_COMPARE_WITH_TIMEOUT(closed.count(),1,10000);
        QVERIFY(!controller.busy());
        QVERIFY(!QFile::exists(source+".huf"));
    }
    void largeFileResponsiveness() {
        if (!qEnvironmentVariableIsSet("BITFOLD_LARGE_TEST")) QSKIP("Set BITFOLD_LARGE_TEST=1 for the 500 MiB acceptance run.");
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto source=dir.filePath("500MiB.bin"), archive=dir.filePath("500MiB.huf"), restored=dir.filePath("restored.bin");
        QFile file(source); QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray chunk(1024*1024,'A');
        for (int i=0;i<500;++i) QCOMPARE(file.write(chunk),qint64(chunk.size()));
        file.close();
        BatchController controller; controller.addFiles({source});
        QElapsedTimer elapsed; elapsed.start();
        qint64 last=0, maxGap=0; int ticks=0; SIZE_T peak=0;
        QTimer heartbeat;
        connect(&heartbeat,&QTimer::timeout,this,[&] {
            const auto now=elapsed.elapsed(); maxGap=qMax(maxGap,now-last); last=now; ++ticks;
            PROCESS_MEMORY_COUNTERS counters{}; counters.cb=sizeof(counters);
            if (GetProcessMemoryInfo(GetCurrentProcess(),&counters,sizeof(counters))) peak=qMax(peak,counters.WorkingSetSize);
        });
        heartbeat.start(20); controller.setOutput(controller.queue()->get(0)["jobId"].toString(),archive); controller.start();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),120000); const auto compressMs=elapsed.elapsed();
        controller.setOperation(BatchController::Restore); controller.addFiles({archive});
        const auto restoreId=controller.queue()->get(1)["jobId"].toString(); controller.setOutput(restoreId,restored); controller.start();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),120000); heartbeat.stop();
        QCOMPARE(QFileInfo(restored).size(),qint64(500)*1024*1024);
        QFile check(restored); QVERIFY(check.open(QIODevice::ReadOnly));
        for (int i=0;i<500;++i) QCOMPARE(check.read(chunk.size()),chunk);
        qInfo() << "500 MiB compression ms:" << compressMs << "total ms:" << elapsed.elapsed()
                << "GUI heartbeat ticks:" << ticks << "maximum gap ms:" << maxGap << "peak working set bytes:" << peak;
        QVERIFY(ticks>10); QVERIFY2(maxGap<1000,"GUI event loop stalled for one second or more");
        QVERIFY2(peak<256ULL*1024*1024,"Process working set unexpectedly exceeds 256 MiB");
        const auto cancelled=dir.filePath("cancelled.huf");
        controller.clearCompleted(); controller.setOperation(BatchController::Compress); controller.addFiles({source});
        const auto cancelId=controller.queue()->get(0)["jobId"].toString(); controller.setOutput(cancelId,cancelled);
        QTimer::singleShot(150,&controller,&BatchController::cancel); QElapsedTimer cancelTimer; cancelTimer.start(); controller.start();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QVERIFY(!QFile::exists(cancelled)); QVERIFY(cancelTimer.elapsed() >= 100);
        qInfo() << "Cancel including scheduled delay:" << cancelTimer.elapsed() << "ms";
    }
};
QTEST_GUILESS_MAIN(GuiTests)
#include "gui_tests.moc"
