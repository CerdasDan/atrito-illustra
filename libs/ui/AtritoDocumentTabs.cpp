/*
 * Atrito Illustra: a aba do documento como a barra da janela do Atrito Studio.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoDocumentTabs.h"

#include <AtritoLook.h>

#include <QEvent>
#include <QMdiArea>
#include <QPainter>
#include <QTabBar>
#include <QVariant>

AtritoDocumentTabs::AtritoDocumentTabs(QObject *parent)
    : QObject(parent)
{
}

void AtritoDocumentTabs::install(QMdiArea *area)
{
    if (!area) return;
    for (QTabBar *bar : area->findChildren<QTabBar *>()) {
        if (bar->property("atritoDocumentTabs").toBool()) continue;
        bar->setProperty("atritoDocumentTabs", true);
        bar->installEventFilter(new AtritoDocumentTabs(bar));
        bar->update();
    }
}

bool AtritoDocumentTabs::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::Paint || !AtritoLook::active()) {
        return QObject::eventFilter(watched, event);
    }
    QTabBar *bar = qobject_cast<QTabBar *>(watched);
    if (!bar) return false;

    const AtritoLook::Colors &c = AtritoLook::colors();
    QPainter p(bar);
    p.fillRect(bar->rect(), c.body);
    QFont title(QStringLiteral("Boldonse"));
    title.setPixelSize(11);
    const QFontMetrics fm(title);

    for (int i = 0; i < bar->count(); ++i) {
        const QRect tab = bar->tabRect(i);
        const bool current = i == bar->currentIndex();
        // o botão de fechar fica por cima; o texto e as listras ficam fora dele
        QRect inner = tab.adjusted(8, 0, -8, -1);
        if (QWidget *close = bar->tabButton(i, QTabBar::RightSide)) {
            inner.setRight(qMin(inner.right(), close->geometry().left() - 6));
        }
        if (QWidget *left = bar->tabButton(i, QTabBar::LeftSide)) {
            inner.setLeft(qMax(inner.left(), left->geometry().right() + 6));
        }

        if (current) {
            p.fillRect(tab, c.title);
        } else {
            AtritoLook::drawRaised(p, tab, c.body);
        }
        p.fillRect(tab.left(), tab.bottom(), tab.width(), 1, c.outline);

        const QString text = fm.elidedText(QString(bar->tabText(i)).remove(QLatin1Char('&')), Qt::ElideMiddle, qMax(0, inner.width() - 24));
        const int textWidth = fm.horizontalAdvance(text);
        const int textLeft = inner.left() + (inner.width() - textWidth) / 2;
        const QColor ink = current ? QColor(Qt::white) : c.ink;
        if (current) {
            // listras brancas dos dois lados do nome, numa faixa de 13 px
            const int bandTop = tab.top() + (tab.height() - 13) / 2;
            AtritoLook::drawStripes(p, QRect(inner.left(), bandTop, qMax(0, textLeft - 8 - inner.left()), 13), Qt::white);
            const int rightStart = textLeft + textWidth + 8;
            AtritoLook::drawStripes(p, QRect(rightStart, bandTop, qMax(0, inner.right() - rightStart), 13), Qt::white);
        }
        p.setFont(title);
        p.setPen(ink);
        p.drawText(QRect(textLeft, tab.top(), textWidth + 1, tab.height()), Qt::AlignCenter | Qt::TextSingleLine, text);
    }
    return true;   // a aba já foi pintada; o estilo do Krita não pinta por cima
}
