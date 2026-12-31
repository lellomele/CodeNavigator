#include "window.h"
#include "localization.h"
#include "storage.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <memory>

static QString readError(const QByteArray &bytes) {
    return QJsonDocument::fromJson(bytes.trimmed())
        .object()
        .value(QStringLiteral("message"))
        .toString(QString::fromUtf8(bytes));
}
Window::Window(const QString &project, QWidget *parent) : QMainWindow(parent) {
    setWindowTitle(
        QStringLiteral("Code Navigator %1").arg(QString::fromLatin1(SOURCE_NAVIGATOR_VERSION)));
    resize(1460, 900);
    setMinimumSize(1080, 680);
    auto credit = new QPushButton(QStringLiteral("© 2026 Prof. ing. Raffaele Mele"));
    credit->setObjectName(QStringLiteral("authorCredit"));
    credit->setFlat(true);
    credit->setCursor(Qt::PointingHandCursor);
    credit->setToolTip(QStringLiteral("https://infotechlab.altervista.org/"));
    credit->setAccessibleName(
        ui(QStringLiteral("© 2026 Prof. ing. Raffaele Mele — apri il sito InfoTechLab")));
    QFont creditFont = menuBar()->font();
    creditFont.setUnderline(true);
    credit->setFont(creditFont);
    QPixmap flag(84, 56);
    flag.setDevicePixelRatio(2);
    flag.fill(Qt::transparent);
    {
        QPainter painter(&flag);
        painter.fillRect(QRectF(1, 1, 40.0 / 3, 26), QColor(QStringLiteral("#009246")));
        painter.fillRect(QRectF(1 + 40.0 / 3, 1, 40.0 / 3, 26), Qt::white);
        painter.fillRect(QRectF(1 + 80.0 / 3, 1, 40.0 / 3, 26), QColor(QStringLiteral("#CE2B37")));
        painter.setPen(QColor(QStringLiteral("#B8BEC6")));
        painter.drawRect(QRectF(0.5, 0.5, 41, 27));
    }
    credit->setIcon(QIcon(flag));
    credit->setIconSize(QSize(27, 18));
    menuBar()->setCornerWidget(credit, Qt::TopRightCorner);
    connect(credit, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://infotechlab.altervista.org/")));
    });
    engine = QCoreApplication::applicationDirPath() + QStringLiteral("/sn-index.exe");
    parsers = QCoreApplication::applicationDirPath() + QStringLiteral("/parsers");
    if (!QFileInfo::exists(parsers))
        parsers = QDir(QCoreApplication::applicationDirPath())
                      .absoluteFilePath(QStringLiteral("../third_party/parsers"));
    setupWorkspace();
    auto settings = menuBar()->addMenu(ui(QStringLiteral("Preferenze")));
    auto excludedAction = settings->addAction(ui(QStringLiteral("Estensioni escluse…")));
    excludedAction->setObjectName(QStringLiteral("excludedExtensionsAction"));
    connect(excludedAction, &QAction::triggered, this, &Window::manageExcludedExtensions);
    connect(settings->addAction(ui(QStringLiteral("Editor esterno…"))), &QAction::triggered, this,
            &Window::configureExternal);
    connect(settings->addAction(ui(QStringLiteral("Personalizza colori…"))), &QAction::triggered,
            this, &Window::customizeTheme);
    connect(settings->addAction(ui(QStringLiteral("Esporta tema…"))), &QAction::triggered, this,
            &Window::exportTheme);
    connect(settings->addAction(ui(QStringLiteral("Importa tema…"))), &QAction::triggered, this,
            &Window::importTheme);
    auto night = settings->addAction(ui(QStringLiteral("Giorno / notte")));
    night->setObjectName(QStringLiteral("toggleDayNight"));
    night->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+L")));
    connect(night, &QAction::triggered, this, [this] {
        const bool dark = theme.background.lightness() < 128;
        setTheme(QSettings()
                     .value(dark ? QStringLiteral("dayTheme") : QStringLiteral("nightTheme"),
                            dark ? 1 : 0)
                     .toInt());
    });
    auto tools = menuBar()->addMenu(ui(QStringLiteral("Strumenti")));
    connect(tools->addAction(ui(QStringLiteral("Ripristina sostituzione…"))), &QAction::triggered,
            this, &Window::recoverReplacement);
    connect(tools->addAction(ui(QStringLiteral("Ricarica file dal disco"))), &QAction::triggered,
            this, [this] {
                auto e = qobject_cast<Editor *>(tabs->currentWidget());
                if (!e || e->path().isEmpty())
                    return;
                if (e->dirty() && QMessageBox::question(
                                      this, ui(QStringLiteral("Ricarica")),
                                      ui(QStringLiteral("Scartare le modifiche non salvate?"))) !=
                                      QMessageBox::Yes)
                    return;
                QString error;
                if (e->load(e->path(), error)) {
                    e->applyTheme(theme);
                    if (e == preview) {
                        e->send(SCI_SETREADONLY, 1);
                        highlightPreview();
                    }
                    updateEditorStatus();
                } else
                    QMessageBox::warning(this, ui(QStringLiteral("Ricarica")), error);
            });
    connect(tools->addAction(ui(QStringLiteral("Diagnostica"))), &QAction::triggered, this, [this] {
        showPanel(Tools);
        toolTabs->setCurrentIndex(2);
    });
    connect(tools->addAction(ui(QStringLiteral("Apri cartella dei log"))), &QAction::triggered,
            this, [] {
                QDesktopServices::openUrl(
                    QUrl::fromLocalFile(storageRoot() + QStringLiteral("/logs")));
            });
    connect(tools->addAction(ui(QStringLiteral("Apri log del progetto"))), &QAction::triggered,
            this, [this] {
                if (!db.isEmpty())
                    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(db).absolutePath() +
                                                                  QStringLiteral("/logs")));
            });
    auto cross = tools->addAction(ui(QStringLiteral("Riferimenti incrociati…")));
    cross->setObjectName(QStringLiteral("crossReferences"));
    cross->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+R")));
    connect(cross, &QAction::triggered, this, [this] { showCrossReferences(); });
    auto reopen = settings->addAction(ui(QStringLiteral("Riapri ultimo progetto all’avvio")));
    reopen->setObjectName(QStringLiteral("reopenLastProject"));
    reopen->setCheckable(true);
    reopen->setChecked(QSettings().value(QStringLiteral("session/reopen"), true).toBool());
    connect(reopen, &QAction::toggled, this,
            [](bool value) { QSettings().setValue(QStringLiteral("session/reopen"), value); });
    auto languages = settings->addMenu(ui(QStringLiteral("Lingua")));
    auto group = new QActionGroup(this);
    const QStringList codes = {QStringLiteral("it"), QStringLiteral("en"), QStringLiteral("fr"),
                               QStringLiteral("de")};
    const QStringList names = {QStringLiteral("Italiano"), QStringLiteral("English"),
                               QStringLiteral("Français"), QStringLiteral("Deutsch")};
    for (int i = 0; i < codes.size(); ++i) {
        auto action = languages->addAction(names[i]);
        action->setCheckable(true);
        action->setChecked(
            QSettings().value(QStringLiteral("language"), QStringLiteral("it")).toString() ==
            codes[i]);
        group->addAction(action);
        connect(action, &QAction::triggered, this, [this, code = codes[i]] {
            QSettings().setValue(QStringLiteral("language"), code);
            QMessageBox::information(
                this, ui(QStringLiteral("Lingua")),
                ui(QStringLiteral("La lingua selezionata sarà applicata al prossimo avvio.")));
        });
    }
    auto help = menuBar()->addMenu(ui(QStringLiteral("Guida")));
    connect(
        help->addAction(ui(QStringLiteral("Sintassi di ricerca"))), &QAction::triggered, this,
        [this] {
            QMessageBox::information(
                this, ui(QStringLiteral("Ricerca e sostituzione")),
                ui(QStringLiteral(
                    "Testo: sequenza letterale.\nWildcard: * indica zero o più caratteri, ? un "
                    "carattere, nella singola riga.\nRegex: gruppi e alternative; niente "
                    "lookaround o backreference nel pattern. Ricerca per riga.\nPercorso: wildcard "
                    "sull'intero percorso relativo, / separa le cartelle.\nSostituzione regex: $1, "
                    "${nome}; $$ inserisce $.\nLe checkbox selezionano i file: verranno sostituite "
                    "tutte le loro corrispondenze.\nCodifiche: UTF-8, UTF-16 con BOM e "
                    "Windows-1252; massimo 32 MiB.")));
        });
    connect(help->addAction(ui(QStringLiteral("Informazioni su…"))), &QAction::triggered, this,
            [this] {
                QMessageBox::about(
                    this, ui(QStringLiteral("Informazioni su Code Navigator")),
                    ui(QStringLiteral(
                           "Code Navigator %1<br>© 2026 Prof. ing. Raffaele Mele<br><a "
                           "href='https://infotechlab.altervista.org/'>InfoTechLab</a><br>Ispirato "
                           "a Source-Navigator 4.5.<br>Qt 6 · Rust · SQLite · Scintilla / "
                           "Lexilla<br>Parser inclusi nella distribuzione.<br>Licenze: cartella "
                           "licenses della distribuzione."))
                        .arg(QCoreApplication::applicationVersion()));
            });
    state = new QLabel(ui(QStringLiteral("Scegli una directory radice per iniziare")));
    progress = new QProgressBar;
    progress->setMaximumWidth(180);
    progress->hide();
    state->setTextFormat(Qt::PlainText);
    state->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    statusBar()->addWidget(state, 4);
    statusBar()->addWidget(resultLabel, 4);
    statusBar()->addWidget(previewLabel, 3);
    statusBar()->addPermanentWidget(progress);
    editorStatus = new QLabel;
    statusBar()->addPermanentWidget(editorStatus);
    connect(tabs, &QTabWidget::currentChanged, this, &Window::updateEditorStatus);
    auto shortcut = [this](const QString &key, std::function<void()> callback) {
        auto s = new QShortcut(QKeySequence(key), this);
        connect(s, &QShortcut::activated, this, callback);
    };
    shortcut(QStringLiteral("Ctrl+Shift+F"), [this] { focusSearch(); });
    shortcut(QStringLiteral("F5"), [this] { indexProject(); });
    shortcut(QStringLiteral("Ctrl+F"), [this] {
        auto e = qobject_cast<Editor *>(tabs->currentWidget());
        if (!e)
            return;
        bool ok;
        auto q = QInputDialog::getText(this, ui(QStringLiteral("Trova nel file")),
                                       ui(QStringLiteral("Testo")), QLineEdit::Normal, {}, &ok);
        if (ok && !q.isEmpty()) {
            e->send(SCI_SEARCHANCHOR);
            auto b = q.toUtf8();
            if (e->sends(SCI_SEARCHNEXT, 0, b.constData()) < 0) {
                e->send(SCI_GOTOPOS, 0);
                e->send(SCI_SEARCHANCHOR);
                e->sends(SCI_SEARCHNEXT, 0, b.constData());
            }
            e->send(SCI_SCROLLCARET);
        }
    });
    draftTimer.setInterval(10000);
    connect(&draftTimer, &QTimer::timeout, this, [this] {
        for (int i = 1; i < tabs->count(); ++i)
            qobject_cast<Editor *>(tabs->widget(i))->saveDraft();
    });
    draftTimer.start();
    QSettings prefs;
    const bool legacy = !prefs.contains(QStringLiteral("theme-v3"));
    const auto custom =
        QJsonDocument::fromJson(
            prefs.value(legacy ? QStringLiteral("theme-v2") : QStringLiteral("theme-v3"))
                .toByteArray())
            .object();
    if (!custom.isEmpty()) {
        auto t = Theme::fromJson(custom);
        if (legacy && QStringList{QStringLiteral("Giorno neutro"), QStringLiteral("Giorno caldo"),
                                  QStringLiteral("Notte grafite"), QStringLiteral("Notte blu"),
                                  QStringLiteral("Giorno lino"), QStringLiteral("Giorno salvia"),
                                  QStringLiteral("Giorno nebbia")}
                          .contains(t.name)) {
            if (t.name == QStringLiteral("Giorno lino"))
                theme = Theme::presets()[1];
            if (t.name == QStringLiteral("Giorno salvia"))
                theme = Theme::presets()[2];
        } else if (t.validate().isEmpty())
            theme = t;
    }
    for (auto combo : {themes, mode, searchScope})
        combo->setView(new QListView(combo));
    applyTheme(theme);
    if (!project.isEmpty())
        openProject(project);
}
void Window::record(const QString &s) {
    diagnostics->appendPlainText(s);
    qInfo().noquote() << s;
}
void Window::finishOperation(QProcess *p) {
    operation = nullptr;
    stopAction->setVisible(false);
    adaptToolbar();
    tabs->setEnabled(true);
    openMatchedFiles->setEnabled(true);
    progress->hide();
    replaceButton->setEnabled(searchScope->currentIndex() == 0 && results->topLevelItemCount() > 0);
    p->deleteLater();
}

void Window::run(const QStringList &args, std::function<void(const QJsonObject &)> done) {
    if (operation)
        return;
    auto p = new QProcess(this);
    operation = p;
    stopAction->setVisible(true);
    adaptToolbar();
    if (args.value(0) != QStringLiteral("index"))
        tabs->setEnabled(false);
    openMatchedFiles->setEnabled(false);
    replaceButton->setEnabled(false);
    progress->setRange(0, 0);
    progress->show();
    auto bytes = std::make_shared<QByteArray>();
    auto errors = std::make_shared<QByteArray>();
    connect(p, &QProcess::readyReadStandardOutput, this, [this, p, bytes] {
        *bytes += p->readAllStandardOutput();
        if (p->arguments().value(0) == QStringLiteral("index")) {
            // Keep only the newest complete event and any unfinished trailing line.
            const auto end = bytes->lastIndexOf('\n');
            if (end > 0) {
                const auto begin = bytes->lastIndexOf('\n', end - 1) + 1;
                bytes->remove(0, begin);
                const auto event = QJsonDocument::fromJson(bytes->left(end - begin)).object();
                if (event.value(QStringLiteral("event")) == QStringLiteral("progress")) {
                    progress->setRange(0, event.value(QStringLiteral("total")).toInt());
                    progress->setValue(event.value(QStringLiteral("done")).toInt());
                }
            }
        }
        if (bytes->size() > 64 * 1024 * 1024) {
            p->kill();
            record(ui(QStringLiteral("Risposta motore oltre il limite")));
        }
    });
    connect(p, &QProcess::readyReadStandardError, this, [p, errors] {
        *errors += p->readAllStandardError();
        if (errors->size() > 1024 * 1024)
            p->kill();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            record(p->errorString());
            state->setText(p->errorString());
            finishOperation(p);
        }
    });
    connect(
        p, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this, p, bytes, errors, done](int code, QProcess::ExitStatus status) {
            *bytes += p->readAllStandardOutput();
            *errors += p->readAllStandardError();
            finishOperation(p);
            if (p->property("userCanceled").toBool()) {
                record(QStringLiteral("operation_canceled"));
                state->setText(ui(QStringLiteral("Operazione annullata")));
                return;
            }
            if (code || status == QProcess::CrashExit) {
                record(QStringLiteral("engine_failed operation=%1 exit=%2 status=%3")
                           .arg(p->arguments().value(0))
                           .arg(code)
                           .arg(int(status)));
                auto message = readError(*errors);
                if (message.isEmpty())
                    message = ui(QStringLiteral(
                        "Motore interrotto. Indice precedente e copie di recupero conservati."));
                record(message);
                const auto summary =
                    uiLanguage() == QStringLiteral("it")
                        ? message
                        : ui(QStringLiteral(
                              "Operazione non completata. Consulta i dettagli diagnostici."));
                state->setText(summary);
                QMessageBox box(QMessageBox::Warning,
                                ui(QStringLiteral("Operazione non completata")), summary,
                                QMessageBox::Ok, this);
                box.setDetailedText(message);
                box.exec();
                return;
            }
            auto response = bytes->trimmed();
            const auto last =
                QJsonDocument::fromJson(response.mid(response.lastIndexOf('\n') + 1)).object();
            const auto event = last.value(QStringLiteral("event")).toString();
            const auto command = p->arguments().value(0);
            const bool valid =
                (command == QStringLiteral("index") &&
                 (event == QStringLiteral("completed") || event == QStringLiteral("canceled"))) ||
                (command == QStringLiteral("discover") && event == QStringLiteral("discovery")) ||
                (command == QStringLiteral("replace-plan") &&
                 (event == QStringLiteral("replacement_plan") ||
                  event == QStringLiteral("print_preview"))) ||
                ((command == QStringLiteral("replace-apply") ||
                  command == QStringLiteral("replace-undo")) &&
                 event == QStringLiteral("replacement_completed"));
            if (!valid) {
                state->setText(ui(QStringLiteral("Risposta del motore non valida")));
                record(state->text() + QStringLiteral(" · ") + command);
                return;
            }
            record(QStringLiteral("engine_completed %1")
                       .arg(last.value(QStringLiteral("event")).toString()));
            done(last);
        });
    record(QStringLiteral("engine_start %1").arg(args.value(0)));
    p->start(engine, args);
}
void Window::openProject(const QString &p) {
    const auto projectRoot = QFileInfo(p).canonicalFilePath();
    if (operation || projectRoot.isEmpty() || !QFileInfo(projectRoot).isDir())
        return;
    while (tabs->count() > 1)
        if (!closeTab(tabs->count() - 1))
            return;
    stopQueries();
    root = projectRoot;
    projectTabs->setCurrentIndex(0);
    toolTabs->setCurrentIndex(0);
    showPanel(Project);
    searchDirectory = root;
    searchDirectoryLabel->setToolTip(root);
    resetReferences();
    tree->show();
    searchDirectoryLabel->setText(ui(QStringLiteral("Intero progetto")));
    QSettings().setValue(QStringLiteral("session/lastProject"), root);
    auto id = QString::fromLatin1(
        QCryptographicHash::hash(root.toUtf8(), QCryptographicHash::Sha256).toHex());
    auto base = storageRoot() + QStringLiteral("/projects/") + id;
    QDir().mkpath(base);
    db = base + QStringLiteral("/index.sqlite");
    cancelFile = base + QStringLiteral("/cancel-%1").arg(QCoreApplication::applicationPid());
    tree->setCurrentIndex(QModelIndex());
    tree->setRootIndex(projectFileFilter->mapFromSource(fileModel->setRootPath(root)));
    projectLabel->setText(ui(QStringLiteral("Progetto")) + QStringLiteral(" · ") +
                          QFileInfo(root).fileName());
    projectLabel->setToolTip(root);
    setWindowTitle(
        QStringLiteral("Code Navigator %1 — %2")
            .arg(QString::fromLatin1(SOURCE_NAVIGATOR_VERSION), QFileInfo(root).fileName()));
    clearResults();
    selectedPath.clear();
    preview->clearPreview();
    updateEditorStatus();
    tabs->setTabText(0, ui(QStringLiteral("Anteprima")));
    tabs->setTabToolTip(0, {});
    previewLabel->clear();
    previewLabel->setToolTip({});
    QSettings settings(base + QStringLiteral("/project.ini"), QSettings::IniFormat);
    discoveryCache = {};
    QFile cachedDiscovery(base + QStringLiteral("/discovery.json"));
    if (cachedDiscovery.open(QIODevice::ReadOnly))
        discoveryCache = QJsonDocument::fromJson(cachedDiscovery.readAll()).object();
    extensions = settings.value(QStringLiteral("extensions")).toStringList();
    const auto previousExtensions = extensions;
    projectFileFilter->setExcluded(
        QSettings().value(QStringLiteral("files/excludedExtensions")).toStringList());
    const auto excludedList =
        QSettings().value(QStringLiteral("files/excludedExtensions")).toStringList();
    const QSet<QString> excluded(excludedList.cbegin(), excludedList.cend());
    for (const auto &ext : previousExtensions)
        if (excluded.contains(ext))
            extensions.removeAll(ext);
    if (extensions != previousExtensions)
        settings.setValue(QStringLiteral("extensions"), extensions);
    if (extensions.isEmpty())
        discover();
    else if (extensions != previousExtensions || !QFileInfo::exists(db))
        indexProject();
    else {
        state->setText(ui(QStringLiteral("Progetto aperto · F5 aggiorna l'indice")));
        search();
        refreshSymbols();
    }
    QDir changes(base + QStringLiteral("/changes"));
    for (const auto &folder : changes.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile f(changes.filePath(folder + QStringLiteral("/journal.json")));
        if (f.open(QIODevice::ReadOnly)) {
            auto s = QJsonDocument::fromJson(f.readAll())
                         .object()
                         .value(QStringLiteral("state"))
                         .toString();
            if (s == QStringLiteral("applying") || s == QStringLiteral("restoring"))
                state->setText(ui(QStringLiteral(
                    "Sostituzione interrotta: Strumenti → Ripristina sostituzione")));
        }
    }
}
void Window::discover(bool refresh) {
    if (root.isEmpty() || operation)
        return;
    if (!refresh && discoveryCache.contains(QStringLiteral("extensions"))) {
        chooseFileTypes(discoveryCache);
        return;
    }
    state->setText(ui(QStringLiteral("Analisi dei tipi di file…")));
    run({QStringLiteral("discover"), QStringLiteral("--root"), root}, [this](const QJsonObject &o) {
        discoveryCache = o;
        QSaveFile cache(QFileInfo(db).absolutePath() + QStringLiteral("/discovery.json"));
        const auto bytes = QJsonDocument(o).toJson();
        if (cache.open(QIODevice::WriteOnly) && cache.write(bytes) == bytes.size())
            cache.commit();
        chooseFileTypes(o);
    });
}
class FileTypeItem : public QTreeWidgetItem {
  public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override {
        const int column = treeWidget()->sortColumn();
        if (column == 1 || column == 2) {
            const auto left = data(column, Qt::UserRole).toLongLong();
            const auto right = other.data(column, Qt::UserRole).toLongLong();
            if (left != right)
                return left < right;
        } else if (column == 3 && checkState(3) != other.checkState(3)) {
            return checkState(3) < other.checkState(3);
        }
        return QString::localeAwareCompare(text(0), other.text(0)) < 0;
    }
};
void Window::manageExcludedExtensions() {
    QDialog dialog(this);
    dialog.setWindowTitle(ui(QStringLiteral("Estensioni escluse")));
    dialog.setObjectName(QStringLiteral("excludedExtensionsDialog"));
    dialog.resize(420, 420);
    auto layout = new QVBoxLayout(&dialog);
    auto info = new QLabel(ui(QStringLiteral("Le estensioni selezionate restano nascoste in tutti "
                                             "i progetti. Deseleziona quelle da ripristinare.")));
    info->setWordWrap(true);
    layout->addWidget(info);
    auto list = new QTreeWidget;
    list->setObjectName(QStringLiteral("excludedExtensionsList"));
    list->setHeaderLabels({ui(QStringLiteral("Estensione"))});
    layout->addWidget(list, 1);
    const auto excluded =
        QSettings().value(QStringLiteral("files/excludedExtensions")).toStringList();
    for (const auto &ext : excluded) {
        auto row = new QTreeWidgetItem(list, {ext});
        row->setCheckState(0, Qt::Checked);
    }
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setText(ui(QStringLiteral("Salva")));
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QStringList remaining;
    for (int i = 0; i < list->topLevelItemCount(); ++i)
        if (list->topLevelItem(i)->checkState(0) == Qt::Checked)
            remaining << list->topLevelItem(i)->text(0);
    QSettings().setValue(QStringLiteral("files/excludedExtensions"), remaining);
    projectFileFilter->setExcluded(remaining);
}
void Window::chooseFileTypes(const QJsonObject &o) {
    QDialog dialog(this);
    dialog.setWindowTitle(ui(QStringLiteral("File da includere")));
    dialog.resize(670, 570);
    auto layout = new QVBoxLayout(&dialog);
    auto info =
        new QLabel(ui(QStringLiteral("Seleziona le estensioni da indicizzare.\nI file testuali "
                                     "sono ricercabili anche senza parser di simboli.")));
    info->setWordWrap(true);
    layout->addWidget(info);
    auto list = new QTreeWidget;
    list->setObjectName(QStringLiteral("fileTypeList"));
    list->setHeaderLabels({ui(QStringLiteral("Estensione")), ui(QStringLiteral("File")),
                           QStringLiteral("KiB"), ui(QStringLiteral("Escludi sempre"))});
    list->header()->setSortIndicatorShown(true);
    layout->addWidget(list, 1);
    const auto excludedList =
        QSettings().value(QStringLiteral("files/excludedExtensions")).toStringList();
    const QSet<QString> excluded(excludedList.cbegin(), excludedList.cend());
    for (const auto &value : o.value(QStringLiteral("extensions")).toArray()) {
        const auto entry = value.toObject();
        const auto ext = entry.value(QStringLiteral("extension")).toString();
        if (excluded.contains(ext))
            continue;
        const auto count = entry.value(QStringLiteral("files")).toInt();
        const auto bytes = qint64(entry.value(QStringLiteral("bytes")).toDouble());
        auto row = new FileTypeItem(list, {ext, QString::number(count),
                                           QString::number(bytes / 1024.0, 'f', 0), QString()});
        row->setData(0, Qt::UserRole, ext);
        row->setData(1, Qt::UserRole, count);
        row->setData(2, Qt::UserRole, bytes);
        row->setCheckState(0,
                           (extensions.isEmpty() ? entry.value(QStringLiteral("selected")).toBool()
                                                 : extensions.contains(ext))
                               ? Qt::Checked
                               : Qt::Unchecked);
        row->setCheckState(3, Qt::Unchecked);
    }
    list->setSortingEnabled(true);
    list->sortByColumn(0, Qt::AscendingOrder);
    connect(list, &QTreeWidget::itemChanged, &dialog, [list](QTreeWidgetItem *item, int column) {
        if (column == 3 && item->checkState(3) == Qt::Checked)
            item->setCheckState(0, Qt::Unchecked);
        else if (column == 0 && item->checkState(0) == Qt::Checked)
            item->setCheckState(3, Qt::Unchecked);
    });
    auto summary = new QLabel(
        ui(QStringLiteral(
               "%1 file esclusi (binari, codifica, dimensione o accesso). %2 errori di scansione."))
            .arg(o.value(QStringLiteral("skipped")).toInt())
            .arg(o.value(QStringLiteral("errors")).toArray().size()));
    summary->setWordWrap(true);
    layout->addWidget(summary);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(ui(QStringLiteral("Applica selezione")));
    auto refresh =
        buttons->addButton(ui(QStringLiteral("Rianalizza cartelle")), QDialogButtonBox::ActionRole);
    connect(refresh, &QPushButton::clicked, &dialog, [&dialog] { dialog.done(2); });
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    const int result = dialog.exec();
    if (result == 2) {
        discover(true);
        return;
    }
    if (result != QDialog::Accepted) {
        state->setText(ui(QStringLiteral("Progetto aperto · F5 aggiorna l'indice")));
        return;
    }
    QStringList chosen, newlyExcluded;
    for (int i = 0; i < list->topLevelItemCount(); ++i) {
        auto row = list->topLevelItem(i);
        const auto ext = row->data(0, Qt::UserRole).toString();
        if (row->checkState(3) == Qt::Checked)
            newlyExcluded << ext;
        else if (row->checkState(0) == Qt::Checked)
            chosen << ext;
    }
    if (chosen.isEmpty()) {
        state->setText(ui(QStringLiteral("Nessuna estensione selezionata")));
        return;
    }
    QStringList allExcluded = excludedList;
    for (const auto &ext : newlyExcluded)
        if (!allExcluded.contains(ext))
            allExcluded << ext;
    allExcluded.sort(Qt::CaseInsensitive);
    QSettings().setValue(QStringLiteral("files/excludedExtensions"), allExcluded);
    projectFileFilter->setExcluded(allExcluded);
    if (!newlyExcluded.isEmpty())
        scheduleSearch();
    const QSet<QString> selectedBefore(extensions.cbegin(), extensions.cend());
    const QSet<QString> selectedAfter(chosen.cbegin(), chosen.cend());
    if (selectedBefore == selectedAfter)
        return;
    chosen.sort(Qt::CaseInsensitive);
    extensions = chosen;
    QSettings(QFileInfo(db).absolutePath() + QStringLiteral("/project.ini"), QSettings::IniFormat)
        .setValue(QStringLiteral("extensions"), extensions);
    indexProject();
}
void Window::indexProject(bool rebuild) {
    if (root.isEmpty() || operation)
        return;
    if (extensions.isEmpty()) {
        discover();
        return;
    }
    QFile::remove(cancelFile);
    state->setText(ui(QStringLiteral("Indicizzazione in corso…")));
    searchQuery.cancel();
    referenceQuery.cancel();
    symbolQuery.cancel();
    xrefStatus->clear();
    QStringList args{QStringLiteral("index"),
                     QStringLiteral("--root"),
                     root,
                     QStringLiteral("--db"),
                     db,
                     QStringLiteral("--parsers"),
                     parsers,
                     QStringLiteral("--extensions"),
                     extensions.join(QLatin1Char(',')),
                     QStringLiteral("--cancel-file"),
                     cancelFile};
    if (rebuild)
        args << QStringLiteral("--rebuild");
    run(args, [this](const QJsonObject &o) {
        state->setText(
            o.value(QStringLiteral("event")) == QStringLiteral("canceled")
                ? ui(QStringLiteral("Annullato: indice precedente conservato"))
                : ui(QStringLiteral("Indice aggiornato · %1 file · %2 invariati · %3 errori"))
                      .arg(o.value(QStringLiteral("files")).toInt())
                      .arg(o.value(QStringLiteral("unchanged")).toInt())
                      .arg(o.value(QStringLiteral("errors")).toInt()));
        search();
        refreshSymbols();
        references->clear();
        xrefStatus->clear();
        if (toolTabs->currentIndex() == 1 && !xrefSubject->text().isEmpty())
            xrefSearch->click();
    });
}
void Window::cancelOperation() {
    if (!operation)
        return;
    if (operation->arguments().value(0) == QStringLiteral("index")) {
        QFile f(cancelFile);
        if (f.open(QIODevice::WriteOnly))
            f.write("cancel");
    } else if (operation->arguments().value(0).startsWith(QStringLiteral("replace-")))
        state->setText(ui(QStringLiteral(
            "Attendi il completamento della scrittura; copie di recupero conservate.")));
    else {
        operation->setProperty("userCanceled", true);
        operation->kill();
    }
}
void Window::stopQueries() {
    searchTimer.stop();
    symbolTimer.stop();
    searchQuery.cancel();
    symbolQuery.cancel();
    referenceQuery.cancel();
    xrefSubject->clear();
    symbolFilter->clear();
    symbolTimer.stop();
    symbols->clear();
    symbolStatus->clear();
}

void Window::clearResults() {
    results->clear();
    openFolder->setEnabled(false);
    highlights.clear();
    highlightedRevision = 0;
    highlightPreview();
    resultLabel->setToolTip({});
    replaceButton->setEnabled(false);
    resultLabel->clear();
    toolTabs->setTabText(0, ui(QStringLiteral("Risultati")));
}
void Window::scheduleSearch() {
    searchQuery.cancel();
    clearResults();
    searchTimer.start();
}
void Window::search() {
    searchTimer.stop();
    searchQuery.cancel();
    if (operation && operation->arguments().value(0) == QStringLiteral("index"))
        return;
    const bool fileSearch = searchScope->currentIndex() == 2;
    if (root.isEmpty() ||
        (!fileSearch && (db.isEmpty() || !QFileInfo::exists(db) || pattern->text().isEmpty()))) {
        clearResults();
        resultLabel->setText(ui(QStringLiteral("Inserisci il testo da cercare")));
        return;
    }
    QStringList args;
    if (fileSearch) {
        args << QStringLiteral("find-files") << QStringLiteral("--root") << root;
        for (const auto &ext :
             QSettings().value(QStringLiteral("files/excludedExtensions")).toStringList())
            args << QStringLiteral("--exclude-extension") << ext;
    } else {
        args << (searchScope->currentIndex() == 0 ? QStringLiteral("grep")
                                                  : QStringLiteral("query"))
             << QStringLiteral("--db") << db;
    }
    args << QStringLiteral("--pattern")
         << (fileSearch && pattern->text().isEmpty() &&
                     mode->currentData().toString() == QStringLiteral("glob")
                 ? QStringLiteral("*")
                 : pattern->text())
         << QStringLiteral("--mode") << mode->currentData().toString() << QStringLiteral("--within")
         << selectedProjectRelativeDirectory() << QStringLiteral("--path") << pathFilter->text()
         << QStringLiteral("--limit") << QStringLiteral("5000");
    if (wholeWords->isChecked() && !fileSearch)
        args << QStringLiteral("--whole-words");
    if (caseSensitive->isChecked())
        args << QStringLiteral("--case-sensitive");
    searchQuery.start(engine, args, [this](const QJsonObject &obj, const QString &error) {
        if (!error.isEmpty()) {
            clearResults();
            resultLabel->setText(
                uiLanguage() == QStringLiteral("it")
                    ? error
                    : ui(QStringLiteral(
                          "Operazione non completata. Consulta i dettagli diagnostici.")));
            resultLabel->setToolTip(error);
            record(error);
            return;
        }
        showResults(obj);
    });
}
void Window::showResults(const QJsonObject &o) {
    const auto currentResults = o.value(QStringLiteral("results")).toArray();
    replaceButton->setEnabled(!operation && !currentResults.isEmpty() &&
                              searchScope->currentIndex() == 0);
    highlights.clear();
    highlightedRevision = 0;
    const auto finish = qScopeGuard([this] {
        highlightPreview();
        resultLabel->setToolTip(resultLabel->text());
        resultLabel->setText(resultLabel->text().simplified());
    });
    results->clear();
    openFolder->setEnabled(false);
    toolTabs->setTabText(0, ui(QStringLiteral("Risultati")) +
                                QStringLiteral(" (%1)").arg(currentResults.size()));
    results->setHeaderHidden(searchScope->currentIndex() == 2);
    results->setColumnHidden(1, searchScope->currentIndex() == 2);
    results->setColumnHidden(2, searchScope->currentIndex() == 2);
    results->setRootIsDecorated(searchScope->currentIndex() != 2);
    if (o.value(QStringLiteral("event")).toString() == QStringLiteral("file_results")) {
        for (const auto &value : currentResults) {
            const auto file = value.toObject();
            auto item =
                new QTreeWidgetItem(results, {file.value(QStringLiteral("path")).toString()});
            item->setData(0, Qt::UserRole, file);
            item->setCheckState(0, Qt::Unchecked);
            item->setToolTip(0, item->text(0));
        }
        resultLabel->setText(
            ui(QStringLiteral("%1 file · %2 ms%3%4"))
                .arg(currentResults.size())
                .arg(o.value(QStringLiteral("ui_ms")).toInt())
                .arg(o.value(QStringLiteral("truncated")).toBool()
                         ? ui(QStringLiteral("\nRisultati parziali: affina la ricerca."))
                         : QString())
                .arg(o.value(QStringLiteral("skipped")).toInt()
                         ? ui(QStringLiteral("\n%1 voci non accessibili; consulta Diagnostica."))
                               .arg(o.value(QStringLiteral("skipped")).toInt())
                         : QString()));
        for (const auto &error : o.value(QStringLiteral("errors")).toArray())
            record(
                QString::fromUtf8(QJsonDocument(error.toObject()).toJson(QJsonDocument::Compact)));
        return;
    }
    const QFont mono(QStringLiteral("Consolas"), 11);
    QHash<QString, QTreeWidgetItem *> files;
    for (const auto &v : currentResults) {
        auto hit = v.toObject();
        auto path = hit.value(QStringLiteral("path")).toString();
        highlights[path].append(Hit{hit.value(QStringLiteral("line")).toInt() - 1,
                                    hit.value(QStringLiteral("column")).toInt(),
                                    hit.value(QStringLiteral("length")).toInt(1)});
        auto parent = files.value(path);
        if (!parent) {
            parent = new QTreeWidgetItem(results, {path});
            parent->setData(0, Qt::UserRole, hit);
            parent->setToolTip(0, path);
            if (searchScope->currentIndex() == 0)
                parent->setCheckState(0, Qt::Unchecked);
            QFont font = parent->font(0);
            font.setBold(true);
            parent->setFont(0, font);
            files.insert(path, parent);
        }
        auto item = new QTreeWidgetItem(
            parent, {QString(), QString::number(hit.value(QStringLiteral("line")).toInt()),
                     hit.value(QStringLiteral("qualified")).toString()});
        item->setData(0, Qt::UserRole, hit);
        item->setFont(2, mono);
        item->setToolTip(2, item->text(2));
    }
    for (auto i = files.begin(); i != files.end(); ++i) {
        i.value()->setFirstColumnSpanned(true);
        const auto relative = QDir(searchDirectory).relativeFilePath(QDir(root).filePath(i.key()));
        i.value()->setText(0,
                           QStringLiteral("%1  ·  %2").arg(relative).arg(i.value()->childCount()));
        if (files.size() < 25)
            i.value()->setExpanded(true);
    }
    resultLabel->setText(
        ui(QStringLiteral("%1 corrispondenze · %2 file · %3 ms%4%5"))
            .arg(currentResults.size())
            .arg(files.size())
            .arg(o.value(QStringLiteral("ui_ms")).toInt())
            .arg(o.value(QStringLiteral("truncated")).toBool()
                     ? ui(QStringLiteral("\nRisultati parziali: affina la ricerca."))
                     : QString())
            .arg(o.value(QStringLiteral("skipped")).toInt()
                     ? ui(QStringLiteral("\n%1 file non letti; consulta Diagnostica."))
                           .arg(o.value(QStringLiteral("skipped")).toInt())
                     : QString()));
    for (const auto &error : o.value(QStringLiteral("errors")).toArray())
        record(QString::fromUtf8(QJsonDocument(error.toObject()).toJson(QJsonDocument::Compact)));
}
void Window::highlightPreview() {
    if (preview->path().isEmpty() || highlightedRevision == preview->revision())
        return;
    highlightedRevision = preview->revision();
    preview->send(SCI_SETINDICATORCURRENT, 8);
    preview->send(SCI_INDICATORCLEARRANGE, 0, preview->send(SCI_GETLENGTH));
    preview->send(SCI_INDICSETSTYLE, 8, INDIC_ROUNDBOX);
    preview->send(SCI_INDICSETUNDER, 8, 1);
    preview->send(SCI_INDICSETALPHA, 8, 45);
    const auto hits = highlights.constFind(QDir(root).relativeFilePath(preview->path()));
    if (hits == highlights.cend())
        return;
    const auto lines = preview->send(SCI_GETLINECOUNT);
    for (const auto &hit : *hits) {
        if (hit.row < 0 || hit.row >= lines || hit.column < 0 || hit.length < 1)
            continue;
        const auto pos = preview->send(SCI_POSITIONFROMLINE, hit.row) + hit.column;
        if (pos + hit.length <= preview->send(SCI_GETLINEENDPOSITION, hit.row))
            preview->send(SCI_INDICATORFILLRANGE, pos, hit.length);
    }
}

void Window::updateEditorStatus() {
    auto e = qobject_cast<Editor *>(tabs->currentWidget());
    if (!e || e->path().isEmpty()) {
        editorStatus->clear();
        return;
    }
    const auto ext = QFileInfo(e->path()).suffix();
    const auto language = ext == QStringLiteral("cpp") || ext == QStringLiteral("hpp")
                              ? QStringLiteral("C++")
                              : ext.toUpper();
    editorStatus->setText(
        (e == preview ? ui(QStringLiteral("Anteprima")) : ui(QStringLiteral("Modifica"))) +
        QStringLiteral("   |   ") + e->encoding() + QStringLiteral("   |   ") + language);
}

void Window::showPreview(const QString &p, int line, int column) {
    showPanel(Source);
    QPointer<QWidget> previousFocus = QApplication::focusWidget();
    QString error;
    if (!preview->load(p, error, true)) {
        preview->clearPreview();
        updateEditorStatus();
        tabs->setTabText(0, ui(QStringLiteral("Anteprima")));
        tabs->setTabToolTip(0, {});
        tabs->setCurrentIndex(0);
        selectedPath = p;
        selectedLine = line;
        previewLabel->setText(QDir(root).relativeFilePath(p) + QStringLiteral(" · ") + error);
        state->setText(error);
        return;
    }
    selectedPath = preview->path();
    selectedLine = line;
    tabs->setTabText(0, QFileInfo(p).fileName());
    tabs->setTabToolTip(0, ui(QStringLiteral("Anteprima")) + QStringLiteral(" · ") + p);
    if (!preview->send(SCI_GETREADONLY)) {
        preview->applyTheme(theme);
        preview->send(SCI_SETREADONLY, 1);
    }
    highlightPreview();
    const auto relative = QDir(root).relativeFilePath(p);
    tabs->setCurrentIndex(0);
    selectedLine = line;
    previewLabel->setText(relative);
    previewLabel->setToolTip(p);
    updateEditorStatus();
    preview->goTo(line, column);
    if (previousFocus && previousFocus->isVisible())
        previousFocus->setFocus();
    if (!error.isEmpty())
        state->setText(error);
}
void Window::openFile(const QString &p, int line, int column) {
    showPanel(Source);
    const auto canonical = QFileInfo(p).canonicalFilePath();
    for (int i = 1; i < tabs->count(); ++i) {
        auto e = qobject_cast<Editor *>(tabs->widget(i));
        if (e->path() == canonical) {
            tabs->setCurrentIndex(i);
            e->goTo(line, column);
            return;
        }
    }
    auto e = new Editor;
    connect(e, &Editor::crossReferenceRequested, this, &Window::showCrossReferences);
    QString error;
    if (!e->load(p, error)) {
        delete e;
        QMessageBox::warning(this, ui(QStringLiteral("Apertura file")), error);
        return;
    }
    tabs->addTab(e, tabs->tabIcon(0), QFileInfo(p).fileName());
    tabs->setTabToolTip(tabs->indexOf(e), canonical);
    tabs->setCurrentWidget(e);
    e->applyTheme(theme);
    e->goTo(line, column);
    connect(e, &Editor::draftFailed, this, &Window::record);
    connect(e, &ScintillaEditBase::savePointChanged, this, [this, e](bool dirty) {
        int i = tabs->indexOf(e);
        if (i >= 0)
            tabs->setTabText(i, QFileInfo(e->path()).fileName() +
                                    (dirty ? QStringLiteral(" •") : QString()));
    });
    if (e->hasDraft() &&
        QMessageBox::question(
            this, ui(QStringLiteral("Recupero bozza")),
            ui(QStringLiteral("Recuperare le modifiche non salvate per questo file?"))) ==
            QMessageBox::Yes)
        e->restoreDraft(error);
    if (!error.isEmpty())
        state->setText(error);
}
bool Window::saveEditor(Editor *e) {
    if (!e || e == preview)
        return true;
    if (operation && operation->arguments().value(0).startsWith(QStringLiteral("replace-"))) {
        state->setText(ui(QStringLiteral("Operazione in corso: attendi o interrompi.")));
        return false;
    }
    QString error;
    if (!e->save(error)) {
        QMessageBox::warning(this, ui(QStringLiteral("Salvataggio")), error);
        return false;
    }
    state->setText(ui(QStringLiteral("File salvato · F5 aggiorna i simboli")));
    searchTimer.start();
    return true;
}
bool Window::closeTab(int i) {
    if (i <= 0)
        return false;
    auto e = qobject_cast<Editor *>(tabs->widget(i));
    if (e->dirty()) {
        auto answer = QMessageBox::question(
            this, ui(QStringLiteral("Modifiche non salvate")),
            ui(QStringLiteral("Salvare %1?")).arg(QFileInfo(e->path()).fileName()),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (answer == QMessageBox::Cancel)
            return false;
        if (answer == QMessageBox::Save && !saveEditor(e))
            return false;
        if (answer == QMessageBox::Discard)
            e->discardDraft();
    }
    tabs->removeTab(i);
    delete e;
    return true;
}
void Window::closeEvent(QCloseEvent *e) {
    if (operation) {
        cancelOperation();
        state->setText(ui(QStringLiteral("Operazione in corso: chiudi al termine.")));
        e->ignore();
        return;
    }
    while (tabs->count() > 1)
        if (!closeTab(tabs->count() - 1)) {
            e->ignore();
            return;
        }
    stopQueries();
    e->accept();
}
bool Window::prepareFileOperation() {
    for (int i = 1; i < tabs->count(); ++i)
        if (qobject_cast<Editor *>(tabs->widget(i))->dirty()) {
            QMessageBox::information(this, ui(QStringLiteral("Modifiche aperte")),
                                     ui(QStringLiteral("Salva o chiudi le schede modificate prima "
                                                       "della sostituzione o del ripristino.")));
            return false;
        }
    return true;
}
void Window::refreshEditors() {
    for (int i = 1; i < tabs->count(); ++i) {
        auto e = qobject_cast<Editor *>(tabs->widget(i));
        QString error;
        if (!e->dirty() && e->load(e->path(), error))
            e->applyTheme(theme);
    }
    if (!selectedPath.isEmpty() && tabs->currentWidget() == preview)
        showPreview(selectedPath, selectedLine);
    indexProject();
}
