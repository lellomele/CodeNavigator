#include "localization.h"
#include "panel_icons.h"
#include "window.h"
#include "workspace_icons.h"

namespace {
static QPushButton *button(const QString &text, const QString &name = {}) {
    auto b = new QPushButton(text);
    b->setObjectName(name);
    return b;
}

class MatchDelegate final : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        const auto hit = index.siblingAtColumn(0).data(Qt::UserRole).toJsonObject();
        if (hit.value(QStringLiteral("kind")) != QStringLiteral("text") ||
            !index.parent().isValid()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const auto text = opt.text;
        opt.text.clear();
        auto style = opt.widget->style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);
        const QRect rect = opt.rect.adjusted(6, 0, -4, 0);
        const auto bytes = text.toUtf8();
        const int offset = hit.value(QStringLiteral("excerpt_column"))
                               .toInt(hit.value(QStringLiteral("column")).toInt());
        const int length = hit.value(QStringLiteral("length")).toInt();
        const auto start = QString::fromUtf8(bytes.left(offset)).size();
        const auto end = QString::fromUtf8(bytes.left(offset + length)).size();
        QTextLayout line(text, opt.font);
        QTextOption options;
        options.setTabStopDistance(opt.fontMetrics.horizontalAdvance(QLatin1Char(' ')) * 4);
        line.setTextOption(options);
        QTextCharFormat format;
        const bool dark = opt.palette.base().color().lightness() < 128;
        format.setBackground(dark ? QColor("#ffd07c") : QColor("#ffcf72"));
        format.setForeground(QColor("#211b10"));
        line.setFormats({{int(start), int(end - start), format}});
        line.beginLayout();
        auto row = line.createLine();
        if (row.isValid())
            row.setNumColumns(text.size());
        line.endLayout();
        if (!row.isValid())
            return;
        painter->save();
        painter->setClipRect(rect, Qt::IntersectClip);
        painter->setPen(opt.palette.color(
            opt.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text));
        const auto offsetX = std::max(0., row.cursorToX(int(end)) - rect.width() + 16.);
        line.draw(painter,
                  QPointF(rect.left() - offsetX, rect.top() + (rect.height() - row.height()) / 2.));
        painter->restore();
    }
};
} // namespace

void Window::setupWorkspace() {
    setupFileMenu();
    auto bar = addToolBar(ui(QStringLiteral("Strumenti")));
    bar->setObjectName(QStringLiteral("navigationBar"));
    bar->setMovable(false);
    bar->setFloatable(false);

    auto tool = [bar](const QString &text, const QString &name) {
        auto b = button(text, name);
        b->setIconSize(QSize(22, 22));
        b->setFont(QFont(QStringLiteral("Segoe UI"), 11));
        b->setAccessibleName(text);
        b->setToolTip(text);
        bar->addWidget(b);
        return b;
    };
    auto open = tool(ui(QStringLiteral("Apri progetto…")), QStringLiteral("openProject"));
    bar->addSeparator();
    auto types = tool(ui(QStringLiteral("Tipi di file…")), QStringLiteral("fileTypes"));
    auto update = tool(ui(QStringLiteral("Aggiorna indice")), QStringLiteral("updateIndex"));
    update->setToolTip(update->text() + QStringLiteral(" · F5"));
    auto rebuild = tool(ui(QStringLiteral("Ricostruisci indice")), QStringLiteral("rebuildIndex"));
    stopButton = button(ui(QStringLiteral("Interrompi")), QStringLiteral("cancelOperation"));
    stopButton->setIconSize(QSize(20, 20));
    stopAction = bar->addWidget(stopButton);
    stopAction->setVisible(false);
    bar->addSeparator();
    auto find = tool(ui(QStringLiteral("Cerca nel codice")), QStringLiteral("findCode"));
    find->setToolTip(find->text() + QStringLiteral(" · Ctrl+Shift+F"));
    auto symbol = tool(ui(QStringLiteral("Vai al simbolo")), QStringLiteral("goToSymbol"));
    symbol->setToolTip(symbol->text() + QStringLiteral(" · Ctrl+T"));
    auto space = new QWidget;
    space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(space);
    bar->addSeparator();
    bar->addWidget(new QLabel(ui(QStringLiteral("Tema")) + QStringLiteral("  ")));
    themes = new QComboBox;
    themes->setObjectName(QStringLiteral("themes"));
    for (const auto &t : Theme::presets())
        themes->addItem(ui(t.name));

    themes->setMinimumContentsLength(14);
    bar->addWidget(themes);
    connect(types, &QPushButton::clicked, this, [this] { discover(); });
    connect(rebuild, &QPushButton::clicked, this, [this] { indexProject(true); });
    connect(find, &QPushButton::clicked, this, &Window::focusSearch);
    auto symbolShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+T")), this);
    connect(symbolShortcut, &QShortcut::activated, symbol, &QPushButton::click);
    connect(symbol, &QPushButton::clicked, this, [this] {
        showPanel(Project);
        projectTabs->setCurrentIndex(1);
        symbolFilter->setFocus();
        symbolFilter->selectAll();
    });
    connect(open, &QPushButton::clicked, this, [this] {
        auto p =
            QFileDialog::getExistingDirectory(this, ui(QStringLiteral("Directory radice")), root);
        if (!p.isEmpty())
            openProject(p);
    });
    connect(update, &QPushButton::clicked, this, [this] { indexProject(); });
    connect(stopButton, &QPushButton::clicked, this, &Window::cancelOperation);
    connect(themes, &QComboBox::currentIndexChanged, this, &Window::setTheme);

    auto split = new QSplitter(Qt::Horizontal);
    setCentralWidget(split);
    split->setObjectName(QStringLiteral("workspaceSplitter"));
    split->setContentsMargins(5, 5, 5, 4);
    split->setChildrenCollapsible(false);
    projectTabs = new QTabWidget;
    projectTabs->setObjectName(QStringLiteral("projectTabs"));
    projectTabs->addTab(buildProject(), ui(QStringLiteral("Progetto")));
    auto symbolPage = new QWidget;
    auto symbolLayout = new QVBoxLayout(symbolPage);
    symbolLayout->setContentsMargins(6, 6, 6, 5);
    symbolFilter = new QLineEdit;
    symbolFilter->setObjectName(QStringLiteral("symbolFilter"));
    symbolFilter->setPlaceholderText(ui(QStringLiteral("Filtra simboli…")));
    symbolFilter->setClearButtonEnabled(true);
    symbols = new QTreeWidget;
    symbols->setObjectName(QStringLiteral("symbolList"));
    symbols->setHeaderHidden(true);
    symbols->setRootIsDecorated(false);
    symbols->setUniformRowHeights(true);
    symbolStatus = new QLabel;
    symbolStatus->setWordWrap(true);
    symbolLayout->addWidget(symbolFilter);
    symbolLayout->addWidget(symbols, 1);
    symbolLayout->addWidget(symbolStatus);
    projectTabs->addTab(symbolPage, ui(QStringLiteral("Simboli")));
    symbolTimer.setSingleShot(true);
    symbolTimer.setInterval(160);
    connect(&symbolTimer, &QTimer::timeout, this, &Window::refreshSymbols);
    connect(symbolFilter, &QLineEdit::textChanged, this, [this] {
        symbolQuery.cancel();
        symbols->clear();
        symbolTimer.start();
    });
    connect(symbolFilter, &QLineEdit::returnPressed, this, &Window::refreshSymbols);
    connect(projectTabs, &QTabWidget::currentChanged, this, &Window::refreshSymbols);
    connectNavigation(symbols);
    split->addWidget(projectTabs);
    editorResults = new QSplitter(Qt::Vertical);
    editorResults->setObjectName(QStringLiteral("editorResultsSplitter"));
    editorResults->setChildrenCollapsible(false);
    split->addWidget(editorResults);
    previewLabel = new QLabel;
    previewLabel->setMinimumWidth(80);
    previewLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    previewLabel->setTextFormat(Qt::PlainText);
    tabs = new QTabWidget;
    tabs->setObjectName(QStringLiteral("editorTabs"));
    tabs->setTabsClosable(true);
    preview = new Editor;
    connect(preview, &Editor::crossReferenceRequested, this, &Window::showCrossReferences);
    preview->setObjectName(QStringLiteral("previewEditor"));
    preview->send(SCI_SETREADONLY, 1);
    tabs->addTab(preview, ui(QStringLiteral("Anteprima")));
    tabs->tabBar()->setTabButton(0, QTabBar::RightSide, nullptr);

    connect(tabs, &QTabWidget::tabCloseRequested, this, &Window::closeTab);
    connect(tabs, &QTabWidget::currentChanged, this, [this](int) {
        auto e = qobject_cast<Editor *>(tabs->currentWidget());
        if (e && !e->path().isEmpty()) {
            selectedPath = e->path();
            selectedLine = int(e->send(SCI_LINEFROMPOSITION, e->send(SCI_GETCURRENTPOS))) + 1;
            previewLabel->setToolTip(selectedPath);
            previewLabel->setText(QDir(root).relativeFilePath(selectedPath));
        } else {
            selectedPath.clear();
            previewLabel->clear();
        }
    });

    editorResults->addWidget(tabs);
    toolTabs = new QTabWidget;
    toolTabs->setObjectName(QStringLiteral("toolTabs"));
    toolTabs->addTab(buildSearch(), ui(QStringLiteral("Risultati")));
    toolTabs->addTab(buildReferences(), ui(QStringLiteral("Riferimenti")));
    diagnostics = new QPlainTextEdit;
    diagnostics->setReadOnly(true);
    diagnostics->setMaximumBlockCount(2000);
    diagnostics->setFont(QFont(QStringLiteral("Consolas"), 10));
    toolTabs->addTab(diagnostics, ui(QStringLiteral("Diagnostica")));
    editorResults->addWidget(toolTabs);
    for (auto pane : {projectTabs, tabs, toolTabs}) {
        pane->setDocumentMode(false);
        pane->tabBar()->setDrawBase(false);
        pane->setIconSize(QSize(18, 18));
        pane->tabBar()->setFont(QFont(QStringLiteral("Segoe UI"), 11));
        pane->tabBar()->setExpanding(false);
        pane->setElideMode(Qt::ElideMiddle);
        pane->setUsesScrollButtons(true);
    }
    setupPanels();
    adaptToolbar();
    projectTabs->setMinimumWidth(242);
    tabs->setMinimumHeight(120);
    toolTabs->setMinimumHeight(210);
    split->setSizes({310, 1100});
    editorResults->setSizes({410, 350});
}

void Window::resizeEvent(QResizeEvent *event) {
    QMainWindow::resizeEvent(event);
    adaptToolbar();
}

void Window::adaptToolbar() {
    // Preserve all actions and the palette selector on smaller screens.
    auto bar = findChild<QToolBar *>(QStringLiteral("navigationBar"));
    if (!bar || !themes || !stopAction)
        return;
    const auto tools = bar->findChildren<QPushButton *>(Qt::FindDirectChildrenOnly);
    int full = themes->sizeHint().width() + 180;
    for (auto tool : tools) {
        if (tool == stopButton) {
            if (stopAction->isVisible())
                full += tool->sizeHint().width();
            continue;
        }
        full += tool->fontMetrics().horizontalAdvance(tool->accessibleName()) + 49;
    }
    const bool compact = width() < full;
    for (auto tool : tools) {
        if (tool == stopButton)
            continue;
        const auto label = compact && tool->objectName() != QStringLiteral("openProject")
                               ? QString()
                               : tool->accessibleName();
        if (label != tool->text())
            tool->setText(label);
    }
}

void Window::setupPanels() {
    auto view = menuBar()->addMenu(ui(QStringLiteral("Visualizza")));
    const QStringList labels{ui(QStringLiteral("Pannello progetto")),
                             ui(QStringLiteral("Pannello editor")),
                             ui(QStringLiteral("Pannello ricerca"))};
    const QList<QTabWidget *> panels{projectTabs, tabs, toolTabs};
    for (int i = 0; i < 3; ++i) {
        auto action = visiblePanel[i] = view->addAction(labels[i]);
        action->setCheckable(true);
        action->setChecked(true);
        auto corner = new QWidget;
        auto actions = new QHBoxLayout(corner);
        actions->setContentsMargins(0, 0, 2, 1);
        actions->setSpacing(1);
        if (i == Source) {
            auto editorTool = [actions](const QString &label, const QString &name) {
                auto b = button({}, name);
                b->setToolTip(label);
                b->setAccessibleName(label);
                b->setProperty("editorAction", true);
                b->setFixedSize(28, 26);
                actions->addWidget(b);
                return b;
            };
            auto edit = editorTool(ui(QStringLiteral("Modifica")), QStringLiteral("editFile"));
            auto external = editorTool(ui(QStringLiteral("Editor esterno ↗")),
                                       QStringLiteral("externalEditor"));
            auto save = editorTool(ui(QStringLiteral("Salva")), QStringLiteral("saveFile"));
            connect(edit, &QPushButton::clicked, this, [this] {
                auto e = qobject_cast<Editor *>(tabs->currentWidget());
                if (e == preview && !selectedPath.isEmpty())
                    openFile(selectedPath, selectedLine);
                else if (e)
                    e->setFocus();
            });
            connect(external, &QPushButton::clicked, this, &Window::openExternal);
            connect(save, &QPushButton::clicked, this,
                    [this] { saveEditor(qobject_cast<Editor *>(tabs->currentWidget())); });

            actions->addSpacing(8);
        }
        auto hide = new QToolButton;
        setPanelIcon(hide, QStringLiteral("minimize"));
        hide->setToolTip(ui(QStringLiteral("Nascondi pannello · riapri dal menù Visualizza")));
        auto expand = expandPanel[i] =
            button({}, i == Source ? QStringLiteral("expandEditor")
                                   : QStringLiteral("expandPanel%1").arg(i));
        expand->setToolTip(i == Source
                               ? ui(QStringLiteral("Espandi/ripristina editor · Ctrl+Shift+E"))
                               : ui(QStringLiteral("Espandi / ripristina pannello")));
        hide->setAccessibleName(hide->toolTip());
        expand->setAccessibleName(expand->toolTip());
        actions->addWidget(hide);
        actions->addWidget(expand);
        panels[i]->setCornerWidget(corner);
        connect(hide, &QToolButton::clicked, action, &QAction::toggle);
        connect(action, &QAction::toggled, this, [this, i](bool checked) {
            maximized = -1;
            if (!checked && !visiblePanel[Project]->isChecked() &&
                !visiblePanel[Source]->isChecked() && !visiblePanel[Tools]->isChecked())
                visiblePanel[i == Source ? Project : Source]->setChecked(true);
            updatePanels();
        });
        connect(expand, &QPushButton::clicked, this, [this, i] {
            visiblePanel[i]->setChecked(true);
            maximized = maximized == i ? -1 : i;
            updatePanels();
        });
    }
    focusEditor = view->addAction(ui(QStringLiteral("Espandi editor")));
    focusEditor->setObjectName(QStringLiteral("focusEditor"));
    focusEditor->setCheckable(true);
    focusEditor->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")));
    connect(focusEditor, &QAction::triggered, expandPanel[Source], &QPushButton::click);
    updatePanels();
}

void Window::updatePanels() {
    const QList<QTabWidget *> panels{projectTabs, tabs, toolTabs};
    for (int i = 0; i < 3; ++i) {
        panels[i]->setVisible(maximized < 0 ? visiblePanel[i]->isChecked() : maximized == i);
        setPanelIcon(expandPanel[i],
                     maximized == i ? QStringLiteral("restore") : QStringLiteral("maximize"));
    }
    editorResults->setVisible(!tabs->isHidden() || !toolTabs->isHidden());
    focusEditor->setChecked(maximized == Source);
}

void Window::showPanel(Panel panel) {
    if (maximized >= 0 && maximized != panel) {
        maximized = -1;
        updatePanels();
    }
    visiblePanel[panel]->setChecked(true);
}

void Window::focusSearch() {
    showPanel(Tools);
    toolTabs->setCurrentIndex(0);
    pattern->setFocus();
    pattern->selectAll();
}

QWidget *Window::buildProject() {
    auto files = new QWidget;
    files->setObjectName(QStringLiteral("projectPage"));
    auto fl = new QVBoxLayout(files);
    fl->setContentsMargins(0, 0, 0, 0);
    fl->setSpacing(0);
    projectLabel = new QLabel(ui(QStringLiteral("Progetto")));
    projectLabel->setObjectName(QStringLiteral("projectName"));
    projectLabel->setTextFormat(Qt::PlainText);
    projectLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    fl->addWidget(projectLabel);
    fileModel = new QFileSystemModel(this);
    fileModel->setReadOnly(true);
    fileModel->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);
    tree = new QTreeView;
    tree->setObjectName(QStringLiteral("projectTree"));
    projectFileFilter = new ProjectFileFilter(this);
    projectFileFilter->setSourceModel(fileModel);
    projectFileFilter->setExcluded(
        QSettings().value(QStringLiteral("files/excludedExtensions")).toStringList());
    tree->setModel(projectFileFilter);
    tree->setHeaderHidden(true);
    for (int i = 1; i < 4; ++i)
        tree->hideColumn(i);
    fl->addWidget(tree, 1);
    tree->setUniformRowHeights(true);
    tree->setAnimated(false);
    tree->setIconSize(QSize(20, 20));
    tree->setFont(QFont(QStringLiteral("Segoe UI"), 11));
    tree->setIndentation(20);
    tree->hide();
    fl->setAlignment(Qt::AlignTop);
    connect(tree->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &i) {
                if (!i.isValid())
                    return;
                auto p = fileModel->filePath(projectFileFilter->mapToSource(i));
                setSearchDirectory(QFileInfo(p).isDir() ? p : QFileInfo(p).absolutePath());
                if (QFileInfo(p).isFile())
                    showPreview(p);
            });
    connect(tree, &QTreeView::doubleClicked, this, [this](const QModelIndex &i) {
        auto p = fileModel->filePath(projectFileFilter->mapToSource(i));
        setSearchDirectory(QFileInfo(p).isDir() ? p : QFileInfo(p).absolutePath());
        if (QFileInfo(p).isFile())
            openFile(p);
    });

    return files;
}

QWidget *Window::buildSearch() {
    auto page = new QWidget;
    page->setObjectName(QStringLiteral("searchPage"));
    auto sl = new QVBoxLayout(page);
    sl->setContentsMargins(6, 6, 6, 5);
    sl->setSpacing(5);
    auto options = new QHBoxLayout;
    options->setSpacing(9);
    sl->addLayout(options);
    searchScope = new QComboBox;
    searchScope->addItems({ui(QStringLiteral("Contenuto dei file")), ui(QStringLiteral("Simboli")),
                           ui(QStringLiteral("Nomi dei file"))});
    searchScope->setObjectName(QStringLiteral("searchScope"));
    options->addWidget(searchScope);
    pattern = new QLineEdit;
    pattern->setObjectName(QStringLiteral("searchPattern"));
    pattern->setPlaceholderText(ui(QStringLiteral("Cerca nel progetto…  Ctrl+Shift+F")));
    pattern->setClearButtonEnabled(true);
    options->addWidget(pattern, 4);

    mode = new QComboBox;
    mode->addItem(ui(QStringLiteral("Testo")), QStringLiteral("literal"));
    mode->addItem(QStringLiteral("Wildcard"), QStringLiteral("glob"));
    mode->addItem(QStringLiteral("Regex"), QStringLiteral("regex"));
    mode->setObjectName(QStringLiteral("searchMode"));
    caseSensitive = new QCheckBox(QStringLiteral("Aa"));
    caseSensitive->setToolTip(ui(QStringLiteral("Distingui maiuscole e minuscole")));
    caseSensitive->setObjectName(QStringLiteral("caseSensitive"));
    wholeWords = new QCheckBox(ui(QStringLiteral("Parole intere")));
    wholeWords->setObjectName(QStringLiteral("wholeWords"));
    wholeWords->setToolTip(
        ui(QStringLiteral("Confini di parola Unicode; lettere, cifre e underscore appartengono "
                          "alla parola. Disponibile anche con wildcard e regex.")));
    options->addWidget(mode);
    options->addWidget(caseSensitive);
    options->addWidget(wholeWords);

    pathFilter = new QLineEdit;
    pathFilter->setObjectName(QStringLiteral("pathFilter"));
    pathFilter->setPlaceholderText(ui(QStringLiteral("Filtra percorso · es. src/*.rs")));
    pathFilter->setClearButtonEnabled(true);
    options->addWidget(pathFilter, 3);

    auto directoryRow = new QHBoxLayout;
    directoryRow->setSpacing(8);
    sl->addLayout(directoryRow);
    auto resetDirectory = button({}, QStringLiteral("resetSearchDirectory"));
    resetDirectory->setToolTip(ui(QStringLiteral("Intero progetto")));
    resetDirectory->setAccessibleName(resetDirectory->toolTip());
    directoryRow->addWidget(resetDirectory);
    searchDirectoryLabel = new QLabel(ui(QStringLiteral("Intero progetto")));
    searchDirectoryLabel->setObjectName(QStringLiteral("searchDirectoryLabel"));
    searchDirectoryLabel->setTextFormat(Qt::PlainText);
    searchDirectoryLabel->setMinimumWidth(72);
    searchDirectoryLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    directoryRow->addWidget(searchDirectoryLabel, 3);
    connect(resetDirectory, &QPushButton::clicked, this, [this] {
        tree->clearSelection();
        tree->setCurrentIndex(QModelIndex());
        setSearchDirectory(root);
    });

    auto find = button(ui(QStringLiteral("Cerca")), QStringLiteral("searchNow"));
    directoryRow->addWidget(find);
    directoryRow->addStretch(1);
    connect(find, &QPushButton::clicked, this, &Window::search);
    for (auto field : {pattern, pathFilter})
        connect(field, &QLineEdit::returnPressed, this, &Window::search);
    auto all = new QCheckBox(ui(QStringLiteral("Seleziona tutti")));
    all->setObjectName(QStringLiteral("selectAllMatches"));
    directoryRow->addWidget(all);
    openMatchedFiles =
        button(ui(QStringLiteral("Apri file selezionati")), QStringLiteral("openMatchedFiles"));

    openFolder = button(ui(QStringLiteral("Apri cartella")), QStringLiteral("openFolder"));
    openFolder->setToolTip(ui(QStringLiteral("Apri la cartella del file selezionato")));
    openFolder->setEnabled(false);

    directoryRow->addWidget(openMatchedFiles);
    directoryRow->addWidget(openFolder);
    connect(openFolder, &QPushButton::clicked, this, [this] {
        auto item = results->currentItem();
        if (!item)
            return;
        const auto file =
            item->data(0, Qt::UserRole).toJsonObject().value(QStringLiteral("path")).toString();
        const auto directory = QFileInfo(QDir(root).filePath(file)).absolutePath();
        if (!QFileInfo(directory).isDir() ||
            !QDesktopServices::openUrl(QUrl::fromLocalFile(directory)))
            QMessageBox::warning(this, ui(QStringLiteral("Apri cartella")),
                                 ui(QStringLiteral("Impossibile aprire la cartella selezionata.")));
    });
    connect(openMatchedFiles, &QPushButton::clicked, this, [this] {
        if (operation)
            return;
        QStringList paths;
        for (int i = 0; i < results->topLevelItemCount(); ++i) {
            auto item = results->topLevelItem(i);
            if (item->checkState(0) == Qt::Checked)
                paths << item->data(0, Qt::UserRole)
                             .toJsonObject()
                             .value(QStringLiteral("path"))
                             .toString();
        }
        if (paths.isEmpty() && results->currentItem())
            paths << results->currentItem()
                         ->data(0, Qt::UserRole)
                         .toJsonObject()
                         .value(QStringLiteral("path"))
                         .toString();
        if (paths.size() > 32) {
            QMessageBox::information(
                this, ui(QStringLiteral("Apertura file")),
                ui(QStringLiteral("Seleziona al massimo 32 file per apertura.")));
            return;
        }
        for (const auto &path : paths)
            openFile(QDir(root).filePath(path));
    });
    replaceToggle = new QToolButton;
    replaceToggle->setObjectName(QStringLiteral("replaceToggle"));
    replaceToggle->setText(ui(QStringLiteral("Mostra opzioni di sostituzione")));
    replaceToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    replaceToggle->setArrowType(Qt::RightArrow);
    replaceToggle->setCheckable(true);
    replaceToggle->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    sl->addWidget(replaceToggle);
    replaceArea = new QWidget;
    replaceArea->setObjectName(QStringLiteral("replaceArea"));
    auto replaceLayout = new QHBoxLayout(replaceArea);
    replaceLayout->setContentsMargins(0, 0, 0, 0);
    replacement = new QLineEdit;
    replacement->setObjectName(QStringLiteral("replacement"));
    replacement->setPlaceholderText(ui(QStringLiteral("Sostituisci con…")));
    replacement->setToolTip(ui(QStringLiteral(
        "Regex: $1 o ${nome} per un gruppo; $$ per $. Testo vuoto: elimina le corrispondenze.")));
    replaceLayout->addWidget(replacement);
    replaceButton =
        button(ui(QStringLiteral("Anteprima sostituzione")), QStringLiteral("replacePreview"));
    replaceLayout->addWidget(replaceButton);
    sl->addWidget(replaceArea);
    replaceArea->hide();
    connect(replaceToggle, &QToolButton::toggled, this, [this](bool expanded) {
        replaceArea->setVisible(expanded && searchScope->currentIndex() == 0);
        replaceToggle->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        replaceToggle->setText(ui(expanded ? QStringLiteral("Nascondi opzioni di sostituzione")
                                           : QStringLiteral("Mostra opzioni di sostituzione")));
    });
    connect(replaceButton, &QPushButton::clicked, this, [this] { planReplacement(); });

    resultLabel = new QLabel;
    resultLabel->setObjectName(QStringLiteral("resultSummary"));
    resultLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    resultLabel->setTextFormat(Qt::PlainText);
    resultLabel->setMinimumWidth(40);
    results = new QTreeWidget;
    results->setObjectName(QStringLiteral("searchResults"));
    results->setHeaderLabels({ui(QStringLiteral("File")), ui(QStringLiteral("Riga")),
                              ui(QStringLiteral("Corrispondenza"))});
    results->setUniformRowHeights(true);
    results->setAlternatingRowColors(true);
    results->setColumnWidth(0, 310);
    results->setColumnWidth(1, 70);
    results->setItemDelegateForColumn(2, new MatchDelegate(results));
    sl->addWidget(results, 1);
    connect(all, &QCheckBox::clicked, this, [this](bool checked) {
        QSignalBlocker blocker(results);
        for (int i = 0; i < results->topLevelItemCount(); ++i)
            results->topLevelItem(i)->setCheckState(0, checked ? Qt::Checked : Qt::Unchecked);
    });
    connect(results, &QTreeWidget::itemChanged, this,
            [this, all](QTreeWidgetItem *item, int column) {
                if (column != 0 || item->parent() || !item->data(0, Qt::CheckStateRole).isValid())
                    return;
                bool checked = item->checkState(0) == Qt::Checked;
                for (int i = 0; checked && i < results->topLevelItemCount(); ++i)
                    checked = results->topLevelItem(i)->checkState(0) == Qt::Checked;
                all->setChecked(checked);
            });
    connect(results->model(), &QAbstractItemModel::modelReset, all,
            [all] { all->setChecked(false); });
    connect(results, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *item) { openFolder->setEnabled(item != nullptr); });
    connectNavigation(results);
    searchTimer.setSingleShot(true);
    searchTimer.setInterval(160);
    connect(&searchTimer, &QTimer::timeout, this, &Window::search);
    for (auto e : {pattern, pathFilter})
        connect(e, &QLineEdit::textChanged, this, &Window::scheduleSearch);
    auto searchModes = std::make_shared<QList<int>>(QList<int>{0, 0, 1});
    connect(mode, &QComboBox::currentIndexChanged, this, [this, searchModes](int index) {
        (*searchModes)[searchScope->currentIndex()] = index;
        scheduleSearch();
    });
    connect(searchScope, &QComboBox::currentIndexChanged, this,
            [this, searchModes, all](int scope) {
                const bool names = scope == 2;
                QSignalBlocker blocked(mode);
                mode->setCurrentIndex((*searchModes)[scope]);
                pattern->setPlaceholderText(
                    names ? ui(QStringLiteral("Nome file… · *.cpp · src/*test*.rs"))
                          : ui(QStringLiteral("Cerca nel progetto…  Ctrl+Shift+F")));
                replaceToggle->setVisible(scope == 0);
                replaceArea->setVisible(scope == 0 && replaceToggle->isChecked());
                replacement->setEnabled(scope == 0);

                openMatchedFiles->setEnabled(!operation);

                all->setVisible(scope != 1);
                wholeWords->setEnabled(!names);
                scheduleSearch();
            });
    for (auto check : {caseSensitive, wholeWords})
        connect(check, &QCheckBox::toggled, this, &Window::scheduleSearch);

    return page;
}

void Window::connectNavigation(QTreeWidget *list) {
    connect(list, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        if (!item)
            return;
        const auto hit = item->data(0, Qt::UserRole).toJsonObject();
        showPreview(QDir(root).filePath(hit.value(QStringLiteral("path")).toString()),
                    hit.value(QStringLiteral("line")).toInt(1),
                    hit.value(QStringLiteral("column")).toInt());
    });
    connect(list, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
        const auto hit = item->data(0, Qt::UserRole).toJsonObject();
        openFile(QDir(root).filePath(hit.value(QStringLiteral("path")).toString()),
                 hit.value(QStringLiteral("line")).toInt(1),
                 hit.value(QStringLiteral("column")).toInt());
    });
}

void Window::refreshSymbols() {
    symbolTimer.stop();
    symbolQuery.cancel();
    symbols->clear();
    symbolStatus->clear();
    if (projectTabs->currentIndex() != 1 || root.isEmpty() || operation || !QFileInfo::exists(db))
        return;
    const bool all = symbolFilter->text().isEmpty();
    symbolQuery.start(
        engine,
        {QStringLiteral("query"), QStringLiteral("--db"), db, QStringLiteral("--pattern"),
         all ? QStringLiteral("*") : symbolFilter->text(), QStringLiteral("--mode"),
         all ? QStringLiteral("glob") : QStringLiteral("literal"), QStringLiteral("--within"),
         selectedProjectRelativeDirectory(), QStringLiteral("--limit"), QStringLiteral("1000")},
        [this](const QJsonObject &data, const QString &error) {
            if (!error.isEmpty()) {
                record(error);
                symbolStatus->setText(ui(
                    QStringLiteral("Operazione non completata. Consulta i dettagli diagnostici.")));
                return;
            }
            for (const auto &v : data.value(QStringLiteral("results")).toArray()) {
                const auto hit = v.toObject();
                auto row = new QTreeWidgetItem(symbols,
                                               {hit.value(QStringLiteral("qualified")).toString()});
                row->setData(0, Qt::UserRole, hit);
                row->setToolTip(0, hit.value(QStringLiteral("path")).toString() +
                                       QStringLiteral(" : ") +
                                       QString::number(hit.value(QStringLiteral("line")).toInt()));
            }
            symbolStatus->setText(ui(QStringLiteral("Simboli")) + QStringLiteral(" · ") +
                                  QString::number(symbols->topLevelItemCount()) +
                                  (data.value(QStringLiteral("truncated")).toBool()
                                       ? ui(QStringLiteral(" · risultati parziali"))
                                       : QString()));
        });
}
