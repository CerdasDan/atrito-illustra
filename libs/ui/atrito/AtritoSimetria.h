/*
 * Atrito Illustra: a régua de simetria. O eixo pode ficar em qualquer ângulo e o desenho se repete
 * em 2, 4, 6, 8 ou 12 lados. Vale para os pincéis; o eixo é da página, não vai no arquivo.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOSIMETRIA_H
#define ATRITOSIMETRIA_H

#include <canvas/kis_canvas_decoration.h>
#include <kritaui_export.h>

#include <QPointF>
#include <QTransform>
#include <QVector>

class KisDocument;
class KisView;

namespace AtritoSimetria
{
struct Eixo {
    QPointF a, b;    // em pixels da página
    int lados {0};   // 0: sem simetria
};

KRITAUI_EXPORT Eixo daPagina(const KisDocument *doc);
KRITAUI_EXPORT void poe(KisDocument *doc, const Eixo &e);
/// Onde cada traço se repete, contando o original
KRITAUI_EXPORT QVector<QTransform> repeticoes(const Eixo &e);
/// Mostra o eixo em cima desta página
KRITAUI_EXPORT void mostraNa(KisView *vista);
}

class AtritoEixos : public KisCanvasDecoration
{
    Q_OBJECT
public:
    explicit AtritoEixos(QPointer<KisView> vista);
protected:
    void drawDecoration(QPainter &gc, const QRectF &area, const KisCoordinatesConverter *conversor, KisCanvas2 *tela) override;
};

#endif
