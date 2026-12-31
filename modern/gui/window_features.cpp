#include "localization.h"
#include "window.h"
#include <QSaveFile>
void Window::setupFileMenu() {
    auto file = menuBar()->addMenu(ui(QStringLiteral("File")));
    auto add = [this, file](const QString &text, const QKeySequence &key, auto fn) {
        auto action = file->addAction(text);
        action->setShortcut(key);
        connect(action, &QAction::triggered, this, fn);
        return action;
    };
    auto openProjectDialog = [this] {
        auto path =
            QFileDialog::getExistingDirectory(this, ui(QStringLiteral("Directory radice")), root);
        if (!path.isEmpty())
            openProject(path);
    };
    add(ui(QStringLiteral("Nuovo progetto…")), QKeySequence(QStringLiteral("Ctrl+Shift+N")),
        openProjectDialog);
    add(ui(QStringLiteral("Apri progetto…")), QKeySequence(QStringLiteral("Ctrl+Shift+O")),
        openProjectDialog);
    add(ui(QStringLiteral("Apri file…")), QKeySequence::Open, [this] {
        auto path = QFileDialog::getOpenFileName(this, ui(QStringLiteral("Apri file")), root);
        if (!path.isEmpty())
            openFile(path);
    });
    file->addSeparator();
    add(ui(QStringLiteral("Salva")), QKeySequence::Save,
        [this] { saveEditor(qobject_cast<Editor *>(tabs->currentWidget())); });
    add(ui(QStringLiteral("Salva con nome…")), QKeySequence::SaveAs, [this] { saveAs(); });
    add(ui(QStringLiteral("Salva tutti")), QKeySequence(QStringLiteral("Ctrl+Alt+S")), [this] {
        for (int i = 1; i < tabs->count(); ++i)
            if (!saveEditor(qobject_cast<Editor *>(tabs->widget(i))))
                break;
    });
    file->addSeparator();
    auto print = add(ui(QStringLiteral("Stampa corrispondenze…")), QKeySequence::Print,
                     [this] { planReplacement(true); });
    print->setObjectName(QStringLiteral("printMatches"));
    file->addSeparator();
    add(ui(QStringLiteral("Chiudi file")), QKeySequence::Close,
        [this] { closeTab(tabs->currentIndex()); });
    add(ui(QStringLiteral("Chiudi progetto")), {}, [this] { closeProject(); });
    add(ui(QStringLiteral("Esci")), QKeySequence(QStringLiteral("Alt+F4")), [this] { close(); });
}
bool Window::closeProject() {
    if (operation) {
        state->setText(ui(QStringLiteral("Operazione in corso: attendi o interrompi.")));
        return false;
    }
    while (tabs->count() > 1)
        if (!closeTab(tabs->count() - 1))
            return false;
    stopQueries();
    tree->hide();
    root.clear();
    searchDirectory.clear();
    searchDirectoryLabel->setText(ui(QStringLiteral("Intero progetto")));
    db.clear();
    extensions.clear();
    discoveryCache = {};
    selectedPath.clear();
    clearResults();
    resetReferences();
    tree->setRootIndex(projectFileFilter->mapFromSource(fileModel->setRootPath(QString())));
    preview->clearPreview();
    updateEditorStatus();
    tabs->setTabText(0, ui(QStringLiteral("Anteprima")));
    projectLabel->setText(ui(QStringLiteral("Progetto")));
    projectLabel->setToolTip({});
    searchDirectoryLabel->setToolTip({});
    previewLabel->setToolTip({});
    tabs->setTabToolTip(0, {});
    previewLabel->clear();
    resultLabel->clear();
    state->setText(ui(QStringLiteral("Scegli una directory radice per iniziare")));
    setWindowTitle(
        QStringLiteral("Code Navigator %1").arg(QString::fromLatin1(SOURCE_NAVIGATOR_VERSION)));
    QSettings().remove(QStringLiteral("session/lastProject"));
    return true;
}
void Window::saveAs() {
    if (operation && operation->arguments().value(0).startsWith(QStringLiteral("replace-")))
        return;
    auto editor = qobject_cast<Editor *>(tabs->currentWidget());
    if (!editor || editor == preview)
        return;
    auto path =
        QFileDialog::getSaveFileName(this, ui(QStringLiteral("Salva con nome")), editor->path());
    if (path.isEmpty())
        return;
    if (QFileInfo(path).canonicalFilePath() == editor->path()) {
        saveEditor(editor);
        return;
    }
    // Export a copy, preserving the source tab and its draft until explicitly saved.
    QString error;
    if (!editor->saveCopy(path, error)) {
        QMessageBox::warning(this, ui(QStringLiteral("Salvataggio")), error);
        return;
    }
    openFile(path);
}
QString Window::selectedProjectRelativeDirectory() const {
    const auto relative = QDir::fromNativeSeparators(QDir(root).relativeFilePath(searchDirectory));
    return relative == QStringLiteral(".") ? QString() : relative;
}
void Window::setSearchDirectory(const QString &directory) {
    if (root.isEmpty())
        return;
    const auto canonical = QFileInfo(directory).canonicalFilePath();
    const auto relative = QDir::fromNativeSeparators(QDir(root).relativeFilePath(canonical));
    if (canonical.isEmpty() || !QFileInfo(canonical).isDir() || relative == QStringLiteral("..") ||
        relative.startsWith(QStringLiteral("../")) || QDir::isAbsolutePath(relative))
        return;
    if (searchDirectory == canonical)
        return;
    searchDirectory = canonical;
    searchDirectoryLabel->setText(relative == QStringLiteral(".")
                                      ? ui(QStringLiteral("Intero progetto"))
                                      : ui(QStringLiteral("Cartella: %1")).arg(relative));
    searchDirectoryLabel->setToolTip(canonical);
    resetReferences();
    refreshSymbols();
    scheduleSearch();
}
QString Window::selectedProjectPathFilter() const {
    const auto relative = selectedProjectRelativeDirectory();
    return relative.isEmpty() ? QStringLiteral("*") : relative + QStringLiteral("/*");
}
void Window::showCrossReferences(const QString &initialSubject) {
    if (root.isEmpty()) {
        state->setText(ui(QStringLiteral("Apri prima un progetto.")));
        return;
    }
    showPanel(Tools);
    toolTabs->setCurrentIndex(1);
    xrefSubject->setFocus();
    if (!initialSubject.isEmpty()) {
        xrefSubject->setText(initialSubject);
        xrefSearch->click();
    }
    xrefSubject->selectAll();
}

void Window::resetReferences() {
    referenceQuery.cancel();
    xrefPath->setText(root.isEmpty() ? QStringLiteral("*") : selectedProjectPathFilter());
    references->clear();
    xrefStatus->clear();
}

QWidget *Window::buildReferences() {
    auto page = new QWidget;
    auto layout = new QVBoxLayout(page);
    layout->setContentsMargins(6, 6, 6, 5);
    auto note = new QLabel(ui(QStringLiteral(
        "Analisi sintattica dell’ultimo indice: i nomi omonimi non sono risolti semanticamente. "
        "Macro, overload e chiamate dinamiche possono produrre risultati incompleti. F5 aggiorna "
        "l’indice. Linguaggi: C/C++, Java, C#, JavaScript/TypeScript, Python, Rust, PHP.")));
    note->setWordWrap(true);
    layout->addWidget(note);
    auto row = new QHBoxLayout;
    layout->addLayout(row);
    auto subject = xrefSubject = new QLineEdit;
    subject->setObjectName(QStringLiteral("xrefSubject"));
    subject->setPlaceholderText(ui(QStringLiteral("Nome esatto del simbolo o dipendenza")));
    row->addWidget(subject, 1);
    auto relation = new QComboBox;
    relation->setObjectName(QStringLiteral("xrefRelation"));
    const QStringList labels = {
        ui(QStringLiteral("Tutte le relazioni")), ui(QStringLiteral("Chiamate")),
        ui(QStringLiteral("Dichiarazioni")),      ui(QStringLiteral("Letture")),
        ui(QStringLiteral("Scritture")),          ui(QStringLiteral("Ereditarietà / interfacce")),
        ui(QStringLiteral("Dipendenze dei file"))};
    const QStringList codes = {QStringLiteral("all"),         QStringLiteral("calls"),
                               QStringLiteral("declaration"), QStringLiteral("read"),
                               QStringLiteral("write"),       QStringLiteral("inherits"),
                               QStringLiteral("depends")};
    for (int i = 0; i < labels.size(); ++i)
        relation->addItem(labels[i], codes[i]);
    relation->setView(new QListView(relation));
    row->addWidget(relation);
    auto direction = new QComboBox;
    direction->addItem(ui(QStringLiteral("Verso il simbolo")), QStringLiteral("incoming"));
    direction->addItem(ui(QStringLiteral("Dal simbolo")), QStringLiteral("outgoing"));
    direction->setView(new QListView(direction));
    row->addWidget(direction);
    auto path = xrefPath = new QLineEdit;
    path->setPlaceholderText(ui(QStringLiteral("Filtro percorso, es. src/*")));
    layout->addWidget(path);
    path->setObjectName(QStringLiteral("xrefPathFilter"));
    path->setText(QStringLiteral("*"));
    auto query = xrefSearch = new QPushButton(ui(QStringLiteral("Cerca riferimenti")));
    query->setObjectName(QStringLiteral("xrefSearch"));
    row->addWidget(query);
    auto status = xrefStatus = new QLabel;
    status->setObjectName(QStringLiteral("xrefStatus"));
    layout->addWidget(status);
    auto list = references = new QTreeWidget;
    list->setObjectName(QStringLiteral("xrefResults"));
    list->setHeaderLabels({ui(QStringLiteral("File")), ui(QStringLiteral("Riga")),
                           ui(QStringLiteral("Origine")), ui(QStringLiteral("Destinazione")),
                           ui(QStringLiteral("Relazione")), ui(QStringLiteral("Stato"))});
    list->setUniformRowHeights(true);
    list->setAlternatingRowColors(true);
    list->setRootIsDecorated(false);
    list->setColumnWidth(0, 230);
    list->setColumnWidth(1, 70);
    layout->addWidget(list, 1);
    auto invalidate = [this] {
        referenceQuery.cancel();
        references->clear();
        xrefStatus->clear();
    };
    for (auto edit : {subject, path}) {
        connect(edit, &QLineEdit::textChanged, this, invalidate);
        connect(edit, &QLineEdit::returnPressed, query, &QPushButton::click);
    }
    for (auto combo : {relation, direction})
        connect(combo, &QComboBox::currentIndexChanged, this, invalidate);
    connect(
        query, &QPushButton::clicked, this,
        [this, subject, relation, direction, path, status, list, codes, labels] {
            if (root.isEmpty() || !QFileInfo::exists(db) || operation) {
                status->setText(ui(QStringLiteral(
                    "Impossibile leggere i riferimenti. Aggiorna l’indice con F5.")));
                return;
            }
            list->clear();
            status->setText(ui(QStringLiteral("Ricerca riferimenti…")));
            referenceQuery.start(
                engine,
                {QStringLiteral("xref"), QStringLiteral("--db"), db, QStringLiteral("--subject"),
                 subject->text(), QStringLiteral("--relation"), relation->currentData().toString(),
                 QStringLiteral("--direction"), direction->currentData().toString(),
                 QStringLiteral("--within"), selectedProjectRelativeDirectory(),
                 QStringLiteral("--path"), path->text()},
                [this, status, list, codes, labels](const QJsonObject &data, const QString &error) {
                    if (!error.isEmpty()) {
                        record(error);
                        status->setText(ui(QStringLiteral(
                            "Impossibile leggere i riferimenti. Aggiorna l’indice con F5.")));
                        return;
                    }
                    for (const auto &value : data.value(QStringLiteral("results")).toArray()) {
                        auto r = value.toObject();
                        int kind = codes.indexOf(r.value(QStringLiteral("kind")).toString());
                        auto item = new QTreeWidgetItem(
                            list,
                            {r.value(QStringLiteral("path")).toString(),
                             QString::number(r.value(QStringLiteral("line")).toInt()),
                             r.value(QStringLiteral("source")).toString(),
                             r.value(QStringLiteral("target")).toString(), labels.value(kind),
                             r.value(QStringLiteral("status")).toString() == QStringLiteral("ready")
                                 ? ui(QStringLiteral("Sintattico"))
                                 : ui(QStringLiteral("Indice precedente"))});
                        item->setData(0, Qt::UserRole, r);
                    }
                    status->setText(
                        ui(QStringLiteral("%1 riferimenti")).arg(list->topLevelItemCount()) +
                        (data.value(QStringLiteral("truncated")).toBool()
                             ? ui(QStringLiteral(" · risultati parziali"))
                             : QString()));
                });
        });
    connectNavigation(list);
    return page;
}
