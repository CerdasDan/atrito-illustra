/*
 * Atrito Illustra: o visual do Atrito Studio (paint japonês dos anos 90) no Krita.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoLook.h"
#include "AtritoIcons.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <QApplication>
#include <QFile>
#include <QIconEngine>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QVariant>
#include <QWidget>

namespace AtritoLook
{

static QString schemePath()
{
    const QString path = qApp ? qApp->property("KDE_COLOR_SCHEME_PATH").toString() : QString();
    if (!path.isEmpty()) return path;
    // Antes de o tema ser aplicado (painéis criados no início), vale o tema escolhido na configuração
    const QString theme = KConfigGroup(KSharedConfig::openConfig(), "theme").readEntry("Theme", "Atrito Cinza");
    if (theme == QLatin1String("Atrito Grafite")) return QStringLiteral("AtritoGrafite.colors");
    if (theme == QLatin1String("Atrito Cinza")) return QStringLiteral("AtritoCinza.colors");
    return QString();
}

bool active()
{
    return schemePath().contains(QLatin1String("Atrito"));
}

bool graphite()
{
    return schemePath().contains(QLatin1String("AtritoGrafite"));
}

const Colors &colors()
{
    // Os mesmos valores de atritoLook() do Atrito Studio (gutil.cpp)
    static const Colors gray = {
        "#cfcfcf", "#111111", "#f7f7f7", "#878787", "#ffffff", "#4a4a4a",
        "#111111", "#1a1a1a", "#4d4d4d", "#828282", "#242424", "#8f8f8f",
        "#848484", "#a6a6a6", "#767676", "#b5b5b5", "#e2e2e2"};
    static const Colors graphiteColors = {
        "#353535", "#f2f2f2", "#5f5f5f", "#181818", "#1f1f1f", "#bdbdbd",
        "#0d0d0d", "#0a0a0a", "#5a5a5a", "#858585", "#2e2e2e", "#1d1d1d",
        "#232323", "#262626", "#808080", "#4a4a4a", "#454545"};
    return graphite() ? graphiteColors : gray;
}

void applyStyleSheet()
{
    static QString applied;
    QString sheet;
    if (active()) {
        QFile file(graphite() ? QStringLiteral(":/atrito/qss/grafite.qss")
                              : QStringLiteral(":/atrito/qss/cinza.qss"));
        if (file.open(QIODevice::ReadOnly)) {
            sheet = QString::fromUtf8(file.readAll());
        }
    }
    // Só mexe na folha de estilo que o próprio Atrito pôs
    if (sheet == applied) return;
    if (sheet.isEmpty() && qApp->styleSheet() != applied) {
        applied.clear();
        return;
    }
    applied = sheet;
    qApp->setStyleSheet(sheet);
}

QBrush deskBrush()
{
    const Colors &c = colors();
    QImage tile(4, 4, QImage::Format_RGB32);
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            tile.setPixelColor(x, y, (x / 2 + y / 2) % 2 ? c.desk1 : c.desk2);
        }
    }
    return QBrush(tile);
}

void drawDesk(QPainter &p, const QWidget *widget, const QRect &rect)
{
    p.save();
    p.setBrushOrigin(-widget->mapTo(widget->window(), QPoint(0, 0)));
    p.fillRect(rect, deskBrush());
    p.restore();
}

void drawWindow(QPainter &p, const QRect &r)
{
    const Colors &c = colors();
    p.fillRect(r, c.outline);
    p.fillRect(r.adjusted(1, 1, -1, -1), c.shade);
    p.fillRect(r.adjusted(1, 1, -2, -2), c.light);
    p.fillRect(r.adjusted(2, 2, -2, -2), c.body);
}

void drawRaised(QPainter &p, const QRect &r, const QColor &fill)
{
    const Colors &c = colors();
    p.fillRect(r, c.outline);
    p.fillRect(r.adjusted(1, 1, -1, -1), c.shade);
    // os cantos são cortados em degrau, como a luz que vem de cima à esquerda
    for (int i = 0; i < 2; i++) {
        const QRect a = r.adjusted(1 + i, 1 + i, -2 - i, -2 - i);
        p.fillRect(a.left(), a.top(), a.width(), 1, c.light);
        p.fillRect(a.left(), a.top(), 1, a.height(), c.light);
    }
    p.fillRect(r.adjusted(3, 3, -3, -3), fill);
}

void drawPressed(QPainter &p, const QRect &r)
{
    p.fillRect(r, Qt::black);
    p.fillRect(r.adjusted(1, 1, -1, -1), colors().active);
}

void drawLamp(QPainter &p, const QPoint &center)
{
    p.fillRect(center.x() - 3, center.y() - 3, 7, 7, yellow());
}

void drawStripes(QPainter &p, const QRect &rect, const QColor &color)
{
    const int top = rect.top() + (rect.height() - 13) / 2;
    for (int y = top; y < top + 13; y += 3) {
        p.fillRect(rect.left(), y, rect.width(), 1, color);
    }
}

//-----------------------------------------------------------------------------
// Ícones em pixel: o ícone é desenhado numa grade pequena, cada ponto fica cheio
// ou vazio, e a grade é ampliada sem suavizar (como pixelIcon() do Atrito Studio)

class PixelIconEngine : public QIconEngine
{
public:
    explicit PixelIconEngine(const QIcon &source) : m_source(source) {}

    QIconEngine *clone() const override { return new PixelIconEngine(m_source); }

    QSize actualSize(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return m_source.actualSize(size, mode, state);
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        if (size.isEmpty()) return QPixmap();
        const int side = qMin(size.width(), size.height());
        // até 24 px, um ponto por pixel; acima disso, pontos de 2 px
        const int grid = side <= 24 ? side : (side + 1) / 2;
        QImage image = m_source.pixmap(QSize(grid, grid), mode, state).toImage()
                           .convertToFormat(QImage::Format_ARGB32);
        if (image.isNull()) return QPixmap();
        if (image.width() != grid || image.height() != grid) {
            image = image.scaled(grid, grid, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                        .convertToFormat(QImage::Format_ARGB32);
        }
        for (int y = 0; y < image.height(); y++) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); x++) {
                const QRgb px = line[x];
                const int a = qAlpha(px);
                if (a > 115) {
                    // desfaz a pré-multiplicação de borda e deixa o ponto cheio
                    line[x] = qRgba(qRed(px), qGreen(px), qBlue(px), 255);
                } else {
                    line[x] = qRgba(0, 0, 0, 0);
                }
            }
        }
        // ligado ou selecionado (fundo preto): no Cinza, os ícones escuros ficam brancos
        if ((state == QIcon::On || mode == QIcon::Selected) && !graphite()) {
            for (int y = 0; y < image.height(); y++) {
                QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
                for (int x = 0; x < image.width(); x++) {
                    if (qAlpha(line[x])) line[x] = qRgba(255, 255, 255, 255);
                }
            }
        }
        const QImage scaled = image.scaled(image.width() * side / grid, image.height() * side / grid,
                                           Qt::IgnoreAspectRatio, Qt::FastTransformation);
        QPixmap result(size);
        result.fill(Qt::transparent);
        QPainter p(&result);
        p.drawImage((size.width() - scaled.width()) / 2, (size.height() - scaled.height()) / 2, scaled);
        return result;
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        const QSize pixelSize(qRound(rect.width() * dpr), qRound(rect.height() * dpr));
        QPixmap pm = pixmap(pixelSize, mode, state);
        pm.setDevicePixelRatio(dpr);
        painter->drawPixmap(rect.topLeft(), pm);
    }

private:
    QIcon m_source;
};

QIcon pixelIcon(const QIcon &icon)
{
    if (icon.isNull()) return icon;
    return QIcon(new PixelIconEngine(icon));
}

//-----------------------------------------------------------------------------
// Ícones próprios (AtritoIcons.h): cada ponto da grade de 12 × 12 vira um quadrado
// cheio, ampliado por um número inteiro, na cor da tinta do tema

class BitmapIconEngine : public QIconEngine
{
public:
    explicit BitmapIconEngine(const char *const *rows) : m_rows(rows) {}

    QIconEngine *clone() const override { return new BitmapIconEngine(m_rows); }

    QSize actualSize(const QSize &size, QIcon::Mode, QIcon::State) override { return size; }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap result(size);
        result.fill(Qt::transparent);
        if (size.isEmpty()) return result;
        QPainter p(&result);
        draw(p, QRect(QPoint(0, 0), size), mode, state);
        return result;
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        draw(*painter, rect, mode, state);
    }

private:
    void draw(QPainter &p, const QRect &rect, QIcon::Mode mode, QIcon::State state) const
    {
        const int side = qMin(rect.width(), rect.height());
        const int scale = qMax(1, side / 12);
        const int drawn = 12 * scale;
        const int left = rect.left() + (rect.width() - drawn) / 2;
        const int top = rect.top() + (rect.height() - drawn) / 2;

        const Colors &c = colors();
        QColor ink = c.ink;
        // ligado ou selecionado (fundo preto): no Cinza o ícone fica branco
        if ((state == QIcon::On || mode == QIcon::Selected) && !graphite()) ink = Qt::white;
        if (mode == QIcon::Disabled) ink.setAlpha(90);

        p.save();
        p.setRenderHint(QPainter::Antialiasing, false);
        for (int y = 0; y < 12; ++y) {
            const char *row = m_rows[y];
            for (int x = 0; x < 12 && row[x]; ++x) {
                if (row[x] == '#') p.fillRect(left + x * scale, top + y * scale, scale, scale, ink);
            }
        }
        p.restore();
    }

    const char *const *m_rows;
};

QIcon atritoIcon(const QString &kritaName)
{
    const QByteArray wanted = kritaName.toLatin1();
    const char *atritoName = nullptr;
    for (const AtritoIcons::Alias &alias : AtritoIcons::aliases) {
        if (wanted == alias.kritaName) { atritoName = alias.atritoName; break; }
    }
    if (!atritoName) {
        // o nome pode já ser um dos nossos (atrito_pincel)
        if (!wanted.startsWith("atrito_")) return QIcon();
        atritoName = wanted.constData() + 7;
    }
    for (const AtritoIcons::Bitmap &bitmap : AtritoIcons::bitmaps) {
        if (qstrcmp(bitmap.name, atritoName) == 0) return QIcon(new BitmapIconEngine(bitmap.rows));
    }
    return QIcon();
}

} // namespace AtritoLook
