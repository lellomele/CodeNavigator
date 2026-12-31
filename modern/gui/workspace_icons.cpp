#include "workspace_icons.h"
#include "window.h"

QIcon workspaceIcon(Glyph glyph, const Theme &t) {
    QPixmap pix(48, 48);
    pix.setDevicePixelRatio(2);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = t.background.lightness() < 128;
    const auto ink = t.foreground;
    const QColor gold(dark ? "#ffcb68" : "#915416");
    auto pen = [&](QColor c, double w = 1.8) {
        p.setPen(QPen(c, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    };
    pen(ink);
    auto line = [&](int a, int b, int x, int y) { p.drawLine(a, b, x, y); };
    switch (glyph) {
    case Glyph::Folder:
    case Glyph::Files: {
        pen(dark ? QColor("#ffe5ac") : QColor("#875827"), 1.4);
        p.setBrush(dark ? QColor("#bf8438") : QColor("#d69841"));
        p.drawPolygon(QPolygon{{2, 5}, {9, 5}, {11, 7}, {21, 7}, {21, 19}, {2, 19}});
        QLinearGradient fill(0, 9, 0, 20);
        fill.setColorAt(0, QColor("#ffda85"));
        fill.setColorAt(1, QColor("#e9a23c"));
        p.setBrush(fill);
        p.drawPolygon(QPolygon{{2, 19}, {4, 9}, {22, 9}, {20, 19}});
        if (glyph == Glyph::Files) {
            for (int i : {4, 2}) {
                pen(i == 4 ? t.panel : ink, i);
                line(13, 17, 23, 17);
                line(18, 12, 18, 22);
            }
        }
        break;
    }
    case Glyph::File:
        pen(ink, 1.6);
        p.drawPolygon(QPolygon{{5, 3}, {14, 3}, {19, 8}, {19, 21}, {5, 21}});
        line(14, 3, 14, 8);
        line(14, 8, 19, 8);
        line(8, 12, 16, 12);
        line(8, 16, 14, 16);
        break;
    case Glyph::Search:
        p.drawEllipse(QRectF(3, 3, 13, 13));
        pen(ink, 2.4);
        line(15, 15, 21, 21);
        break;
    case Glyph::Database:
        p.drawEllipse(QRectF(4, 3, 16, 6));
        for (int y : {9, 15})
            p.drawArc(QRectF(4, y, 16, 6), 180 * 16, 180 * 16);
        line(4, 6, 4, 18);
        line(20, 6, 20, 18);
        break;
    case Glyph::Refresh:
        pen(t.accent, 2.3);
        for (int i = 0; i < 2; ++i) {
            p.drawArc(QRectF(3, 3, 18, 18), 24 * 16, 145 * 16);
            line(15, 8, 20, 8);
            line(20, 8, 20, 3);
            p.translate(24, 24);
            p.rotate(180);
        }
        break;
    case Glyph::Stop:
        pen(dark ? QColor("#ffab98") : QColor("#9f3830"));
        p.drawRoundedRect(QRectF(5, 5, 14, 14), 2, 2);
        break;
    case Glyph::Symbol:
        p.drawRect(9, 3, 6, 5);
        line(12, 8, 12, 16);
        line(4, 12, 20, 12);
        for (int x : {4, 12, 20}) {
            line(x, 12, x, 16);
            p.drawRect(x - 2, 16, 4, 5);
        }
        break;
    case Glyph::Reference:
        p.drawArc(QRectF(4, 7, 12, 16), 90 * 16, 90 * 16);
        line(10, 7, 20, 7);
        line(16, 3, 20, 7);
        line(16, 11, 20, 7);
        line(4, 15, 4, 20);
        break;
    case Glyph::Warning:
        pen(gold);
        p.drawPolygon(QPolygon{{12, 3}, {22, 20}, {2, 20}});
        line(12, 9, 12, 13);
        p.drawPoint(12, 16);
        break;
    case Glyph::Edit:
        pen(gold);
        p.drawPolygon(QPolygon{{3, 21}, {5, 15}, {17, 3}, {21, 7}, {9, 19}});
        line(14, 6, 18, 10);
        break;
    case Glyph::External:
        p.drawPolyline(QPolygon{{10, 5}, {4, 5}, {4, 20}, {19, 20}, {19, 14}});
        line(11, 13, 21, 3);
        line(14, 3, 21, 3);
        line(21, 3, 21, 10);
        break;
    case Glyph::Save:
        pen(t.accent);
        p.drawPolygon(QPolygon{{4, 3}, {17, 3}, {21, 7}, {21, 21}, {4, 21}});
        p.drawRect(8, 3, 8, 6);
        p.drawRect(8, 14, 9, 7);
        break;
    }
    p.end();
    QIcon result(pix);
    result.addPixmap(pix, QIcon::Selected);
    if (!dark && glyph != Glyph::Folder && glyph != Glyph::Files) {
        QPainter tint(&pix);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(QRect(0, 0, 24, 24), Qt::white);
        tint.end();
        result.addPixmap(pix, QIcon::Selected);
        result.addPixmap(pix, QIcon::Normal, QIcon::On);
    }
    return result;
}

void Window::refreshIcons() {
    const auto folder = workspaceIcon(Glyph::Folder, theme);
    const auto file = workspaceIcon(Glyph::File, theme);
    projectFileFilter->setIcons(folder, file);
    tree->viewport()->update();
    projectTabs->setTabIcon(0, folder);
    projectTabs->setTabIcon(1, workspaceIcon(Glyph::Symbol, theme));
    for (int i = 0; i < tabs->count(); ++i)
        tabs->setTabIcon(i, file);
    toolTabs->setTabIcon(0, workspaceIcon(Glyph::Search, theme));
    toolTabs->setTabIcon(1, workspaceIcon(Glyph::Reference, theme));
    toolTabs->setTabIcon(2, workspaceIcon(Glyph::Warning, theme));
    const QHash<QString, Glyph> icons{{QStringLiteral("openProject"), Glyph::Folder},
                                      {QStringLiteral("fileTypes"), Glyph::Files},
                                      {QStringLiteral("updateIndex"), Glyph::Refresh},
                                      {QStringLiteral("rebuildIndex"), Glyph::Database},
                                      {QStringLiteral("cancelOperation"), Glyph::Stop},
                                      {QStringLiteral("findCode"), Glyph::Search},
                                      {QStringLiteral("goToSymbol"), Glyph::Symbol},
                                      {QStringLiteral("editFile"), Glyph::Edit},
                                      {QStringLiteral("externalEditor"), Glyph::External},
                                      {QStringLiteral("saveFile"), Glyph::Save},
                                      {QStringLiteral("resetSearchDirectory"), Glyph::Folder},
                                      {QStringLiteral("searchNow"), Glyph::Search},
                                      {QStringLiteral("openMatchedFiles"), Glyph::File},
                                      {QStringLiteral("openFolder"), Glyph::Folder}};
    for (auto b : findChildren<QPushButton *>()) {
        auto it = icons.constFind(b->objectName());
        if (it != icons.cend()) {
            auto icon = workspaceIcon(it.value(), theme);
            if (b->objectName() == QStringLiteral("searchNow"))
                icon = QIcon(icon.pixmap(QSize(20, 20), QIcon::Selected));
            b->setIcon(icon);
        }
    }
}
