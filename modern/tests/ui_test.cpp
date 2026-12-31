#include "editor.h"
#include "printing.h"
#include "localization.h"
#include "session.h"
#include <QPrinter>
#include <QTextDocument>
#include <QContextMenuEvent>
#include "theme.h"
#include "window.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>
class FolderUrlRecorder : public QObject {
    Q_OBJECT
  public:
    QUrl opened;
  public slots:
    void capture(const QUrl &url) { opened = url; }
};
class UiTest : public QObject {
    Q_OBJECT
  private slots:
    void initTestCase() {
        qApp->setStyle(QStringLiteral("Fusion"));
        qApp->setFont(QFont(QStringLiteral("Segoe UI"), 10));
        QCoreApplication::setOrganizationName(QStringLiteral("SourceNavigatorTests"));
        QCoreApplication::setApplicationName(QStringLiteral("Workflow"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
    }
    void startupPreferenceAndMissingDirectory() {
        QTemporaryDir d;
        QSettings settings;
        settings.setValue(QStringLiteral("session/lastProject"), d.path());
        settings.setValue(QStringLiteral("session/reopen"), true);
        QCOMPARE(startupProject(),d.path());
        settings.setValue(QStringLiteral("session/reopen"),false);
        QVERIFY(startupProject().isEmpty());
        QCOMPARE(startupProject(d.path()),d.path());
        settings.setValue(QStringLiteral("session/reopen"),true);
        settings.setValue(QStringLiteral("session/lastProject"),d.filePath(QStringLiteral("missing")));
        QVERIFY(startupProject().isEmpty());
        settings.remove(QStringLiteral("session"));
    }
    void printEscapingAndPagination() {
        QTemporaryDir d;
        QJsonArray rows;
        for(int i=1;i<=200;++i) rows.append(QJsonObject{{QStringLiteral("line"),i},{QStringLiteral("before"),QStringLiteral("if (a < b && b > 0) <script>text</script>")},{QStringLiteral("after"),QStringLiteral("new_value")}});
        QJsonArray entries{QJsonObject{{QStringLiteral("path"),QStringLiteral("file<&>.cpp")},{QStringLiteral("count"),200},{QStringLiteral("preview"),rows}}};
        auto html=replacementHtml(entries,QStringLiteral("root<&>"));
        QVERIFY(html.contains(QStringLiteral("&lt;script&gt;")));
        QVERIFY(!html.contains(QStringLiteral("<script>")));
        QCOMPARE(html.count(QStringLiteral("new_value")),200);
        QPrinter printer;printer.setOutputFormat(QPrinter::PdfFormat);printer.setOutputFileName(d.filePath(QStringLiteral("matches.pdf")));
        QTextDocument document;document.setHtml(html);document.print(&printer);
        QVERIFY(QFileInfo(printer.outputFileName()).size()>10000);
        auto out=qEnvironmentVariable("SN_SCREENSHOT_DIR");
        if(!out.isEmpty()) {QDir().mkpath(out);QFile::remove(out+QStringLiteral("/print-preview.pdf"));QFile::copy(printer.outputFileName(),out+QStringLiteral("/print-preview.pdf"));}
    }
    void languageMenusAndPanelIcons() {
        const QStringList languages={QStringLiteral("it"),QStringLiteral("en"),QStringLiteral("fr"),QStringLiteral("de")};
        const QStringList fileNames={QStringLiteral("File"),QStringLiteral("File"),QStringLiteral("Fichier"),QStringLiteral("Datei")};
        for(int i=0;i<languages.size();++i) {
            setUiLanguage(languages[i]);Window w;w.show();QTest::qWait(50);
            QCOMPARE(w.menuBar()->actions().first()->text(),fileNames[i]);
            QVERIFY(!w.findChild<QPushButton *>(QStringLiteral("expandEditor"))->icon().isNull());
            QVERIFY(w.windowTitle().contains(QString::fromLatin1(SOURCE_NAVIGATOR_VERSION)));
            QVERIFY(w.windowTitle().startsWith(QStringLiteral("Code Navigator")));
            auto toggle=w.findChild<QToolButton *>(QStringLiteral("replaceToggle"));
            auto area=w.findChild<QWidget *>(QStringLiteral("replaceArea"));
            QVERIFY(toggle && area && !area->isVisible());
            w.resize(1080,680);
            QTest::qWait(50);
            auto combo=w.findChild<QComboBox *>(QStringLiteral("themes"));
            QVERIFY(combo->isVisible());
            QVERIFY(w.findChild<QPushButton *>(QStringLiteral("goToSymbol"))->isVisible());
            toggle->click();QVERIFY(area->isVisible());
            QVERIFY(w.findChild<QTreeWidget *>(QStringLiteral("searchResults"))->height()>60);
            toggle->click();QVERIFY(!area->isVisible());
            auto out=qEnvironmentVariable("SN_SCREENSHOT_DIR");
            if(!out.isEmpty()) {QDir().mkpath(out);w.grab().save(out+QStringLiteral("/compact-%1.png").arg(languages[i]));}
        }
        setUiLanguage(QStringLiteral("it"));
    }
    void editorContextMenuUsesClickedWord() {
        Editor editor;editor.resize(600,200);editor.show();
        editor.sends(SCI_SETTEXT,0,"first alpha last");editor.send(SCI_GOTOPOS,0);
        QCOMPARE(editor.wordAtPosition(8),QStringLiteral("alpha"));
        QVERIFY(editor.wordAtPosition(5).isEmpty());
        QSignalSpy spy(&editor,&Editor::crossReferenceRequested);
        bool actionFound=false;
        QTest::qWait(50);
        QTimer::singleShot(0,&editor,[&]{
            auto menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
            QVERIFY(menu);QTimer::singleShot(5000,menu,&QMenu::close);
            auto action=menu->findChild<QAction *>(QStringLiteral("editorCrossReference"));
            QVERIFY(action && action->isEnabled());actionFound=true;
            menu->setActiveAction(action);QTest::keyClick(menu,Qt::Key_Return);
        });
        QPoint point(int(editor.send(SCI_POINTXFROMPOSITION,0,8)),int(editor.send(SCI_POINTYFROMPOSITION,0,8))+5);
        QContextMenuEvent event(QContextMenuEvent::Mouse,point,editor.viewport()->mapToGlobal(point));
        QApplication::sendEvent(editor.viewport(),&event);
        QVERIFY(actionFound);QCOMPARE(spy.count(),1);QCOMPARE(spy.takeFirst().at(0).toString(),QStringLiteral("alpha"));
    }
    void pdfExportDoesNotNeedAPrinter() {
        QTemporaryDir d;
        QJsonObject row{{QStringLiteral("line"),9},{QStringLiteral("before"),QStringLiteral("before <&>")},{QStringLiteral("after"),QStringLiteral("after")}};
        QJsonObject file{{QStringLiteral("path"),QStringLiteral("src/file.cpp")},{QStringLiteral("count"),1},{QStringLiteral("preview"),QJsonArray{row}}};
        QJsonArray entries{file};
        QString error;const auto path=d.filePath(QStringLiteral("matches.pdf"));
        QVERIFY2(exportReplacementsPdf(entries,QStringLiteral("project"),path,error),qPrintable(error));
        QFile pdf(path);QVERIFY(pdf.open(QIODevice::ReadOnly));QVERIFY(pdf.read(8).startsWith("%PDF-"));QVERIFY(pdf.size()>1000);
        QVERIFY(!exportReplacementsPdf(entries,QStringLiteral("project"),d.filePath(QStringLiteral("missing/matches.pdf")),error));
    }
    void rejectLowContrast() {
        auto t = Theme::presets()[0];
        t.foreground = t.background;
        QVERIFY(!t.validate().isEmpty());
    }
    void utf16PreservesEncoding() {
        QTemporaryDir d;
        auto p = d.filePath(QStringLiteral("unicode.rs"));
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        const auto original = QByteArray::fromHex("fffe6c0065007400200078003b000d000a00");
        f.write(original);
        f.close();
        Editor e;
        QString error;
        QVERIFY2(e.load(p, error), qPrintable(error));
        QCOMPARE(e.send(SCI_GETEOLMODE), sptr_t(SC_EOL_CRLF));
        QVERIFY(e.save(error));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), original);
    }
    void unrepresentableCharacterDoesNotChangeFile() {
        QTemporaryDir d;
        auto p = d.filePath(QStringLiteral("ansi.c"));
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("//\xe8");
        f.close();
        Editor e;
        QString error;
        QVERIFY(e.load(p, error));
        auto extra = QStringLiteral("日本").toUtf8();
        e.sends(SCI_APPENDTEXT, extra.size(), extra.constData());
        QVERIFY(!e.save(error));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("//\xe8"));
    }
    void binaryRejected() {
        QTemporaryDir d;
        auto p = d.filePath(QStringLiteral("fake.c"));
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray("a\0b", 3));
        f.close();
        Editor e;
        QString error;
        QVERIFY(!e.load(p, error));
    }
    void fileTypeSortingAndPermanentExclusions() {
        QTemporaryDir workspace;
        QVERIFY(workspace.isValid());
        qputenv("SN_DATA_DIR", workspace.filePath(QStringLiteral("profile")).toUtf8());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                           workspace.filePath(QStringLiteral("settings")));
        QSettings().remove(QStringLiteral("files/excludedExtensions"));
        const auto root = workspace.filePath(QStringLiteral("sources"));
        QDir().mkpath(root);
        for (const auto &group : {qMakePair(QStringLiteral("c"), 2),
                                  qMakePair(QStringLiteral("cpp"), 10),
                                  qMakePair(QStringLiteral("rs"), 3)}) {
            for (int i = 0; i < group.second; ++i) {
                QFile file(root + QStringLiteral("/sample%1.%2").arg(i).arg(group.first));
                QVERIFY(file.open(QIODevice::WriteOnly));
                file.write("// probe\n");
                file.write(QByteArray(group.second == 10 ? 1024 : group.second == 3 ? 2048 : 512, 'x'));
            }
        }
        Window window;
        window.show();
        bool inspected = false;
        QTimer watcher;
        watcher.setInterval(20);
        connect(&watcher, &QTimer::timeout, &window, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog || dialog->windowTitle() != QStringLiteral("File da includere")) return;
            watcher.stop();
            QTimer::singleShot(10000, dialog, &QDialog::reject);
            auto list = dialog->findChild<QTreeWidget *>(QStringLiteral("fileTypeList"));
            QVERIFY(list);
            QCOMPARE(list->topLevelItemCount(), 3);
            auto header = list->header();
            const auto clickCount = [&] {
                QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier,
                                  QPoint(header->sectionViewportPosition(1) + 8, header->height() / 2));
            };
            clickCount();
            QCOMPARE(header->sortIndicatorSection(), 1);
            QCOMPARE(list->topLevelItem(0)->data(1, Qt::UserRole).toInt(),
                     header->sortIndicatorOrder() == Qt::AscendingOrder ? 2 : 10);
            clickCount();
            QCOMPARE(list->topLevelItem(0)->data(1, Qt::UserRole).toInt(),
                     header->sortIndicatorOrder() == Qt::AscendingOrder ? 2 : 10);
            QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier,
                              QPoint(header->sectionViewportPosition(2) + 8, header->height() / 2));
            QCOMPARE(header->sortIndicatorSection(), 2);
            QCOMPARE(list->topLevelItem(0)->data(2, Qt::UserRole).toLongLong(),
                     header->sortIndicatorOrder() == Qt::AscendingOrder ? 2 * (512 + 9) : 10 * (1024 + 9));
            for (int i = 0; i < list->topLevelItemCount(); ++i) {
                auto row = list->topLevelItem(i);
                if (row->text(0) == QStringLiteral("rs")) {
                    row->setCheckState(3, Qt::Checked);
                    QCOMPARE(row->checkState(0), Qt::Unchecked);
                }
            }
            inspected = true;
            dialog->accept();
        });
        watcher.start();
        window.openProject(root);
        QTRY_VERIFY_WITH_TIMEOUT(inspected, 15000);
        QTRY_VERIFY_WITH_TIMEOUT(QSettings().value(QStringLiteral("files/excludedExtensions"))
                                     .toStringList().contains(QStringLiteral("rs")), 5000);
        auto projectTree = window.findChild<QTreeView *>(QStringLiteral("projectTree"));
        auto proxy = qobject_cast<QSortFilterProxyModel *>(projectTree->model());
        auto model = qobject_cast<QFileSystemModel *>(proxy->sourceModel());
        const auto rustFile = root + QStringLiteral("/sample0.rs");
        QTRY_VERIFY(model->index(rustFile).isValid());
        QVERIFY(!proxy->mapFromSource(model->index(rustFile)).isValid());
        QTRY_VERIFY_WITH_TIMEOUT(!window.findChild<QProgressBar *>()->isVisible(), 30000);
        auto search = window.findChild<QLineEdit *>(QStringLiteral("searchPattern"));
        auto results = window.findChild<QTreeWidget *>(QStringLiteral("searchResults"));
        search->setText(QStringLiteral("probe"));
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 12, 15000);
        search->clear();
        bool hiddenInDialog = false;
        QTimer::singleShot(0, &window, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto list = dialog->findChild<QTreeWidget *>(QStringLiteral("fileTypeList"));
            QVERIFY(list);
            QCOMPARE(list->topLevelItemCount(), 2);
            list->sortByColumn(1, Qt::DescendingOrder);
            hiddenInDialog = true;
            dialog->accept();
        });
        window.findChild<QPushButton *>(QStringLiteral("fileTypes"))->click();
        QVERIFY(hiddenInDialog);
        QVERIFY(!window.findChild<QProgressBar *>()->isVisible());
        bool restored = false;
        QTimer::singleShot(0, &window, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto list = dialog->findChild<QTreeWidget *>(QStringLiteral("excludedExtensionsList"));
            QVERIFY(list);
            QCOMPARE(list->topLevelItemCount(), 1);
            list->topLevelItem(0)->setCheckState(0, Qt::Unchecked);
            restored = true;
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("excludedExtensionsAction"))->trigger();
        QVERIFY(restored);
        QVERIFY(QSettings().value(QStringLiteral("files/excludedExtensions")).toStringList().isEmpty());
        QTRY_VERIFY(proxy->mapFromSource(model->index(rustFile)).isValid());
    }
    void fileNameSearchPreviewAndMultipleEditors() {
        QTemporaryDir workspace;
        QVERIFY(workspace.isValid());
        qputenv("SN_DATA_DIR", workspace.filePath(QStringLiteral("profile")).toUtf8());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                           workspace.filePath(QStringLiteral("settings")));
        QSettings().remove(QStringLiteral("files/excludedExtensions"));
        const auto root = workspace.filePath(QStringLiteral("Progetto à 日本"));
        QDir().mkpath(root + QStringLiteral("/src/core"));
        QDir().mkpath(root + QStringLiteral("/tests"));
        QDir().mkpath(root + QStringLiteral("/build"));
        for (const auto &name : {QStringLiteral("src/core/sample.cpp"), QStringLiteral("tests/test_file.cpp"),
                                 QStringLiteral("build/generated.cpp"), QStringLiteral("unknown.abc")}) {
            QFile file(root + QLatin1Char('/') + name);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("// sample preview\nint value = 3;\n");
        }
        QFile binary(root + QStringLiteral("/binary.cpp"));
        QVERIFY(binary.open(QIODevice::WriteOnly));binary.write(QByteArray("a\0b", 3));binary.close();
        Window window;
        window.show();
        bool discoveryDismissed = false;
        QTimer watcher;watcher.setInterval(20);
        connect(&watcher, &QTimer::timeout, &window, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (dialog && dialog->windowTitle() == QStringLiteral("File da includere")) {
                watcher.stop();discoveryDismissed = true;dialog->reject();
            }
        });
        watcher.start();window.openProject(root);
        QTRY_VERIFY_WITH_TIMEOUT(discoveryDismissed, 10000);
        auto scope = window.findChild<QComboBox *>(QStringLiteral("searchScope"));
        auto mode = window.findChild<QComboBox *>(QStringLiteral("searchMode"));
        auto pattern = window.findChild<QLineEdit *>(QStringLiteral("searchPattern"));
        auto path = window.findChild<QLineEdit *>(QStringLiteral("pathFilter"));
        auto results = window.findChild<QTreeWidget *>(QStringLiteral("searchResults"));
        auto tabs = window.findChild<QTabWidget *>(QStringLiteral("editorTabs"));
        auto preview = window.findChild<Editor *>(QStringLiteral("previewEditor"));
        scope->setCurrentIndex(2);
        auto folderButton = window.findChild<QPushButton *>(QStringLiteral("openFolder"));
        QVERIFY(folderButton && folderButton->isVisible() && !folderButton->isEnabled());
        QCOMPARE(mode->currentData().toString(), QStringLiteral("glob"));
        QVERIFY(!window.findChild<QToolButton *>(QStringLiteral("replaceToggle"))->isVisible());
        QVERIFY(!window.findChild<QCheckBox *>(QStringLiteral("wholeWords"))->isEnabled());
        pattern->setText(QStringLiteral("*.cpp"));
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 4, 10000);
        for (int i = 0; i < results->topLevelItemCount(); ++i) QCOMPARE(results->topLevelItem(i)->childCount(), 0);
        auto tree = window.findChild<QTreeView *>(QStringLiteral("projectTree"));
        QVERIFY(tree);
        auto proxy = qobject_cast<QSortFilterProxyModel *>(tree->model());
        auto fileModel = qobject_cast<QFileSystemModel *>(proxy->sourceModel());
        QTRY_VERIFY(proxy->mapFromSource(fileModel->index(root + QStringLiteral("/src"))).isValid());
        tree->setCurrentIndex(proxy->mapFromSource(fileModel->index(root + QStringLiteral("/src"))));
        path->setText(QStringLiteral("*"));
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 1, 10000);
        QCOMPARE(results->topLevelItem(0)->text(0), QStringLiteral("src/core/sample.cpp"));
        tree->setCurrentIndex(proxy->mapFromSource(fileModel->index(root + QStringLiteral("/tests"))));
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 1, 10000);
        QTRY_COMPARE(results->topLevelItem(0)->text(0), QStringLiteral("tests/test_file.cpp"));
        window.findChild<QPushButton *>(QStringLiteral("resetSearchDirectory"))->click();
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 4, 10000);
        path->setText(QStringLiteral("src/*"));
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 1, 10000);
        results->setCurrentItem(results->topLevelItem(0));
        QCOMPARE(preview->path(), QFileInfo(root + QStringLiteral("/src/core/sample.cpp")).canonicalFilePath());
        QVERIFY(preview->bytes().contains("sample preview"));
        QVERIFY(folderButton->isEnabled());
        FolderUrlRecorder recorder;
        QDesktopServices::setUrlHandler(QStringLiteral("file"), &recorder, "capture");
        folderButton->click();
        QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
        QCOMPARE(QDir::cleanPath(recorder.opened.toLocalFile()), QDir::cleanPath(root + QStringLiteral("/src/core")));
        window.findChild<QPushButton *>(QStringLiteral("openMatchedFiles"))->click();
        QCOMPARE(tabs->count(), 2);
        QVERIFY(!qobject_cast<Editor *>(tabs->currentWidget())->send(SCI_GETREADONLY));
        path->clear();mode->setCurrentIndex(2);
        pattern->setText(QStringLiteral("^(sample|test).*\\.cpp$"));
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 2, 10000);
        for (int i = 0; i < results->topLevelItemCount(); ++i) results->topLevelItem(i)->setCheckState(0, Qt::Checked);
        auto captures = qEnvironmentVariable("SN_SCREENSHOT_DIR");
        if (!captures.isEmpty()) { QDir().mkpath(captures);window.grab().save(captures + QStringLiteral("/file-name-search.png")); }
        window.findChild<QPushButton *>(QStringLiteral("openMatchedFiles"))->click();
        QCOMPARE(tabs->count(), 3);
        pattern->setText(QStringLiteral("binary\\.cpp"));
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 1, 10000);
        results->setCurrentItem(results->topLevelItem(0));
        QVERIFY(preview->bytes().isEmpty());
        scope->setCurrentIndex(0);
        QVERIFY(folderButton->isVisible() && !folderButton->isEnabled());
        QVERIFY(window.findChild<QToolButton *>(QStringLiteral("replaceToggle"))->isVisible());
        QVERIFY(window.findChild<QCheckBox *>(QStringLiteral("wholeWords"))->isEnabled());
        QCOMPARE(mode->currentData().toString(), QStringLiteral("literal"));
    }
    void projectSearchPreviewReplaceAndExternalEditor() {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        qputenv("SN_DATA_DIR", d.filePath(QStringLiteral("profile")).toUtf8());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                           d.filePath(QStringLiteral("settings")));
        auto root = d.filePath(QStringLiteral("Progetto à 日本"));
        QDir().mkpath(root);
        auto a = root + QStringLiteral("/catalog.rs");
        auto b = root + QStringLiteral("/client.ts");
        QFile fa(a);
        QVERIFY(fa.open(QIODevice::WriteOnly));
        fa.write("// Catalog service\nuse std::collections::HashMap;\n\npub struct Catalog {\n    "
                 "alpha: HashMap<String, String>,\n}\n\nimpl Catalog {\n    pub fn new() -> Self "
                 "{\n        Self { alpha: HashMap::new() }\n    }\n\n    pub fn get(&self, key: "
                 "&str) -> Option<&String> {\n        self.alpha.get(key)\n    }\n}\n");
        fa.close();
        QFile fb(b);
        QVERIFY(fb.open(QIODevice::WriteOnly));
        fb.write("export const alpha = 1;\n");
        fb.close();
        QFile probe(root + QStringLiteral("/probe.c"));
        QVERIFY(probe.open(QIODevice::WriteOnly));probe.write("int ProbeName(void) { return 0; }\n");probe.close();
        Window w;
        w.show();
        bool discoveryShown = false, reviewShown = false;
        QTimer dialogs;
        dialogs.setInterval(20);
        connect(&dialogs, &QTimer::timeout, &w, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            if (dialog->windowTitle() == QStringLiteral("File da includere")) {
                discoveryShown = true;
                dialog->accept();
            } else if (dialog->objectName() == QStringLiteral("replacementReview")) {
                reviewShown = true;
                dialog->accept();
            }
        });
        dialogs.start();
        w.openProject(root);
        auto search = w.findChild<QLineEdit *>(QStringLiteral("searchPattern"));
        auto results = w.findChild<QTreeWidget *>(QStringLiteral("searchResults"));
        auto replace = w.findChild<QPushButton *>(QStringLiteral("replacePreview"));
        QVERIFY(search && results && replace);
        search->setText(QStringLiteral("alpha"));
        QTRY_VERIFY_WITH_TIMEOUT(discoveryShown, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 2, 15000);
        // Reopening cached file types must not scan newly added extensions.
        QFile added(root + QStringLiteral("/later.xyz"));
        QVERIFY(added.open(QIODevice::WriteOnly));
        added.write("plain text");
        added.close();
        dialogs.stop();
        bool cachedDialog = false;
        QTimer::singleShot(0, &w, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto types = dialog->findChild<QTreeWidget *>();
            QVERIFY(types);
            for (int i = 0; i < types->topLevelItemCount(); ++i)
                QVERIFY(types->topLevelItem(i)->text(0) != QStringLiteral("xyz"));
            cachedDialog = true;
            dialog->reject();
        });
        w.findChild<QPushButton *>(QStringLiteral("fileTypes"))->click();
        QVERIFY(cachedDialog);
        auto projectTree=w.findChild<QTreeView *>(QStringLiteral("projectTree"));
        auto proxy=qobject_cast<QSortFilterProxyModel *>(projectTree->model());
        auto model=qobject_cast<QFileSystemModel *>(proxy->sourceModel());
        const auto folder=root+QStringLiteral("/nested folder");QDir().mkpath(folder);
        QTRY_VERIFY(proxy->mapFromSource(model->index(folder)).isValid());
        auto searchScope = w.findChild<QComboBox *>(QStringLiteral("searchScope"));
        search->setText(QStringLiteral("ProbeName"));
        searchScope->setCurrentIndex(1);
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 1, 10000);
        projectTree->setCurrentIndex(proxy->mapFromSource(model->index(folder)));
        QTRY_VERIFY(w.findChild<QLabel *>(QStringLiteral("searchDirectoryLabel"))->text().contains(QStringLiteral("nested folder")));
        QTest::qWait(400);
        QTRY_COMPARE(results->topLevelItemCount(), 0);
        searchScope->setCurrentIndex(0);
        search->setText(QStringLiteral("alpha"));
        QTest::qWait(400);
        QTRY_COMPARE(results->topLevelItemCount(), 0);
        w.findChild<QAction *>(QStringLiteral("crossReferences"))->trigger();
        auto tools = w.findChild<QTabWidget *>(QStringLiteral("toolTabs"));
        auto project = w.findChild<QTabWidget *>(QStringLiteral("projectTabs"));
        QCOMPARE(tools->currentIndex(),1);
        auto filter = w.findChild<QLineEdit *>(QStringLiteral("xrefPathFilter"));
        QCOMPARE(filter->text(),QStringLiteral("nested folder/*"));
        filter->setText(QStringLiteral("*"));
        auto subject = w.findChild<QLineEdit *>(QStringLiteral("xrefSubject"));
        auto list = w.findChild<QTreeWidget *>(QStringLiteral("xrefResults"));
        subject->setText(QStringLiteral("alpha"));
        w.findChild<QPushButton *>(QStringLiteral("xrefSearch"))->click();
        QTRY_COMPARE_WITH_TIMEOUT(w.findChild<QLabel *>(QStringLiteral("xrefStatus"))->text(), QStringLiteral("0 riferimenti"), 4000);
        QCOMPARE(list->topLevelItemCount(),0);
        projectTree->setCurrentIndex(proxy->mapFromSource(model->index(a)));
        QCOMPARE(filter->text(),QStringLiteral("*"));
        w.findChild<QPushButton *>(QStringLiteral("xrefSearch"))->click();
        QTRY_VERIFY_WITH_TIMEOUT(list->topLevelItemCount()>0,8000);
        const auto captures = qEnvironmentVariable("SN_SCREENSHOT_DIR");
        if(!captures.isEmpty()) w.grab().save(captures+QStringLiteral("/cross-references.png"));
        w.findChild<QPushButton *>(QStringLiteral("goToSymbol"))->click();
        QCOMPARE(project->currentIndex(),1);
        auto symbolList = w.findChild<QTreeWidget *>(QStringLiteral("symbolList"));
        auto symbolFilter = w.findChild<QLineEdit *>(QStringLiteral("symbolFilter"));
        symbolFilter->setText(QStringLiteral("ProbeName"));
        QTRY_VERIFY_WITH_TIMEOUT(symbolList->topLevelItemCount()>0,8000);
        QVERIFY(symbolList->topLevelItem(0)->text(0).contains(QStringLiteral("ProbeName")));
        project->setCurrentIndex(0);
        w.findChild<QPushButton *>(QStringLiteral("findCode"))->click();
        QCOMPARE(tools->currentIndex(),0);
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 2, 10000);
        bool printShown=false;
        QTimer printWatcher;printWatcher.setInterval(20);
        connect(&printWatcher,&QTimer::timeout,&w,[&]{
            auto dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if(dialog && dialog->objectName()==QStringLiteral("printMatchesDialog")) {
                QVERIFY(dialog->findChild<QPushButton *>(QStringLiteral("choosePrinter")));
                QVERIFY(dialog->findChild<QPushButton *>(QStringLiteral("exportMatchesPdf")));
                QVERIFY(dialog->findChild<QTextBrowser *>()->toPlainText().contains(QStringLiteral("catalog.rs")));
                printShown=true;dialog->reject();
            }
        });
        printWatcher.start();w.findChild<QAction *>(QStringLiteral("printMatches"))->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(printShown,15000);printWatcher.stop();
        QVERIFY(fa.open(QIODevice::ReadOnly));QVERIFY(fa.readAll().contains("self.alpha"));fa.close();
        dialogs.start();
        auto splitter = w.findChild<QSplitter *>(QStringLiteral("workspaceSplitter"));
        auto expand = w.findChild<QPushButton *>(QStringLiteral("expandEditor"));
        QVERIFY(splitter && expand);
        auto vertical = w.findChild<QSplitter *>(QStringLiteral("editorResultsSplitter"));
        QCOMPARE(splitter->orientation(), Qt::Horizontal);
        QCOMPARE(vertical->orientation(), Qt::Vertical);
        QCOMPARE(splitter->count(),2);
        QCOMPARE(vertical->count(),2);
        const auto oldSize = vertical->widget(0)->size();
        expand->click();
        QTest::qWait(50);
        QVERIFY(project->isHidden() && tools->isHidden());
        QVERIFY(vertical->widget(0)->width() > oldSize.width());
        QVERIFY(vertical->widget(0)->height() > oldSize.height());
        expand->click();
        QTRY_VERIFY(project->isVisible() && tools->isVisible());
        QTRY_COMPARE(vertical->widget(0)->size(),oldSize);
        auto item = results->topLevelItem(0);
        QCOMPARE(item->checkState(0), Qt::Unchecked);
        item->setCheckState(0, Qt::Checked);
        results->setCurrentItem(item);
        auto preview = w.findChild<Editor *>(QStringLiteral("previewEditor"));
        QVERIFY(preview);
        QCOMPARE(preview->path(), QFileInfo(a).canonicalFilePath());
        QVERIFY(preview->send(SCI_GETREADONLY));
        QVERIFY(preview->bytes().contains("self.alpha"));
        auto imageDir = qEnvironmentVariable("SN_SCREENSHOT_DIR");
        if (!imageDir.isEmpty()) {
            QDir().mkpath(imageDir);
            for (int theme = 0; theme < Theme::presets().size(); ++theme) {
                w.setTheme(theme);
                auto combo = w.findChild<QComboBox *>(QStringLiteral("themes"));
                combo->showPopup();
                combo->view()->setCurrentIndex(combo->model()->index(theme, 0));
                QTest::qWait(80);
                QVERIFY(combo->view()->window()->grab().save(imageDir + QStringLiteral("/popup-%1.png").arg(theme)));
                combo->hidePopup();
                QTest::qWait(60);
                QVERIFY(w.grab().save(imageDir + QStringLiteral("/layout-%1.png").arg(theme)));
            }
            w.setTheme(3);
        }
        auto output = d.filePath(QStringLiteral("external.json"));
        QSettings settings;
        settings.setValue(QStringLiteral("external/exe"),
                          QCoreApplication::applicationDirPath() +
                              QStringLiteral("/external-recorder.exe"));
        settings.setValue(QStringLiteral("external/args"),
                          output + QStringLiteral("\n{file}\n{line}"));
        w.findChild<QPushButton *>(QStringLiteral("externalEditor"))->click();
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(output), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(([&] {QFile pending(output);if(!pending.open(QIODevice::ReadOnly))return false;return QJsonDocument::fromJson(pending.readAll()).array().size()==2;})(),10000);
        QFile captured(output);
        QVERIFY(captured.open(QIODevice::ReadOnly));
        auto args = QJsonDocument::fromJson(captured.readAll()).array();
        QCOMPARE(args.size(),2);
        QCOMPARE(args[0].toString(), QFileInfo(a).canonicalFilePath());
        QCOMPARE(args[1].toString(), QStringLiteral("5"));
        captured.close();
        w.findChild<QLineEdit *>(QStringLiteral("replacement"))->setText(QStringLiteral("entries"));
        QVERIFY(replace->isEnabled());
        replace->click();
        QTRY_VERIFY_WITH_TIMEOUT(reviewShown, 10000);
        auto changed = [&] {
            QFile f(a);
            if (!f.open(QIODevice::ReadOnly))
                return false;
            return f.readAll().contains("self.entries");
        };
        QTRY_VERIFY_WITH_TIMEOUT(changed(), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(results->topLevelItemCount(), 1, 10000);
        QVERIFY(fb.open(QIODevice::ReadOnly));
        QCOMPARE(fb.readAll(), QByteArray("export const alpha = 1;\n"));
        fb.close();
        dialogs.stop();
        w.close();
        qunsetenv("SN_DATA_DIR");
    }
    void ardesiaWorkspaceAndThemeSwitching() {
        QTemporaryDir d;
        qputenv("SN_DATA_DIR", d.filePath(QStringLiteral("profile")).toUtf8());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,d.filePath(QStringLiteral("settings")));
        const QString root=d.filePath(QStringLiteral("Atlas"));
        QDir dir(root);
        for (const auto &folder:{"include","src/app","src/core","src/services","src/ui","src/utils","tests","resources"})
            QVERIFY(dir.mkpath(QString::fromLatin1(folder)));
        auto write=[&](const QString &name,const QByteArray &text) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            QCOMPARE(f.write(text),text.size());
        };
        write(QStringLiteral("CMakeLists.txt"),"project(Atlas)\n");
        write(QStringLiteral("README.md"),"# Atlas\n");
        write(QStringLiteral("src/services/UserService.cpp"),R"(#include "UserService.h"
#include <stdexcept>
#include <utility>

namespace atlas::services {

UserService::UserService(UserRepository* repo)
    : m_repo(repo)
{
    if (!m_repo) {
        throw std::invalid_argument("Repository non disponibile");
    }
}

std::optional<User> UserService::loadUser(int id)
{
    // Il repository verifica i dati prima di creare il profilo.
    if (id <= 0) return std::nullopt;
    return m_repo->findById(id);
}

bool UserService::exists(int id) const
{
    return m_repo->contains(id);
}

} // namespace atlas::services
)");
        write(QStringLiteral("src/services/UserService.h"),"#pragma once\nclass UserService {\npublic:\n    std::optional<User> loadUser(int id);\n};\n");
        write(QStringLiteral("src/services/AuthService.cpp"),"void login(int id) {\n    auto user = service.loadUser(id);\n    if (!user) return;\n}\n");
        write(QStringLiteral("src/services/OrderService.cpp"),"void order(int userId) {\n    auto customer = users.loadUser(userId);\n}\n");
        write(QStringLiteral("src/services/ProfileService.cpp"),"void profile(int id) {\n    auto profile = service.loadUser(id);\n}\n");
        for (const auto &file:{"DataService.h","DataService.cpp","UserRepository.h","UserRepository.cpp","AuthService.h","OrderService.h"})
            write(QStringLiteral("src/services/")+QString::fromLatin1(file),"// Atlas\n");
        Window w;
        w.resize(1540,960);
        w.show();
        QTimer dialogs;
        connect(&dialogs,&QTimer::timeout,&w,[]{
            if (auto dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                dialog && dialog->findChild<QTreeWidget *>(QStringLiteral("fileTypeList"))) dialog->accept();
        });
        dialogs.start(20);
        w.openProject(root);
        auto pattern=w.findChild<QLineEdit *>(QStringLiteral("searchPattern"));
        auto hits=w.findChild<QTreeWidget *>(QStringLiteral("searchResults"));
        pattern->setText(QStringLiteral("loadUser"));
        QTRY_COMPARE_WITH_TIMEOUT(hits->topLevelItemCount(),5,15000);
        dialogs.stop();
        auto tree=w.findChild<QTreeView *>(QStringLiteral("projectTree"));
        auto proxy=qobject_cast<QSortFilterProxyModel *>(tree->model());
        auto fs=qobject_cast<QFileSystemModel *>(proxy->sourceModel());
        for(const auto &folder : {QStringLiteral("src"),QStringLiteral("src/services")}) {
            QTRY_VERIFY(proxy->mapFromSource(fs->index(dir.filePath(folder))).isValid());
            tree->expand(proxy->mapFromSource(fs->index(dir.filePath(folder))));
        }
        tree->setCurrentIndex(proxy->mapFromSource(fs->index(dir.filePath(QStringLiteral("src/services")))));
        QTRY_COMPARE_WITH_TIMEOUT(hits->topLevelItemCount(),5,10000);
        auto selectAll=w.findChild<QCheckBox *>(QStringLiteral("selectAllMatches"));
        selectAll->click();
        for(int i=0;i<5;++i) QCOMPARE(hits->topLevelItem(i)->checkState(0),Qt::Checked);
        hits->topLevelItem(0)->setCheckState(0,Qt::Unchecked);
        QVERIFY(!selectAll->isChecked());
        selectAll->click();
        QVERIFY(selectAll->isChecked());
        w.openFile(dir.filePath(QStringLiteral("src/services/UserService.h")));
        w.openFile(dir.filePath(QStringLiteral("src/services/AuthService.cpp")));
        auto preview=w.findChild<Editor *>(QStringLiteral("previewEditor"));
        for(int i=0;i<5;++i)
            if(hits->topLevelItem(i)->text(0).contains(QStringLiteral("UserService.cpp")))
                hits->setCurrentItem(hits->topLevelItem(i)->child(0));
        QVERIFY(preview->path().endsWith(QStringLiteral("UserService.cpp")));
        QCOMPARE(preview->send(SCI_LINEFROMPOSITION,preview->send(SCI_GETCURRENTPOS)),14);
        const auto revision=preview->revision();
        const auto before=preview->bytes();
        const auto out=qEnvironmentVariable("SN_SCREENSHOT_DIR");
        auto tabs=w.findChild<QTabWidget *>(QStringLiteral("editorTabs"));
        auto tools=w.findChild<QTabWidget *>(QStringLiteral("toolTabs"));
        auto project=w.findChild<QTabWidget *>(QStringLiteral("projectTabs"));
        const auto layout=tabs->geometry();
        const QStringList files{QStringLiteral("Ardesia"),QStringLiteral("Lino"),QStringLiteral("Salvia"),QStringLiteral("Grafite-calda")};
        tree->setFocus();
        for (int i=0;i<4;++i) {
            w.setTheme(i);
            QTest::qWait(70);
            QCOMPARE(tabs->geometry(),layout);
            QCOMPARE(tabs->count(),3);
            QCOMPARE(preview->bytes(),before);
            QCOMPARE(preview->revision(),revision);
            QCOMPARE(hits->topLevelItemCount(),5);
            QCOMPARE(hits->topLevelItem(1)->checkState(0),Qt::Checked);
            if(!out.isEmpty()) {
                QDir().mkpath(out);
                QVERIFY(w.grab().save(out+QStringLiteral("/")+files[i]+QStringLiteral(".png")));
            }
        }
        auto dayNight = w.findChild<QAction *>(QStringLiteral("toggleDayNight"));
        auto combo = w.findChild<QComboBox *>(QStringLiteral("themes"));
        dayNight->trigger();
        QCOMPARE(combo->currentIndex(),2);
        dayNight->trigger();
        QCOMPARE(combo->currentIndex(),3);
        w.findChild<QPushButton *>(QStringLiteral("expandPanel2"))->click();
        QVERIFY(tabs->isHidden() && project->isHidden());
        hits->setCurrentItem(hits->currentItem()->parent());
        QVERIFY(tabs->isVisible() && project->isVisible() && tools->isVisible());
        QCOMPARE(preview->revision(),revision);
        // Same byte length, different contents. Cached preview must not mask external edits.
        write(QStringLiteral("src/services/UserService.cpp"),QByteArray(before).replace("findById","findUser"));
        hits->setCurrentItem(hits->currentItem()->child(0));
        QVERIFY(preview->revision()>revision);
        QVERIFY(preview->bytes().contains("findUser"));
        w.findChild<QPushButton *>(QStringLiteral("rebuildIndex"))->click();
        QVERIFY(tabs->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(!w.findChild<QProgressBar *>()->isVisible(),15000);
        QTRY_VERIFY_WITH_TIMEOUT(!selectAll->isChecked(),10000);
        QTRY_COMPARE_WITH_TIMEOUT(hits->topLevelItemCount(),5,10000);
        qunsetenv("SN_DATA_DIR");
    }
    void queryCancellationAndInvalidResponse() {
        Query query;
        const auto engine=QCoreApplication::applicationDirPath()+QStringLiteral("/sn-index.exe");
        int stale=0, completed=0;
        QString message;
        auto staleResult = [&](const QJsonObject &, const QString &) { ++stale; };
        auto capture = [&](const QJsonObject &, const QString &error) { ++completed; message=error; };
        for(int i=0;i<6;++i) query.start(engine,{QStringLiteral("--help")},staleResult);
        query.cancel();
        query.start(engine,{QStringLiteral("--help")},capture);
        QTRY_COMPARE_WITH_TIMEOUT(completed,1,5000);
        QVERIFY(!message.isEmpty());
        QVERIFY(!query.busy());
        QCOMPARE(stale,0);
        query.start(engine+QStringLiteral(".missing"),{},capture);
        QTRY_COMPARE_WITH_TIMEOUT(completed,2,5000);
        QVERIFY(!message.isEmpty());
        QVERIFY(!query.busy());
        QCOMPARE(stale,0);
        query.start(engine,{QStringLiteral("--help")},staleResult);
    }

    void rejectedReloadKeepsFileIdentityAndEncoding() {
        QTemporaryDir d;
        const auto source = d.filePath(QStringLiteral("real.cpp"));
        QFile good(source), invalid(d.filePath(QStringLiteral("bad.dat")));
        QVERIFY(good.open(QIODevice::WriteOnly));
        good.write("\xef\xbb\xbfint value;\r\n");
        good.close();
        QVERIFY(invalid.open(QIODevice::WriteOnly));
        invalid.write(QByteArray("bad\0content",11));
        invalid.close();
        Editor editor;
        QString error;
        QVERIFY(editor.load(source,error));
        editor.sends(SCI_APPENDTEXT,4,"// x");
        const auto before=editor.bytes();
        QVERIFY(!editor.load(invalid.fileName(),error));
        QCOMPARE(editor.path(),QFileInfo(source).canonicalFilePath());
        QCOMPARE(editor.bytes(),before);
        QVERIFY(editor.dirty());
        QVERIFY(editor.save(error));
        QVERIFY(good.open(QIODevice::ReadOnly));
        QCOMPARE(good.readAll(),QByteArray("\xef\xbb\xbf")+before);
        QVERIFY(invalid.open(QIODevice::ReadOnly));
        QCOMPARE(invalid.readAll(),QByteArray("bad\0content",11));
        editor.goTo(-200,-1);
        QCOMPARE(editor.send(SCI_GETCURRENTPOS),0);
        editor.goTo(9999,10000);
        QCOMPARE(editor.send(SCI_GETCURRENTPOS),editor.send(SCI_GETLENGTH));
    }

    void themeContrast() {
        QCOMPARE(Theme::presets().size(),4);
        const QStringList names{QStringLiteral("Ardesia"),QStringLiteral("Lino"),QStringLiteral("Salvia"),QStringLiteral("Grafite calda")};
        Window w;
        for (int i=0;i<names.size();++i) {
            w.setTheme(i);
            QCOMPARE(Theme::presets()[i].name,names[i]);
            const auto pal=qApp->palette();
            QVERIFY(Theme::contrast(pal.highlight().color(),pal.highlightedText().color())>=4.5);
        }
        for (const auto &t : Theme::presets()) {
            QVERIFY2(t.validate().isEmpty(),
                     qPrintable(t.name + QStringLiteral(": ") + t.validate()));
            QCOMPARE(Theme::fromJson(t.json()).json(), t.json());
        }
    }
    void savePreservesCrLfAndDetectsConflict() {
        QTemporaryDir d;
        auto p = d.filePath(QStringLiteral("sample.cpp"));
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QByteArray original("\xef\xbb\xbfint value;\r\n");
        f.write(original);
        f.close();
        Editor e;
        QString error;
        QVERIFY(e.load(p, error));
        e.sends(SCI_APPENDTEXT, 4, "//x\n");
        QVERIFY(e.dirty());
        QVERIFY(e.save(error));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), original + QByteArray("//x\n"));
        f.close();
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("external");
        f.close();
        e.sends(SCI_APPENDTEXT, 1, "x");
        QVERIFY(!e.save(error));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("external"));
    }
    void legacyEncodingRoundtrip() {
        QTemporaryDir d;
        auto p = d.filePath(QStringLiteral("old.c"));
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("//\xff");
        f.close();
        Editor e;
        QString error;
        QVERIFY(e.load(p, error));
        QVERIFY(!e.send(SCI_GETREADONLY));
        QVERIFY(e.save(error));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("//\xff"));
    }
    void recoverDraftAfterReopening() {
        QTemporaryDir d;
        qputenv("SN_DATA_DIR", d.path().toUtf8());
        auto path = d.filePath(QStringLiteral("draft.c"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("int value;\n");
        f.close();
        Editor original;
        QString error;
        QVERIFY(original.load(path, error));
        original.sends(SCI_APPENDTEXT, 8, "// draft");
        original.saveDraft();
        QVERIFY(original.hasDraft());
        Editor recovered;
        QVERIFY(recovered.load(path, error));
        QVERIFY(recovered.restoreDraft(error));
        QCOMPARE(recovered.bytes(), QByteArray("int value;\n// draft"));
        QVERIFY(recovered.dirty());
        QVERIFY(recovered.save(error));
        QVERIFY(!recovered.hasDraft());
        qunsetenv("SN_DATA_DIR");
    }
    void draftDoesNotOverwriteExternalChanges() {
        QTemporaryDir d;
        qputenv("SN_DATA_DIR", d.path().toUtf8());
        auto p = d.filePath(QStringLiteral("file.rs"));
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("original");
        f.close();
        Editor a;
        QString error;
        QVERIFY(a.load(p, error));
        a.sends(SCI_APPENDTEXT, 5, "draft");
        a.saveDraft();
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("external");
        f.close();
        Editor b;
        QVERIFY(b.load(p, error));
        QVERIFY(!b.restoreDraft(error));
        QCOMPARE(b.bytes(), QByteArray("external"));
        QVERIFY(b.hasDraft());
        qunsetenv("SN_DATA_DIR");
    }
};
QTEST_MAIN(UiTest)
#include "ui_test.moc"
