#include "BatchController.h"
#include "core/engine.h"
#include "platform/windows_files.h"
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
    void bulkPreparationRemainsResponsive() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QVERIFY(QDir().mkdir(dir.filePath("out")));
        QStringList inputs;
        for (int i = 0; i < 400; ++i) {
            const auto folder = dir.filePath(QString::number(i)); QVERIFY(QDir().mkdir(folder));
            const auto source = folder + "/same.txt"; QVERIFY(write(source, QByteArray::number(i))); inputs << source;
        }
        const auto existing = dir.filePath("out/same.txt.huf"); QVERIFY(write(existing, "keep"));
        BatchController controller; controller.setOutputFolder(dir.filePath("out"));
        QSignalSpy inserted(controller.queue(), &QAbstractItemModel::rowsInserted);
        QElapsedTimer elapsed; elapsed.start(); qint64 last = 0, gap = 0; int ticks = 0;
        QTimer heartbeat; heartbeat.setInterval(20);
        connect(&heartbeat, &QTimer::timeout, this, [&] { auto now = elapsed.elapsed(); gap = qMax(gap, now-last); last=now; ++ticks; });
        heartbeat.start(); controller.addFiles(inputs);
        QVERIFY(controller.preparing()); QVERIFY(controller.busy()); QVERIFY(!controller.canStart());
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 10000);
        gap = qMax(gap, elapsed.elapsed()-last); heartbeat.stop();
        qInfo() << "400-file preparation ms:" << elapsed.elapsed() << "heartbeat ticks:" << ticks << "maximum gap ms:" << gap;
        QVERIFY(gap < 500); QVERIFY(elapsed.elapsed() < 10000);
        QCOMPARE(controller.queueCount(), 400); QCOMPARE(inserted.count(), 1);
        QSet<QString> outputs;
        for (int i = 0; i < 400; ++i) outputs.insert(controller.queue()->get(i)["outputPath"].toString());
        QCOMPARE(outputs.size(), 400);
        QCOMPARE(controller.queue()->get(399)["outputPath"].toString(), dir.filePath("out/same (400).txt.huf"));
        controller.addFiles(inputs); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 10000);
        QCOMPARE(controller.queueCount(), 400); QCOMPARE(inserted.count(), 1);
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 60000);
        QCOMPARE(controller.successCount(), 400); QCOMPARE(read(existing), QByteArray("keep"));
        for (const auto& output : outputs) QVERIFY(QFile::exists(output));
    }
    void preparationCancellationIsTransactional() {
        QTemporaryDir dir; const auto source=dir.filePath("seed.txt"), next=dir.filePath("next.txt");
        QVERIFY(write(source,"seed")); QVERIFY(write(next,"next")); QVERIFY(QDir().mkdir(dir.filePath("out")));
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        const auto before=controller.queue()->get(0);
        controller.addFiles({next}); QVERIFY(controller.preparing());
        controller.start(); controller.cancel();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.queueCount(),1); QCOMPARE(controller.queue()->get(0),before);
        controller.startWithOutputFolder(dir.filePath("out")); QVERIFY(controller.preparing()); controller.cancel();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.outputFolder(),QString{}); QCOMPARE(controller.queue()->get(0),before);
        QCOMPARE(QDir(dir.filePath("out")).entryList(QDir::Files).size(),0);
        QSignalSpy closed(&controller,&BatchController::closeReady);
        controller.addFiles({next}); controller.requestClose();
        QTRY_COMPARE_WITH_TIMEOUT(closed.count(),1,10000);
        QVERIFY(!controller.busy()); QCOMPARE(controller.queueCount(),1);
        { BatchController temporary; temporary.addFiles({source,next}); } // destructor joins preparation too
    }
    void retryAdoptsCurrentSettingsAndLastExplicitEdit() {
        QTemporaryDir dir; QVERIFY(QDir().mkdir(dir.filePath("old"))); QVERIFY(QDir().mkdir(dir.filePath("new")));
        const auto source=dir.filePath("notes.txt"); QVERIFY(write(source,"notes"));
        BatchController controller; controller.setOutputFolder(dir.filePath("old")); controller.setOperation(BatchController::Restore);
        controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QCOMPARE(controller.failedCount(),1);
        controller.setOperation(BatchController::Compress); controller.setOutputFolder(dir.filePath("new"));
        controller.retryUnsuccessful(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.queue()->get(0)["operation"].toString(),QString("Compress"));
        QCOMPARE(controller.queue()->get(0)["outputPath"].toString(),dir.filePath("new/notes.txt.huf"));
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QCOMPARE(controller.successCount(),1);

        controller.clearCompleted(); controller.setOperation(BatchController::Restore); controller.addFiles({source});
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QCOMPARE(controller.failedCount(),1);
        controller.setOperation(BatchController::Compress); controller.setOutputFolder(dir.filePath("old"));
        const auto custom=dir.filePath("chosen.huf");
        controller.setOutput(controller.queue()->get(0)["jobId"].toString(),custom);
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.successCount(),1); QCOMPARE(controller.queue()->get(0)["outputPath"].toString(),custom);
        QVERIFY(QFile::exists(custom));
    }
    void cancelledRetryUsesNewFolder() {
        QTemporaryDir dir; QVERIFY(QDir().mkdir(dir.filePath("out")));
        const auto source=dir.filePath("cancel.txt"); QVERIFY(write(source,QByteArray(16*1024*1024,'A')));
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        bool requested=false;
        auto connection=connect(&controller,&BatchController::stateChanged,this,[&] {
            if (controller.busy() && !controller.preparing() && !controller.activeName().isEmpty() && !requested) {
                requested=true; controller.cancel();
            }
        });
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); disconnect(connection);
        QCOMPARE(controller.cancelledCount(),1);
        controller.setOutputFolder(dir.filePath("out")); controller.retryUnsuccessful(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.cancelledCount(),0);
        QCOMPARE(controller.queue()->get(0)["outputPath"].toString(),dir.filePath("out/cancel.txt.huf"));
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QCOMPARE(controller.successCount(),1);
    }
    void longNamesPreserveExtensionsAndUnicode() {
        QTemporaryDir dir;
        const auto limit=static_cast<qsizetype>(bitfold::outputNameLimit(std::filesystem::path(dir.path().toStdWString())));
        const auto stem=QString(limit-7,'x');
        const auto source=dir.filePath(stem+".pdf"); QVERIFY(write(source,"PDF bytes"));
        // Force a collision with the first shortened automatic name.
        const auto first=dir.filePath(QString(limit-8,'x')+".pdf.huf"); QVERIFY(write(first,"keep"));
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        auto output=controller.queue()->get(0)["outputPath"].toString();
        QVERIFY(QFileInfo(output).fileName().size()<=limit); QVERIFY(output.endsWith(" (1).pdf.huf"));
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QCOMPARE(controller.successCount(),1);
        controller.clearCompleted(); controller.addFiles({output}); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        const auto restored=controller.queue()->get(0)["outputPath"].toString(); QVERIFY(restored.endsWith(".pdf"));
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.successCount(),1); QCOMPARE(read(restored),read(source)); QCOMPARE(read(first),QByteArray("keep"));

        controller.clearCompleted();
        const auto unicode=dir.filePath(QString(limit-9,'u')+QString::fromUtf8("😀")+".pdf"); QVERIFY(write(unicode,"unicode"));
        controller.setOperation(BatchController::Compress); controller.addFiles({unicode}); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        output=controller.queue()->get(0)["outputPath"].toString();
        QCOMPARE(QFileInfo(output).fileName(),QString(limit-9,'u')+".pdf.huf");
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QCOMPARE(controller.successCount(),1);
    }
    void impossibleExtensionCanBeCorrected() {
        QTemporaryDir dir;
        const auto limit=static_cast<qsizetype>(bitfold::outputNameLimit(std::filesystem::path(dir.path().toStdWString())));
        const auto source=dir.filePath("x."+QString(limit-2,'e')); QVERIFY(write(source,"contents"));
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.failedCount(),1); QVERIFY(controller.queue()->get(0)["detail"].toString().contains("extension"));
        controller.setOutput(controller.queue()->get(0)["jobId"].toString(),dir.filePath("short.huf"));
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QCOMPARE(controller.successCount(),1);
    }
    void invalidExplicitNamesRemainEditable() {
        QTemporaryDir dir; const auto source=dir.filePath("source.txt"); QVERIFY(write(source,"contents"));
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        const auto id=controller.queue()->get(0)["jobId"].toString();
        const auto limit=static_cast<qsizetype>(bitfold::outputNameLimit(std::filesystem::path(dir.path().toStdWString())));
        for(const auto& name:QStringList{"archive.huf ","archive.huf.",QString(limit+1,'x')}) {
            const auto output=dir.filePath(name); controller.setOutput(id,output); controller.start();
            QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
            const auto job=controller.queue()->getById(id);
            QCOMPARE(job["state"].toString(),QString("Failed")); QCOMPARE(job["outputPath"].toString(),output);
            QVERIFY(job["canEdit"].toBool()); QVERIFY(!job["detail"].toString().isEmpty());
            QCOMPARE(QDir(dir.path()).entryList(QDir::Files|QDir::Hidden).size(),1);
        }
        controller.setOutput(id,dir.filePath("fixed.huf"));controller.start();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);QCOMPARE(controller.successCount(),1);
    }
    void progressNeverDoubleCountsCompletedFile() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto source=dir.filePath("progress.txt"); QVERIFY(write(source,"progress"));
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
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
        BatchController controller; controller.addFiles({first}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); controller.start();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        controller.addFiles({second}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); QCOMPARE(controller.overallProgress(),0);
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.successCount(),2);
        controller.clearCompleted(); QCOMPARE(controller.successCount(),0); QCOMPARE(controller.queueCount(),0);
        QCOMPARE(controller.overallProgress(),0);
    }
    void failedOutputCanBeEditedAndRequeued() {
        QTemporaryDir dir; const auto source=dir.filePath("input"), collision=dir.filePath("exists"), fixed=dir.filePath("fixed.huf");
        QVERIFY(write(source,"data")); QVERIFY(write(collision,"keep"));
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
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
        BatchController controller; controller.setOperation(99); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); QCOMPARE(controller.operation(),int(BatchController::Auto));
        controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.failedCount(),1); controller.retryUnsuccessful(); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        QCOMPARE(controller.failedCount(),0); QCOMPARE(controller.pendingCount(),1);
    }
    void progressRefreshesOnlyTheActiveRow() {
        QTemporaryDir dir; const auto a=dir.filePath("a"), b=dir.filePath("b");
        QVERIFY(write(a,QByteArray(1000000,'A'))); QVERIFY(write(b,"b"));
        BatchController controller; controller.addFiles({a,b}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        bool broadUpdate=false;
        connect(controller.queue(),&QAbstractItemModel::dataChanged,this,[&](const QModelIndex& top,const QModelIndex& bottom) {
            broadUpdate=broadUpdate || top.row()!=bottom.row();
        });
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.successCount(),2); QVERIFY(!broadUpdate);
    }
    void cancellationStatusRemainsVisible() {
        QTemporaryDir dir; const auto source=dir.filePath("cancel.bin"); QVERIFY(write(source,QByteArray(16000000,'A')));
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        bool wrongStatus=false;
        connect(&controller,&BatchController::stateChanged,this,[&] {
            if(controller.cancelling()) wrongStatus=wrongStatus || (!controller.status().startsWith("Cancelling") && !controller.status().startsWith("Batch cancelled"));
        });
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); controller.cancel(); controller.start();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QVERIFY(!wrongStatus);
        QCOMPARE(controller.cancelledCount(),1); controller.retryUnsuccessful(); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); QCOMPARE(controller.cancelledCount(),0);
    }
    void mixedBatchAndUniqueNames() {
        QTemporaryDir dir; QVERIFY(dir.isValid()); QDir root(dir.path()); QVERIFY(root.mkdir("a")); QVERIFY(root.mkdir("b")); QVERIFY(root.mkdir("out"));
        const auto first=dir.filePath("a/same.txt"), second=dir.filePath("b/same.txt"), source=dir.filePath("source.txt"), archive=dir.filePath("restore.huf");
        QVERIFY(write(first,"one")); QVERIFY(write(second,"two")); QVERIFY(write(source,"restore"));
        std::atomic_bool cancelled{false}; QCOMPARE(bitfold::compress(std::filesystem::path(source.toStdWString()),std::filesystem::path(archive.toStdWString()),{},cancelled).status,bitfold::Status::Success);
        QVERIFY(write(dir.filePath("out/same.txt.huf"),"existing"));
        BatchController controller; controller.setOutputFolder(dir.filePath("out")); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); controller.addFiles({first,second,archive,first}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); QCOMPARE(controller.queue()->rowCount(),3);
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
        BatchController controller; controller.addFiles({archive}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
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
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        const auto archive = controller.queue()->get(0)["outputPath"].toString();
        QCOMPARE(archive, dir.filePath("report.v2 (1).pdf.huf"));
        controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 10000);
        QCOMPARE(controller.successCount(), 1);
        controller.clearCompleted(); controller.addFiles({archive}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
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
        BatchController controller; controller.setOutputFolder(dir.filePath("out")); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        controller.addFiles({first + ".huf", second + ".huf"}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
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
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); const auto id=controller.queue()->get(0)["jobId"].toString(); controller.setOutput(id,output); QVERIFY(write(output,"preserve")); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.failedCount(),1); QCOMPARE(read(output),QByteArray("preserve")); QVERIFY(QFile::remove(output)); controller.retryUnsuccessful(); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QCOMPARE(controller.successCount(),1); QVERIFY(QFile::exists(output));
    }
    void lateOutputCreationAndStableIds() {
        QTemporaryDir dir; const auto source=dir.filePath("source.bin"); QVERIFY(write(source,"input"));
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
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
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        auto job=controller.queue()->get(0);
        QCOMPARE(job["operation"].toString(),QString("Restore"));
        QVERIFY(!job["outputPath"].toString().endsWith(".huf"));
        controller.setOperation(BatchController::Compress); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        job=controller.queue()->get(0);
        QCOMPARE(job["operation"].toString(),QString("Compress"));
        QVERIFY(job["outputPath"].toString().endsWith(".huf"));
        const auto folder=dir.filePath("out"); QVERIFY(QDir().mkpath(folder));
        controller.setOutputFolder(folder); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        QCOMPARE(QFileInfo(controller.queue()->get(0)["outputPath"].toString()).absolutePath(),QFileInfo(folder).absoluteFilePath());
        QVERIFY(controller.status().contains("regenerated"));
    }
    void cancellationLeavesQueuedFiles() {
        QTemporaryDir dir; const auto first=dir.filePath("first.bin"), second=dir.filePath("second.txt"); QVERIFY(write(first,QByteArray(16*1024*1024,'A'))); QVERIFY(write(second,"later"));
        BatchController controller; controller.addFiles({first,second}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); controller.cancel(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QCOMPARE(controller.queue()->get(1)["state"].toString(),QString("Queued")); QVERIFY(!QFile::exists(second+".huf")); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); QVERIFY(QFile::exists(second+".huf"));
    }
    void modelCarriesInspectorResults() {
        QTemporaryDir dir; const auto source=dir.filePath("one.txt"); QVERIFY(write(source,"hello")); BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); controller.start(); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000); const auto job=controller.queue()->get(0); QCOMPARE(job["state"].toString(),QString("Completed")); QVERIFY(job["originalBytes"].toULongLong()>0); QVERIFY(job["detail"].toString().contains("Saved to:"));
    }
    void overallProgressDoesNotDoubleCountCompletedFiles() {
        QTemporaryDir dir;
        const auto first = dir.filePath("first.txt"), second = dir.filePath("second.txt");
        QVERIFY(write(first, "first")); QVERIFY(write(second, "second"));
        BatchController controller; controller.addFiles({first, second});
        QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(), 10000);
        int previous = 0;
        connect(&controller, &BatchController::stateChanged, this, [&] {
            const int progress = controller.overallProgress();
            QVERIFY2(progress >= previous, "Progress moved backwards between files");
            QVERIFY2(progress <= 100, "Completed file progress was counted twice");
            previous = progress;
        });
        controller.start();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 10000);
        QCOMPARE(controller.successCount(), 2);
        QCOMPARE(controller.overallProgress(), 100);
    }
    void closeWaitsForCancellation() {
        QTemporaryDir dir; const auto source=dir.filePath("large.bin"); QVERIFY(write(source,QByteArray(32*1024*1024,'A')));
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); QSignalSpy closed(&controller,&BatchController::closeReady);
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
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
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
        controller.setOperation(BatchController::Restore); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); controller.addFiles({archive}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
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
        controller.clearCompleted(); controller.setOperation(BatchController::Compress); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        const auto cancelId=controller.queue()->get(0)["jobId"].toString(); controller.setOutput(cancelId,cancelled);
        QTimer::singleShot(150,&controller,&BatchController::cancel); QElapsedTimer cancelTimer; cancelTimer.start(); controller.start();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QVERIFY(!QFile::exists(cancelled)); QVERIFY(cancelTimer.elapsed() >= 100);
        qInfo() << "Cancel including scheduled delay:" << cancelTimer.elapsed() << "ms";
    }
};
QTEST_GUILESS_MAIN(GuiTests)
#include "gui_tests.moc"
