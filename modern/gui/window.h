#pragma once
#include "editor.h"
#include "file_filter.h"
#include "query.h"
#include <QJsonArray>
#include <QProcess>
#include <QtWidgets>
#include <functional>
class Window : public QMainWindow {
    Q_OBJECT
  public:
    explicit Window(const QString &project = {}, QWidget *parent = nullptr);
    void openProject(const QString &);
    void openFile(const QString &, int line = 1, int column = 0);
    void setTheme(int);

  protected:
    void closeEvent(QCloseEvent *) override;
    void resizeEvent(QResizeEvent *) override;

  private:
    Theme theme = Theme::presets().first();
    QString searchDirectory;
    QLabel *searchDirectoryLabel;
    QString root, db, parsers, engine, cancelFile, selectedPath;
    QStringList extensions;
    int selectedLine = 1;
    QTreeView *tree;
    QFileSystemModel *fileModel;
    ProjectFileFilter *projectFileFilter;
    QTabWidget *tabs;
    Editor *preview;
    QLineEdit *pattern, *replacement, *pathFilter;
    QComboBox *mode, *themes = nullptr, *searchScope;
    QCheckBox *caseSensitive, *wholeWords;
    QTreeWidget *results;
    QPlainTextEdit *diagnostics;
    QLabel *state, *projectLabel, *resultLabel, *previewLabel;
    QProgressBar *progress;
    QPushButton *replaceButton, *openMatchedFiles, *openFolder;
    QToolButton *replaceToggle;
    QWidget *replaceArea;
    QProcess *operation = nullptr;
    Query searchQuery, symbolQuery, referenceQuery;
    QSplitter *editorResults;
    QTabWidget *projectTabs, *toolTabs;
    enum Panel { Project, Source, Tools };
    QAction *visiblePanel[3], *focusEditor, *stopAction = nullptr;
    QPushButton *expandPanel[3], *stopButton;
    int maximized = -1;
    QLineEdit *symbolFilter, *xrefSubject, *xrefPath;
    QTreeWidget *symbols, *references;
    QLabel *xrefStatus, *symbolStatus;
    QPushButton *xrefSearch;
    QTimer symbolTimer;
    void setupWorkspace();
    void adaptToolbar();
    void finishOperation(QProcess *);
    QWidget *buildSearch();
    QWidget *buildProject();
    QWidget *buildReferences();
    void setupPanels();
    void showPanel(Panel);
    void updatePanels();
    void focusSearch();
    void refreshSymbols();
    void resetReferences();
    void stopQueries();
    void clearResults();
    void refreshIcons();
    void connectNavigation(QTreeWidget *);
    QTimer searchTimer, draftTimer;
    struct Hit {
        int row, column, length;
    };
    QHash<QString, QList<Hit>> highlights;
    quint64 highlightedRevision = 0;
    void highlightPreview();
    QLabel *editorStatus;
    void updateEditorStatus();
    void run(const QStringList &, std::function<void(const QJsonObject &)>);
    QJsonObject discoveryCache;
    void discover(bool refresh = false);
    void chooseFileTypes(const QJsonObject &);
    void manageExcludedExtensions();
    void indexProject(bool rebuild = false);
    void cancelOperation();
    void search();
    void scheduleSearch();
    void showPreview(const QString &, int = 1, int = 0);
    void showResults(const QJsonObject &);
    void planReplacement(bool printOnly = false);
    void setupFileMenu();
    void showCrossReferences(const QString &subject = {});
    QString selectedProjectPathFilter() const;
    QString selectedProjectRelativeDirectory() const;
    void setSearchDirectory(const QString &);
    bool closeProject();
    void saveAs();
    void recoverReplacement();
    void configureExternal();
    void openExternal();
    void applyTheme(const Theme &);
    void customizeTheme();
    void exportTheme();
    void importTheme();
    bool saveEditor(Editor *);
    bool closeTab(int);
    bool prepareFileOperation();
    void refreshEditors();
    void record(const QString &);
};
