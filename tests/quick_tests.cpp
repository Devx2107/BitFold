#include "BatchController.h"
#include <QtTest>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QQuickItem>
#include <QQuickStyle>
#include <QTemporaryDir>
#include <QFontDatabase>
#include <QFile>
#include <QTextStream>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QTimer>
#include <QElapsedTimer>

class QuickTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QCoreApplication::setOrganizationName("BitFoldTests");
        QCoreApplication::setApplicationName("QuickRegression");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,QDir::tempPath());
        QQuickStyle::setStyle("FluentWinUI3");
        if (QGuiApplication::platformName() == "offscreen") {
            QVERIFY(QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf") >= 0);
            QGuiApplication::setFont(QFont("Segoe UI", 10));
        }
    }
    void init() {
        QSettings settings;
        settings.setValue("inspectorWidth", 320);
        settings.setValue("inspectorRatio", -1);
        settings.sync();
    }
    void actualQmlEditingShortcutsAndLayouts() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        const auto a=directory.filePath("first.txt"), b=directory.filePath("second.txt");
        for (const auto& path : {a,b}) { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("payload"); }
        BatchController controller; controller.addFiles({a,b}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        QQmlApplicationEngine engine;
        QList<QQmlError> warnings;
        connect(&engine,&QQmlEngine::warnings,this,[&](const QList<QQmlError>& errors){ warnings.append(errors); });
        engine.setInitialProperties({{"controller",QVariant::fromValue(&controller)},{"savedTheme","dark"}});
        engine.loadFromModule("BitFoldTest","Main");
        QVERIFY2(!engine.rootObjects().isEmpty(),"QML root failed to load");
        auto* window=qobject_cast<QQuickWindow*>(engine.rootObjects().front()); QVERIFY(window);
        window->resize(1180,780); window->show(); QTest::qWait(100);
        const auto idA=controller.queue()->get(0)["jobId"].toString();
        const auto idB=controller.queue()->get(1)["jobId"].toString();
        QVERIFY(QMetaObject::invokeMethod(window,"toggleSelection",Q_ARG(QVariant,idA)));
        auto* inspector=window->findChild<QQuickItem*>("inlineInspector"); QVERIFY(inspector);
        auto* editor=inspector->findChild<QQuickItem*>("outputEditor"); QVERIFY(editor);
        const auto custom=directory.filePath("my custom name.huf");
        editor->forceActiveFocus(); editor->setProperty("text",custom);
        QVERIFY(QMetaObject::invokeMethod(editor,"textEdited"));
        QCOMPARE(controller.queue()->getById(idA)["outputPath"].toString(),custom);
        QVERIFY(QMetaObject::invokeMethod(window,"selectJob",Q_ARG(QVariant,idB)));
        QTest::qWait(30);
        const auto outputB=controller.queue()->getById(idB)["outputPath"].toString();
        QCOMPARE(editor->property("text").toString(),outputB);
        QVERIFY(QMetaObject::invokeMethod(editor,"editingFinished"));
        QCOMPARE(controller.queue()->getById(idA)["outputPath"].toString(),custom);
        QCOMPARE(controller.queue()->getById(idB)["outputPath"].toString(),outputB);
        editor->forceActiveFocus();
        QTest::keyClick(window,Qt::Key_A,Qt::ControlModifier);
        QVERIFY(!editor->property("selectedText").toString().isEmpty());
        QTest::keyClick(window,Qt::Key_Delete);
        QCOMPARE(controller.queueCount(),2); // Delete edits text; it must not remove selected jobs.
        controller.setOutput(idB,outputB);
        window->setProperty("reducedMotion",true);
        const auto screenshot=qEnvironmentVariable("BITFOLD_QUICK_SCREENSHOT");
        for (const auto& dimensions : {QSize(1180,780),QSize(800,600)}) {
            window->resize(dimensions); QTest::qWait(100);
            auto* button=window->findChild<QQuickItem*>("startButton"); QVERIFY(button);
            const auto origin=button->mapToScene(QPointF(0,0));
            QVERIFY(origin.x()>=0 && origin.y()>=0);
            QVERIFY(origin.x()+button->width()<=window->width()+1);
            QVERIFY(origin.y()+button->height()<=window->height()+1);
            if (!screenshot.isEmpty()) QVERIFY(window->grabWindow().save(screenshot+QString::number(dimensions.width())+".png"));
        }
        auto* theme=window->findChild<QQuickItem*>("themeBox"); QVERIFY(theme);
        theme->setProperty("currentIndex",1); QVERIFY(QMetaObject::invokeMethod(theme,"activated",Q_ARG(int,1)));
        QCOMPARE(window->property("themeChoice").toString(),QString("light"));
        QTest::qWait(50);
        if (!screenshot.isEmpty()) QVERIFY(window->grabWindow().save(screenshot+"light.png"));
        auto* start=window->findChild<QQuickItem*>("startButton"); QVERIFY(start);
        QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,start->mapToScene(QPointF(start->width()/2,start->height()/2)).toPoint());
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.successCount(),2);
        QVERIFY(QFile::exists(custom));
        QVERIFY(QFile::exists(outputB));
        const auto empty=directory.filePath("empty.txt");
        { QFile file(empty); QVERIFY(file.open(QIODevice::WriteOnly)); }
        controller.addFiles({empty}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        const auto emptyId=controller.queue()->get(2)["jobId"].toString();
        QVERIFY(QMetaObject::invokeMethod(window,"selectJob",Q_ARG(QVariant,emptyId)));
        start->forceActiveFocus(); QTest::keyClick(window,Qt::Key_Space);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.successCount(),3);
        auto* savings=inspector->findChild<QQuickItem*>("savingsLabel"); QVERIFY(savings);
        QCOMPARE(savings->property("text").toString(),QString("N/A"));
        if (!screenshot.isEmpty()) {
            // Presentation fixture for checking the completed-file panel at PDF-scale sizes.
            auto result=controller.queue()->getById(idA);
            result["name"]="Course notes.pdf";
            result["inputPath"]="C:/Documents/Course notes.pdf";
            result["outputPath"]="C:/Documents/Course notes.pdf.huf";
            result["originalBytes"]=18357623;
            result["archiveBytes"]=18095445;
            result["savings"]=100.0-(18095445.0/18357623.0*100.0);
            result["elapsed"]=0.471;
            window->resize(1180,780);
            inspector->setProperty("job",result);
            QTest::qWait(100);
            QVERIFY(window->grabWindow().save(screenshot+"results.png"));
        }
        for(const auto& warning:warnings) qWarning().noquote()<<warning.toString();
        QVERIFY2(warnings.isEmpty(),"QML emitted runtime warnings or binding errors");
    }
    void restorePdfThroughTheWindow() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        const auto source = directory.filePath("Course notes.pdf");
        const QByteArray contents("%PDF-1.7\nPDF restoration byte fixture\n");
        { QFile file(source); QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(contents), qint64(contents.size())); }
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000); controller.start();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 10000);
        QCOMPARE(controller.successCount(), 1);
        controller.clearCompleted();

        QQmlApplicationEngine engine;
        QList<QQmlError> warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError>& errors) { warnings.append(errors); });
        engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)}, {"savedTheme", "light"}});
        engine.loadFromModule("BitFoldTest", "Main");
        QVERIFY(!engine.rootObjects().isEmpty());
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().front()); QVERIFY(window);
        window->resize(1180, 780); window->show(); QTest::qWait(100);
        auto* picker = window->findChild<QObject*>("filesDialog"); QVERIFY(picker);
        QVERIFY(picker->setProperty("selectedFile", QUrl::fromLocalFile(source + ".huf")));
        QVERIFY(QMetaObject::invokeMethod(picker, "accepted")); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        QCOMPARE(controller.queueCount(), 1);
        const auto job = controller.queue()->get(0);
        const auto restored = directory.filePath("Course notes (1).pdf");
        QCOMPARE(job["operation"].toString(), QString("Restore"));
        QCOMPARE(job["outputPath"].toString(), restored);
        QVERIFY(QMetaObject::invokeMethod(window, "selectJob", Q_ARG(QVariant, job["jobId"])));
        auto* inspector = window->findChild<QQuickItem*>("inlineInspector"); QVERIFY(inspector);
        auto* editor = inspector->findChild<QQuickItem*>("outputEditor"); QVERIFY(editor);
        QTRY_COMPARE(editor->property("text").toString(), restored);
        auto* start = window->findChild<QQuickItem*>("startButton"); QVERIFY(start);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
            start->mapToScene(QPointF(start->width()/2, start->height()/2)).toPoint());
        QTRY_COMPARE_WITH_TIMEOUT(controller.successCount(), 1, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 10000);
        for (const auto& path : {source, restored}) {
            QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), contents);
        }
        QCOMPARE(controller.queue()->get(0)["state"].toString(), QString("Completed"));
        for (const auto& warning : warnings) qWarning().noquote() << warning.toString();
        QVERIFY2(warnings.isEmpty(), "QML emitted runtime warnings or binding errors");
    }
    void bothEnterKeysCommitFolderAndStartOnce() {
        for (const auto key : {Qt::Key_Return,Qt::Key_Enter}) {
            QTemporaryDir directory; const auto source=directory.filePath("notes.txt"),folder=directory.filePath("out");
            QVERIFY(QDir().mkdir(folder)); {QFile file(source); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("notes");}
            BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
            QQmlApplicationEngine engine;
            engine.setInitialProperties({{"controller",QVariant::fromValue(&controller)},{"savedTheme","light"}});
            engine.loadFromModule("BitFoldTest","Main"); QVERIFY(!engine.rootObjects().isEmpty());
            auto* window=qobject_cast<QQuickWindow*>(engine.rootObjects().front()); QVERIFY(window);
            window->resize(1180,780); window->show(); window->requestActivate(); QTest::qWait(100);
            auto* field=window->findChild<QQuickItem*>("outputFolderField"); QVERIFY(field);
            field->forceActiveFocus(); field->setProperty("text",folder); QVERIFY(QMetaObject::invokeMethod(field,"textEdited"));
            QTest::keyClick(window,key,Qt::ControlModifier);
            QTRY_COMPARE_WITH_TIMEOUT(controller.successCount(),1,10000);
            QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
            QCOMPARE(controller.outputFolder(),folder);
            QCOMPARE(controller.queue()->get(0)["outputPath"].toString(),directory.filePath("out/notes.txt.huf"));
            QVERIFY(QFile::exists(directory.filePath("out/notes.txt.huf")));
            QVERIFY(!QFile::exists(source+".huf")); QCOMPARE(controller.queueCount(),1);
            QTest::keyClick(window,key,Qt::ControlModifier); QTest::qWait(100);
            QCOMPARE(controller.successCount(),1); QCOMPARE(controller.failedCount(),0);
        }
    }
    void mouseStartCommitsDraftWithoutLosingClick() {
        QTemporaryDir directory; const auto source=directory.filePath("notes.txt"),folder=directory.filePath("out");
        QVERIFY(QDir().mkdir(folder)); {QFile f(source); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("notes");}
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QQmlApplicationEngine engine; engine.setInitialProperties({{"controller",QVariant::fromValue(&controller)},{"savedTheme","light"}});
        engine.loadFromModule("BitFoldTest","Main"); QVERIFY(!engine.rootObjects().isEmpty());
        auto* window=qobject_cast<QQuickWindow*>(engine.rootObjects().front()); QVERIFY(window);
        window->resize(1180,780);window->show();QTest::qWait(100);
        auto* field=window->findChild<QQuickItem*>("outputFolderField"); QVERIFY(field);
        field->forceActiveFocus();field->setProperty("text",folder);QVERIFY(QMetaObject::invokeMethod(field,"textEdited"));
        auto* start=window->findChild<QQuickItem*>("startButton");QVERIFY(start);
        QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,start->mapToScene(QPointF(start->width()/2,start->height()/2)).toPoint());
        QTRY_COMPARE_WITH_TIMEOUT(controller.successCount(),1,10000);QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QCOMPARE(controller.outputFolder(),folder);QVERIFY(QFile::exists(directory.filePath("out/notes.txt.huf")));
    }
    void removalPreservesUnrelatedInspector() {
        QTemporaryDir directory; const auto a=directory.filePath("a.txt"),b=directory.filePath("b.txt");
        for(const auto& path:{a,b}){QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write("bytes");}
        BatchController controller;controller.addFiles({a,b});QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        QQmlApplicationEngine engine;engine.setInitialProperties({{"controller",QVariant::fromValue(&controller)},{"savedTheme","light"}});
        engine.loadFromModule("BitFoldTest","Main");QVERIFY(!engine.rootObjects().isEmpty());
        auto* window=qobject_cast<QQuickWindow*>(engine.rootObjects().front());QVERIFY(window);
        const auto idA=controller.queue()->get(0)["jobId"],idB=controller.queue()->get(1)["jobId"];
        QVERIFY(QMetaObject::invokeMethod(window,"toggleSelection",Q_ARG(QVariant,idA)));
        QVERIFY(QMetaObject::invokeMethod(window,"selectJob",Q_ARG(QVariant,idB)));
        QVERIFY(QMetaObject::invokeMethod(window,"removeSelection"));
        QCOMPARE(controller.queueCount(),1);QCOMPARE(window->property("selectedId").toString(),idB.toString());
        QCOMPARE(window->property("selectedJob").toMap()["jobId"],idB);
        QVERIFY(QMetaObject::invokeMethod(window,"toggleSelection",Q_ARG(QVariant,idB)));
        QVERIFY(QMetaObject::invokeMethod(window,"removeSelection"));
        QCOMPARE(controller.queueCount(),0);QVERIFY(window->property("selectedId").toString().isEmpty());
        QVERIFY(window->property("selectedJob").isNull());
    }
    void largeImportKeepsActualWindowResponsive() {
        QTemporaryDir directory;QVERIFY(QDir().mkdir(directory.filePath("out")));
        QStringList sources;
        for(int i=0;i<400;++i) {
            const auto folder=directory.filePath(QString::number(i));QVERIFY(QDir().mkdir(folder));
            const auto path=folder+"/same.pdf";QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));file.write("PDF bytes");sources<<path;
        }
        BatchController controller;controller.setOutputFolder(directory.filePath("out"));
        QQmlApplicationEngine engine;QList<QQmlError> warnings;
        connect(&engine,&QQmlEngine::warnings,this,[&](const QList<QQmlError>& errors){warnings.append(errors);});
        engine.setInitialProperties({{"controller",QVariant::fromValue(&controller)},{"savedTheme","light"}});
        engine.loadFromModule("BitFoldTest","Main");QVERIFY(!engine.rootObjects().isEmpty());
        auto* window=qobject_cast<QQuickWindow*>(engine.rootObjects().front());QVERIFY(window);
        window->resize(1180,780);window->show();QTest::qWait(100);
        auto* start=window->findChild<QQuickItem*>("startButton");QVERIFY(start);
        auto* cancel=window->findChild<QQuickItem*>("cancelButton");QVERIFY(cancel);
        QElapsedTimer elapsed;elapsed.start();qint64 last=0,gap=0;int ticks=0;
        QTimer heartbeat;heartbeat.setInterval(20);
        connect(&heartbeat,&QTimer::timeout,this,[&]{auto now=elapsed.elapsed();gap=qMax(gap,now-last);last=now;++ticks;});
        heartbeat.start();controller.addFiles(sources);
        QVERIFY(controller.preparing());QVERIFY(!start->isEnabled());QVERIFY(cancel->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        gap=qMax(gap,elapsed.elapsed()-last);heartbeat.stop();
        QCOMPARE(controller.queueCount(),400);QVERIFY(start->isEnabled());QVERIFY(gap<500);QVERIFY(ticks>0);
        auto* view=window->findChild<QQuickItem*>("queueView");QVERIFY(view);
        QTRY_COMPARE(view->property("count").toInt(),400);
        qInfo()<<"Rendered QML 400-file import ms:"<<elapsed.elapsed()<<"heartbeat ticks:"<<ticks<<"maximum gap ms:"<<gap;
        for(const auto& warning:warnings)qWarning().noquote()<<warning.toString();
        QVERIFY2(warnings.isEmpty(),"Bulk import produced QML warnings");
    }
    void filePickerAndExternalBatchDrop() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        const auto pdf=directory.filePath(QString::fromUtf8("lecture #1 50% λ.pdf"));
        const auto second=directory.filePath("second.pdf"), third=directory.filePath("third.txt");
        for (const auto& path : {pdf,second,third}) {
            QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write("%PDF-1.4\nfile intake regression\n")>0);
        }
        BatchController controller;
        QQmlApplicationEngine engine;
        QList<QQmlError> warnings;
        connect(&engine,&QQmlEngine::warnings,this,[&](const QList<QQmlError>& errors) { warnings.append(errors); });
        engine.setInitialProperties({{"controller",QVariant::fromValue(&controller)},{"savedTheme","light"}});
        engine.loadFromModule("BitFoldTest","Main");
        QVERIFY(!engine.rootObjects().isEmpty());
        auto* window=qobject_cast<QQuickWindow*>(engine.rootObjects().front()); QVERIFY(window);
        window->show(); QTest::qWait(100);
        auto* picker=window->findChild<QObject*>("filesDialog"); QVERIFY(picker);
        QVERIFY(picker->setProperty("selectedFile",QUrl::fromLocalFile(pdf)));
        QVERIFY(QMetaObject::invokeMethod(picker,"accepted")); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        for(const auto& warning:warnings) qWarning().noquote()<<warning.toString();
        QCOMPARE(controller.queueCount(),1);
        QCOMPARE(controller.queue()->get(0)["inputPath"].toString(),QFileInfo(pdf).absoluteFilePath());
        // currentFiles is the writable alias used to seed the native helper's
        // multi-selection; accepted still executes the real selectedFiles handler.
        QVERIFY(picker->setProperty("currentFiles",QVariant::fromValue(QList<QUrl>{QUrl::fromLocalFile(pdf),QUrl::fromLocalFile(second)})));
        QVERIFY(QMetaObject::invokeMethod(picker,"accepted")); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        QCOMPARE(controller.queueCount(),2); // The previously added PDF is deduplicated.
        auto* area=window->findChild<QQuickItem*>("queueDropArea"); QVERIFY(area);
        const auto position=area->mapToScene(QPointF(area->width()/2,area->height()/2));
        QMimeData mime; mime.setUrls({QUrl::fromLocalFile(second),QUrl::fromLocalFile(third)});
        QDragEnterEvent enter(position.toPoint(),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
        QCoreApplication::sendEvent(window,&enter); QVERIFY(enter.isAccepted());
        QDropEvent drop(position,Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
        QCoreApplication::sendEvent(window,&drop); QVERIFY(drop.isAccepted()); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        QCOMPARE(controller.queueCount(),3);
        auto* view=window->findChild<QQuickItem*>("queueView"); QVERIFY(view);
        QTRY_COMPARE(view->property("count").toInt(),3);
        // A hidden native test window need not run a render/polish pass. Flush
        // layout explicitly and verify a delegate, independently of selection.
        QVERIFY(QMetaObject::invokeMethod(view,"forceLayout"));
        QQuickItem* firstRow=nullptr;
        QVERIFY(QMetaObject::invokeMethod(view,"itemAtIndex",Q_RETURN_ARG(QQuickItem*,firstRow),Q_ARG(int,0)));
        QVERIFY(firstRow);
        QCOMPARE(firstRow->property("name").toString(),QFileInfo(pdf).fileName());
        QMimeData text; text.setText("not a file drop");
        QDragEnterEvent invalid(position.toPoint(),Qt::CopyAction,&text,Qt::LeftButton,Qt::NoModifier);
        QCoreApplication::sendEvent(window,&invalid); QVERIFY(!invalid.isAccepted());
        const auto screenshot=qEnvironmentVariable("BITFOLD_QUICK_SCREENSHOT");
        if (!screenshot.isEmpty()) QVERIFY(window->grabWindow().save(screenshot+"intake.png"));
        view->forceActiveFocus(); view->setProperty("currentIndex",0);
        QTest::keyClick(window,Qt::Key_Down);
        QCOMPARE(window->property("selectedId").toString(),controller.queue()->get(1)["jobId"].toString());
        QTest::keyClick(window,Qt::Key_Space);
        QCOMPARE(window->property("selectedCount").toInt(),1);
        QTest::keyClick(window,Qt::Key_Delete);
        QTRY_COMPARE(controller.queueCount(),2);
        for(const auto& warning:warnings) qWarning().noquote()<<warning.toString();
        QVERIFY2(warnings.isEmpty(),"File intake emitted QML runtime warnings");
    }
    void splitterDragAndStaticBackground() {
        BatchController controller;
        QQmlApplicationEngine engine;
        QList<QQmlError> warnings;
        connect(&engine,&QQmlEngine::warnings,this,[&](const QList<QQmlError>& errors) { warnings.append(errors); });
        engine.setInitialProperties({{"controller",QVariant::fromValue(&controller)},{"savedTheme","light"}});
        engine.loadFromModule("BitFoldTest","Main");
        QVERIFY(!engine.rootObjects().isEmpty());
        auto* window=qobject_cast<QQuickWindow*>(engine.rootObjects().front()); QVERIFY(window);
        window->resize(1180,780); window->show(); QTest::qWait(100);
        auto* inspector=window->findChild<QQuickItem*>("inlineInspector"); QVERIFY(inspector);
        auto* handle=window->findChild<QQuickItem*>("workspaceDivider"); QVERIFY(handle);
        const qreal before=inspector->width();
        const auto origin=handle->mapToScene(QPointF(handle->width()/2,handle->height()/2)).toPoint();
        QTest::mouseMove(window,origin);
        QTest::mousePress(window,Qt::LeftButton,Qt::NoModifier,origin);
        QTest::mouseMove(window,origin-QPoint(20,0),30);
        QTest::mouseMove(window,origin-QPoint(100,0),50);
        QTest::mouseRelease(window,Qt::LeftButton,Qt::NoModifier,origin-QPoint(100,0));
        QTRY_VERIFY(inspector->width()>before+60);
        const qreal dragged=inspector->width();
        QTRY_COMPARE(QSettings().value("inspectorWidth").toInt(),qRound(dragged));
        handle->forceActiveFocus(); QTest::keyClick(window,Qt::Key_Right);
        QTRY_VERIFY(inspector->width()<dragged-20);
        QTest::keyClick(window,Qt::Key_Home); QTRY_COMPARE(qRound(inspector->width()),320);
        auto* background=window->findChild<QQuickItem*>("windowBackground"); QVERIFY(background);
        window->setProperty("reducedMotion",true); QTest::qWait(220);
        QCOMPARE(background->property("color"),window->property("color"));
        QVERIFY(background->childItems().isEmpty());
        const auto firstFrame=window->grabWindow(); QVERIFY(!firstFrame.isNull());
        QTest::qWait(180); QCOMPARE(window->grabWindow(),firstFrame);
        const auto screenshot=qEnvironmentVariable("BITFOLD_QUICK_SCREENSHOT");
        if (!screenshot.isEmpty()) QVERIFY(window->grabWindow().save(screenshot+"static.png"));
        window->resize(800,600); QTest::qWait(50); QVERIFY(inspector->isVisible());
        window->resize(1180,780); QTest::qWait(50); QVERIFY(inspector->isVisible());
        QCOMPARE(qRound(inspector->width()),320);
        QVERIFY(QMetaObject::invokeMethod(window,"resizeInspector",Q_ARG(QVariant,80)));
        QTRY_COMPARE(qRound(inspector->width()),80);
        QTRY_COMPARE(QSettings().value("inspectorWidth").toInt(),80);
        {
            QQmlApplicationEngine reopened;
            reopened.setInitialProperties({{"controller",QVariant::fromValue(&controller)},{"savedTheme","light"}});
            reopened.loadFromModule("BitFoldTest","Main");
            QVERIFY(!reopened.rootObjects().isEmpty());
            auto* restored=qobject_cast<QQuickWindow*>(reopened.rootObjects().front()); QVERIFY(restored);
            restored->resize(1180,780); restored->show();
            auto* restoredInspector=restored->findChild<QQuickItem*>("inlineInspector"); QVERIFY(restoredInspector);
            QTRY_COMPARE(qRound(restoredInspector->width()),80);
            restored->close();
        }
        QVERIFY(QMetaObject::invokeMethod(window,"resizeInspector",Q_ARG(QVariant,320)));
        for(const auto& warning:warnings) qWarning().noquote()<<warning.toString();
        QVERIFY2(warnings.isEmpty(),"Split view or background emitted QML runtime warnings");
    }
    void animatedProcessingAndCancel() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        const auto source=directory.filePath("64MiB.bin");
        { QFile file(source); QVERIFY(file.open(QIODevice::WriteOnly));
          QByteArray chunk(1024*1024,'\0');
          for (int i=0;i<chunk.size();++i) chunk[i]=char(i%256);
          for (int i=0;i<64;++i) QCOMPARE(file.write(chunk),qint64(chunk.size())); }
        BatchController controller; controller.addFiles({source}); QTRY_VERIFY_WITH_TIMEOUT(!controller.preparing(),10000);
        QQmlApplicationEngine engine;
        QList<QQmlError> warnings;
        connect(&engine,&QQmlEngine::warnings,this,[&](const QList<QQmlError>& errors) { warnings.append(errors); });
        engine.setInitialProperties({{"controller",QVariant::fromValue(&controller)},{"savedTheme","dark"}});
        engine.loadFromModule("BitFoldTest","Main"); QVERIFY(!engine.rootObjects().isEmpty());
        auto* window=qobject_cast<QQuickWindow*>(engine.rootObjects().front()); QVERIFY(window);
        const auto job=controller.queue()->get(0);
        QVERIFY(QMetaObject::invokeMethod(window,"selectJob",Q_ARG(QVariant,job["jobId"])));
        window->resize(1180,780); window->show(); window->setProperty("reducedMotion",false); QTest::qWait(100);
        auto* background=window->findChild<QQuickItem*>("windowBackground"); QVERIFY(background);
        QCOMPARE(background->property("color"),window->property("color"));
        auto* progress=window->findChild<QQuickItem*>("overallProgressBar"); QVERIFY(progress);
        auto* start=window->findChild<QQuickItem*>("startButton"); QVERIFY(start);
        auto* cancel=window->findChild<QQuickItem*>("cancelButton"); QVERIFY(cancel);
        QElapsedTimer clock; clock.start(); qint64 previous=0, maximumGap=0; int ticks=0;
        QTimer heartbeat; heartbeat.setInterval(20);
        connect(&heartbeat,&QTimer::timeout,this,[&] { const auto now=clock.elapsed(); maximumGap=qMax(maximumGap,now-previous); previous=now; ++ticks; });
        heartbeat.start();
        const auto screenshot=qEnvironmentVariable("BITFOLD_QUICK_SCREENSHOT");
        bool captureOk=true, cancelledThroughButton=false;
        QTimer::singleShot(120,window,[&] { if (!screenshot.isEmpty()) captureOk=window->grabWindow().save(screenshot+"processing.png"); });
        QTimer::singleShot(250,window,[&] {
            if (!controller.busy()) return;
            QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,cancel->mapToScene(QPointF(cancel->width()/2,cancel->height()/2)).toPoint());
            cancelledThroughButton=true;
        });
        QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,start->mapToScene(QPointF(start->width()/2,start->height()/2)).toPoint());
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(),10000);
        heartbeat.stop();
        QVERIFY(cancelledThroughButton); QCOMPARE(controller.cancelledCount(),1);
        QVERIFY(!QFile::exists(job["outputPath"].toString()));
        QVERIFY(captureOk); QVERIFY(ticks>=3); QVERIFY(maximumGap<1000);
        qInfo()<<"Animated QML cancellation elapsed ms:"<<clock.elapsed()<<"heartbeat ticks:"<<ticks<<"maximum gap ms:"<<maximumGap;
        for(const auto& warning:warnings) qWarning().noquote()<<warning.toString();
        QVERIFY2(warnings.isEmpty(),"Animated processing emitted QML runtime warnings");
    }
};
QTEST_MAIN(QuickTests)
#include "quick_tests.moc"
