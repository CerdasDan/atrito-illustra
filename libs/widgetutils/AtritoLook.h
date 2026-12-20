/*
 * Atrito Illustra: o visual do Atrito Studio (paint japonês dos anos 90) no Krita.
 * Cores e desenhos vêm de atritowidgets e gutil do Atrito Studio (0.8.3).
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOLOOK_H
#define ATRITOLOOK_H

#include "kritawidgetutils_export.h"

#include <QBrush>
#include <QColor>
#include <QIcon>
#include <QRect>
#include <QString>

class QPainter;
class QWidget;

namespace AtritoLook
{

struct Colors {
    QColor body, ink, light, shade, well, note, outline, active, title, titleLight,
        titleShade, desk1, desk2, stage, off, line, hover;
};

/// O amarelo do Atrito: só em pequenos detalhes, sempre sobre preto
inline QColor yellow() { return QColor(0xed, 0xff, 0x00); }

/// Um tema Atrito (Cinza ou Grafite) está em uso
KRITAWIDGETUTILS_EXPORT bool active();
/// O tema em uso é o Atrito Grafite
KRITAWIDGETUTILS_EXPORT bool graphite();
/// As cores do tema Atrito em uso (Cinza quando nenhum Atrito está em uso)
KRITAWIDGETUTILS_EXPORT const Colors &colors();

/// Aplica (ou tira) a folha de estilo dos relevos conforme o tema em uso
KRITAWIDGETUTILS_EXPORT void applyStyleSheet();

/// O xadrez de 2 px atrás dos painéis
KRITAWIDGETUTILS_EXPORT QBrush deskBrush();
/// Preenche o retângulo com a mesa, alinhada à janela
KRITAWIDGETUTILS_EXPORT void drawDesk(QPainter &p, const QWidget *widget, const QRect &rect);
/// Um painel, como janela: contorno e relevo
KRITAWIDGETUTILS_EXPORT void drawWindow(QPainter &p, const QRect &rect);
/// Relevo para fora, com os cantos em degrau
KRITAWIDGETUTILS_EXPORT void drawRaised(QPainter &p, const QRect &rect, const QColor &fill);
/// Apertado: preto
KRITAWIDGETUTILS_EXPORT void drawPressed(QPainter &p, const QRect &rect);
/// Mostra que algo está ligado
KRITAWIDGETUTILS_EXPORT void drawLamp(QPainter &p, const QPoint &center);
/// Listras de 1 px a cada 3 px, numa faixa de 13 px de altura
KRITAWIDGETUTILS_EXPORT void drawStripes(QPainter &p, const QRect &rect, const QColor &color);

/// O ícone redesenhado em pixels, sem suavizar, como no Atrito Studio
KRITAWIDGETUTILS_EXPORT QIcon pixelIcon(const QIcon &icon);

/// O ícone próprio do Atrito que substitui o ícone do Krita com esse nome (vazio se não houver)
KRITAWIDGETUTILS_EXPORT QIcon atritoIcon(const QString &kritaName);

} // namespace AtritoLook

#endif // ATRITOLOOK_H
