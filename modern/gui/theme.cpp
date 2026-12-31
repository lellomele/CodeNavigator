#include "theme.h"
#include "localization.h"
#include "panel_icons.h"
#include <QApplication>
#include <QFile>
#include <QJsonDocument>
#include <QPalette>
#include <QPushButton>
#include <cmath>

QVector<Theme> Theme::presets() {
    static const QVector<Theme> palettes = [] {
        Q_INIT_RESOURCE(icons);
        QVector<Theme> result;
        for (const auto &key : {QStringLiteral("ardesia"), QStringLiteral("lino"),
                                QStringLiteral("salvia"), QStringLiteral("grafite-calda")}) {
            QFile f(QStringLiteral(":/icons/") + key + QStringLiteral(".json"));
            if (!f.open(QIODevice::ReadOnly))
                qFatal("Missing theme resource");
            result.append(Theme::fromJson(QJsonDocument::fromJson(f.readAll()).object()));
        }
        return result;
    }();
    return palettes;
}

static QColor blend(QColor a, QColor b, int percent) {
    auto mix = [percent](int x, int y) { return (x * (100 - percent) + y * percent) / 100; };
    return QColor(mix(a.red(), b.red()), mix(a.green(), b.green()), mix(a.blue(), b.blue()));
}
static double luminance(const QColor &c) {
    auto channel = [](double x) {
        return x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}
double Theme::contrast(const QColor &a, const QColor &b) {
    double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
QString Theme::validate() const {
    const QVector<QPair<QString, QColor>> colors = {{ui(QStringLiteral("testo")), foreground},
                                                    {ui(QStringLiteral("testo secondario")), muted},
                                                    {ui(QStringLiteral("accento")), accent},
                                                    {ui(QStringLiteral("parole chiave")), keyword},
                                                    {ui(QStringLiteral("stringhe")), stringColor},
                                                    {ui(QStringLiteral("commenti")), comment},
                                                    {ui(QStringLiteral("numeri")), number}};
    if (!background.isValid() || !panel.isValid())
        return ui(QStringLiteral("Sfondo non valido"));
    for (const auto &item : colors)
        if (!item.second.isValid() || contrast(item.second, background) < 4.5)
            return ui(QStringLiteral("Contrasto insufficiente per %1: minimo 4,5:1"))
                .arg(item.first);
    if (contrast(foreground, panel) < 4.5 || contrast(muted, panel) < 4.5)
        return ui(QStringLiteral("Contrasto insufficiente sui pannelli"));
    return {};
}
QJsonObject Theme::json() const {
    return {{QStringLiteral("name"), name},
            {QStringLiteral("background"), background.name()},
            {QStringLiteral("foreground"), foreground.name()},
            {QStringLiteral("panel"), panel.name()},
            {QStringLiteral("muted"), muted.name()},
            {QStringLiteral("accent"), accent.name()},
            {QStringLiteral("keyword"), keyword.name()},
            {QStringLiteral("string"), stringColor.name()},
            {QStringLiteral("comment"), comment.name()},
            {QStringLiteral("number"), number.name()}};
}
Theme Theme::fromJson(const QJsonObject &o) {
    return {o.value(QStringLiteral("name")).toString(),
            QColor(o.value(QStringLiteral("background")).toString()),
            QColor(o.value(QStringLiteral("foreground")).toString()),
            QColor(o.value(QStringLiteral("panel")).toString()),
            QColor(o.value(QStringLiteral("muted")).toString()),
            QColor(o.value(QStringLiteral("accent")).toString()),
            QColor(o.value(QStringLiteral("keyword")).toString()),
            QColor(o.value(QStringLiteral("string")).toString()),
            QColor(o.value(QStringLiteral("comment")).toString()),
            QColor(o.value(QStringLiteral("number")).toString())};
}
void Theme::apply(QApplication &app) const {
    const bool dark = background.lightness() < 128;
    const auto stripe = blend(background, panel, 38);
    const auto edge = blend(panel, foreground, dark ? 35 : 40);
    const auto raised = blend(panel, dark ? foreground : QColor(Qt::white), dark ? 13 : 33);
    const auto hovered = blend(panel, accent, 12);
    auto active = dark ? blend(panel, accent, 30) : accent;
    if (name == QStringLiteral("Ardesia"))
        active = QColor("#2e6876");
    if (name == QStringLiteral("Grafite calda"))
        active = QColor("#805431");
    if (name == QStringLiteral("Lino") || name == QStringLiteral("Salvia"))
        active = QColor("#276262");
    const auto selected = contrast(Qt::black, active) > contrast(Qt::white, active)
                              ? QColor(Qt::black)
                              : QColor(Qt::white);
    QPalette p;
    p.setColor(QPalette::Window, panel);
    p.setColor(QPalette::Light, raised);
    p.setColor(QPalette::Mid, edge);
    p.setColor(QPalette::Dark, stripe);
    p.setColor(QPalette::WindowText, foreground);
    p.setColor(QPalette::Base, background);
    p.setColor(QPalette::AlternateBase, stripe);
    p.setColor(QPalette::Text, foreground);
    p.setColor(QPalette::Button, panel);
    p.setColor(QPalette::ButtonText, foreground);
    p.setColor(QPalette::Highlight, active);
    p.setColor(QPalette::HighlightedText, selected);
    p.setColor(QPalette::ToolTipBase, background);
    p.setColor(QPalette::ToolTipText, foreground);
    p.setColor(QPalette::Link, accent);
    p.setColor(QPalette::PlaceholderText, muted);
    p.setColor(QPalette::Disabled, QPalette::WindowText, muted);
    p.setColor(QPalette::Disabled, QPalette::Text, muted);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, muted);
    app.setPalette(p);
    auto gradientTop = blend(active, QColor(Qt::white), 7);
    if (contrast(selected, gradientTop) < 4.5)
        gradientTop = active;
    app.setStyleSheet(
        QStringLiteral(R"QSS(
QMainWindow {background:%1;}
QWidget#searchPage {background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %2,stop:1 %13);}
QWidget#projectPage {background:%1;}
QLabel#searchDirectoryLabel {font-weight:500; color:%3;}
QPushButton#searchNow {min-width:72px;}
QToolBar#navigationBar, QStatusBar {
    background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %9,stop:1 %2);
    border:0; border-top:1px solid %7; border-bottom:1px solid %7; spacing:4px; padding:4px 7px;
}
QToolBar::separator {width:1px; margin:4px 8px; background:%7;}
QStatusBar::item {border:0;}
QStatusBar QLabel {padding:2px 6px;}
QLabel#projectName, QHeaderView::section, QToolButton#replaceToggle {
    background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %9,stop:1 %2);
    color:%3; font-weight:600; padding:4px 7px; border:0; border-bottom:1px solid %7;
}
QLabel#projectName {padding:7px 10px;}
QHeaderView::section {border-right:1px solid %7; padding:3px 6px;}
QToolButton#replaceToggle {border:1px solid %7; border-radius:3px; padding:2px 5px; text-align:left;}
QToolButton#replaceToggle:hover, QToolButton#replaceToggle:checked {border-color:%5;}
QLineEdit, QComboBox {
    padding:4px 7px; border:1px solid %7; border-radius:4px; background:%1; color:%3;
    selection-background-color:%10; selection-color:%6;
}
QComboBox {padding-right:25px;}
QComboBox::drop-down {subcontrol-origin:padding; subcontrol-position:top right; width:22px; border:0; background:transparent;}
QComboBox::down-arrow {image:url(:/icons/arrow-%11.xpm); width:9px; height:5px;}
QComboBox QAbstractItemView {background:%1; color:%3; selection-background-color:%10; selection-color:%6; outline:0; border:1px solid %7;}
QComboBox QAbstractItemView::item {padding:4px 7px;}
QComboBox QAbstractItemView::item:selected, QComboBox QAbstractItemView::item:hover {background:%10; color:%6;}
QLineEdit:focus,QComboBox:focus,QComboBox:hover {border-color:%5;}
QPushButton {padding:4px 9px; border:1px solid %7; border-radius:4px; color:%3;
    background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %9,stop:1 %2);}
QToolBar QPushButton,QPushButton[panelControl=true],QToolButton[panelControl=true],QPushButton[editorAction=true] {
    padding:3px 6px; border:1px solid transparent; border-radius:3px; background:transparent;
}
QPushButton[panelControl=true],QToolButton[panelControl=true],QPushButton[editorAction=true] {padding:2px;}
QPushButton:hover,QPushButton:focus,QToolButton[panelControl=true]:hover,QToolBar QPushButton:hover,
QPushButton[panelControl=true]:hover,QPushButton[editorAction=true]:hover {border-color:%5; background:%8;}
QPushButton:pressed {background:%10; color:%6;}
QPushButton#replacePreview,QPushButton#searchNow,QPushButton#xrefSearch {
    border-color:%5; background:%10; color:%6; font-weight:600; padding:4px 14px;
}
QPushButton#searchNow:hover,QPushButton#xrefSearch:hover,QPushButton#replacePreview:hover {border-color:%3;}
QPushButton:disabled,QPushButton#replacePreview:disabled,QToolBar QPushButton:disabled {color:%4; background:transparent; border-color:transparent;}
QTreeView,QPlainTextEdit {border:1px solid %7; border-radius:2px; background:%1; alternate-background-color:%13; color:%3; outline:0;}
QTreeView#projectTree {border:0;}
QTreeView#searchResults::item {padding:2px 3px;}
QTreeView::item {padding:2px 3px;}
QTreeView#projectTree::item,QTreeView#symbolList::item {padding:3px 3px;}
QTreeView::item:hover {background:%8;}
QTreeView::item:selected,QTreeView::item:selected:!active {background:%10; color:%6;}
QTreeView#searchResults::item:has-children:!selected {background:%2;}
QCheckBox::indicator,QTreeView::indicator {width:14px;height:14px;border:1px solid %4;border-radius:3px;background:%1;}
QCheckBox::indicator:checked,QTreeView::indicator:checked {background:%10;border:1px solid %5;image:url(:/icons/check-%12.xpm);}
QTabWidget::pane {border:1px solid %7; background:%2; border-radius:2px;}
QTabWidget::tab-bar {left:1px;}
QTabBar {background:transparent;}
QTabBar::tab {padding:5px 10px; margin-right:2px; color:%3;
    border:1px solid %7; border-top-left-radius:4px; border-top-right-radius:4px;
    background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %9,stop:1 %2);}
QTabBar::tab:hover {background:%8;}
QTabBar::tab:selected {
    background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %14,stop:1 %10);
    color:%6; border-color:%5;
}
QSplitter::handle {background:%1; width:5px; height:5px;}
QSplitter::handle:hover {background:%5;}
QMenuBar {background:%2; color:%3;}
QMenuBar::item {padding:5px 11px; background:transparent; color:%3;}
QMenuBar::item:selected,QMenuBar::item:pressed,QMenu::item:selected {background:%10; color:%6;}
QMenu {background:%2; color:%3; border:1px solid %7;}
QMenu::item {padding:6px 24px;}
QMenu::item:disabled {color:%4;}
QProgressBar {border:0; background:%1; border-radius:3px; text-align:center;}
QProgressBar::chunk {background:%10;}
QToolTip {color:%3; background:%1; border:1px solid %7; padding:3px;}
)QSS")
            .arg(background.name(), panel.name(), foreground.name(), muted.name(), accent.name(),
                 selected.name(), edge.name(), hovered.name(), raised.name(), active.name(),
                 dark ? QStringLiteral("light") : QStringLiteral("dark"),
                 selected == Qt::black ? QStringLiteral("dark") : QStringLiteral("light"),
                 stripe.name(), gradientTop.name()));
    auto creditColor = accent;
    if (contrast(creditColor, panel) < 4.5)
        creditColor = foreground;
    for (auto widget : app.allWidgets()) {
        if (auto button = qobject_cast<QAbstractButton *>(widget);
            button && button->property("panelControl").toBool())
            setPanelIcon(button, button->property("panelAction").toString());
        if (widget->objectName() == QStringLiteral("authorCredit"))
            widget->setStyleSheet(
                QStringLiteral("QPushButton {background:transparent; border:1px solid transparent; "
                               "border-radius:0; padding:1px 12px 1px 6px; color:%1;} "
                               "QPushButton:hover,QPushButton:focus {border-bottom:1px solid %1;}")
                    .arg(creditColor.name()));
    }
}
