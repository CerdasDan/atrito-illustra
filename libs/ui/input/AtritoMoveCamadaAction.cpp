/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoMoveCamadaAction.h"

#include "atrito/AtritoJanela.h"
#include "kis_canvas2.h"
#include "kis_coordinates_converter.h"
#include "kis_input_manager.h"
#include "tool/strokes/move_stroke_strategy.h"

#include <KisViewManager.h>
#include <kis_image.h>
#include <kis_node.h>

#include <QApplication>
#include <QEvent>

AtritoMoveCamadaAction::AtritoMoveCamadaAction()
    : KisAbstractInputAction("Atrito Move Layer")
{
    setName(QStringLiteral("Mover a camada"));
    setDescription(QStringLiteral("Arrasta o desenho da camada em uso."));
    QHash<QString, int> modos;
    modos.insert(QStringLiteral("Mover a camada"), 0);
    setShortcutIndexes(modos);
}

QPointF AtritoMoveCamadaAction::naPagina(const QEvent *event)
{
    return inputManager()->canvas()->coordinatesConverter()->widgetToImage(eventPosF(event));
}

void AtritoMoveCamadaAction::activate(int) { QApplication::setOverrideCursor(Qt::SizeAllCursor); }
void AtritoMoveCamadaAction::deactivate(int) { QApplication::restoreOverrideCursor(); }

void AtritoMoveCamadaAction::begin(int shortcut, QEvent *event)
{
    KisAbstractInputAction::begin(shortcut, event);
    m_traco.clear();
    m_andou = false;
    KisCanvas2 *tela = inputManager()->canvas();
    if (!event || !tela || !tela->viewManager()) return;
    KisNodeSP no = tela->viewManager()->activeNode();
    if (!no) return;
    if (!no->isEditable(true)) {
        if (AtritoJanela *j = AtritoJanela::instancia()) j->avisa(QStringLiteral("Esta camada está travada ou escondida"));
        return;
    }
    m_imagem = tela->image();
    m_inicio = naPagina(event);
}

void AtritoMoveCamadaAction::inputEvent(QEvent *event)
{
    if (!event || !m_imagem) return;
    if (event->type() != QEvent::MouseMove && event->type() != QEvent::TabletMove) return;
    const QPoint anda = (naPagina(event) - m_inicio).toPoint();
    if (!m_andou) {
        if (anda.isNull()) return;
        // só começa quando arrasta de verdade: um clique com Ctrl não entra no desfazer
        KisNodeSP no = inputManager()->canvas()->viewManager()->activeNode();
        KisImageSP img = m_imagem.toStrongRef();
        if (!no || !img) return;
        m_traco = img->startStroke(new MoveStrokeStrategy(KisNodeList {no}, img.data(), img.data()));
        m_andou = true;
    }
    if (KisImageSP img = m_imagem.toStrongRef()) img->addJob(m_traco, new MoveStrokeStrategy::Data(anda));
}

void AtritoMoveCamadaAction::end(QEvent *event)
{
    if (m_andou) {
        if (KisImageSP img = m_imagem.toStrongRef()) img->endStroke(m_traco);
    }
    m_traco.clear();
    m_andou = false;
    m_imagem = nullptr;
    KisAbstractInputAction::end(event);
}
