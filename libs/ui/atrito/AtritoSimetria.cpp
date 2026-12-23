/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoSimetria.h"
#include "AtritoEstado.h"

#include <KisDocument.h>
#include <KisView.h>
#include <kis_canvas2.h>
#include <kis_coordinates_converter.h>
#include <kis_image.h>

#include <QLineF>
#include <QPainter>
#include <QVariantList>
#include <cmath>

static const char *propriedade = "atritoSimetria";

namespace AtritoSimetria
{

Eixo daPagina(const KisDocument *doc)
{
    Eixo e;
    const QVariantList l = doc ? doc->property(propriedade).toList() : QVariantList();
    if (l.size() == 3) {
        e.a = l[0].toPointF();
        e.b = l[1].toPointF();
        e.lados = l[2].toInt();
    }
    return e;
}

void poe(KisDocument *doc, const Eixo &e)
{
    if (doc) doc->setProperty(propriedade, e.lados ? QVariant(QVariantList {e.a, e.b, e.lados}) : QVariant());
}

QVector<QTransform> repeticoes(const Eixo &e)
{
    QVector<QTransform> l {QTransform()};
    if (!e.lados) return l;
    const double inclina = std::atan2(e.b.y() - e.a.y(), e.b.x() - e.a.x()) * 180 / M_PI;
    const int voltas = qMax(1, e.lados / 2);
    for (int i = 0; i < voltas; i++) {
        QTransform gira;
        gira.translate(e.a.x(), e.a.y());
        gira.rotate(i * 360.0 / voltas);
        QTransform espelha = gira;
        if (i) {
            gira.translate(-e.a.x(), -e.a.y());
            l << gira;
        }
        espelha.rotate(inclina);
        espelha.scale(1, -1);
        espelha.rotate(-inclina);
        espelha.translate(-e.a.x(), -e.a.y());
        l << espelha;
    }
    return l;
}

void mostraNa(KisView *vista)
{
    if (!vista || !vista->canvasBase() || vista->canvasBase()->decoration(QStringLiteral("atrito-eixos"))) return;
    KisCanvasDecorationSP d(new AtritoEixos(vista));
    vista->canvasBase()->addDecoration(d);
    d->setVisible(true);
}

}

AtritoEixos::AtritoEixos(QPointer<KisView> vista)
    : KisCanvasDecoration(QStringLiteral("atrito-eixos"), vista)
{
}

void AtritoEixos::drawDecoration(QPainter &gc, const QRectF &, const KisCoordinatesConverter *conversor, KisCanvas2 *)
{
    if (!view() || !AtritoEstado::instance()->mostraReguas()) return;
    const AtritoSimetria::Eixo e = AtritoSimetria::daPagina(view()->document());
    if (!e.lados) return;
    const QRect folha = view()->document()->image()->bounds();
    const double longe = 2.0 * (folha.width() + folha.height());
    const double inclina = std::atan2(e.b.y() - e.a.y(), e.b.x() - e.a.x());
    const int voltas = qMax(1, e.lados / 2);

    gc.save();
    gc.setTransform(QTransform());
    gc.setRenderHint(QPainter::Antialiasing);
    QPen caneta(QColor(194, 24, 143, 210), 1.6, Qt::CustomDashLine);
    caneta.setDashPattern({9, 4});
    gc.setPen(caneta);
    for (int i = 0; i < voltas; i++) {
        const double g = inclina + i * M_PI / voltas;
        const QPointF d(std::cos(g) * longe, std::sin(g) * longe);
        gc.drawLine(conversor->imageToWidget(QPointF(e.a - d)), conversor->imageToWidget(QPointF(e.a + d)));
    }
    gc.restore();
}
