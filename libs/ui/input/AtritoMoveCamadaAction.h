/*
 * Atrito Illustra: segurar Ctrl e arrastar move o desenho da camada, como no Clip Studio.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOMOVECAMADAACTION_H
#define ATRITOMOVECAMADAACTION_H

#include "kis_abstract_input_action.h"

#include <kis_types.h>
#include <QPointF>
#include <QWeakPointer>

class AtritoMoveCamadaAction : public KisAbstractInputAction
{
public:
    AtritoMoveCamadaAction();

    int priority() const override { return 8; }
    void activate(int shortcut) override;
    void deactivate(int shortcut) override;
    void begin(int shortcut, QEvent *event) override;
    void end(QEvent *event) override;
    void inputEvent(QEvent *event) override;

private:
    QPointF naPagina(const QEvent *event);

    KisImageWSP m_imagem;
    KisStrokeId m_traco;
    QPointF m_inicio;
    bool m_andou {false};
};

#endif
