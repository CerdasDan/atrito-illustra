/*
 * Atrito Illustra: a tela de Configurações do Krita sem as opções que aqui não mudam nada,
 * mais uma página com as opções da nossa janela.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOCONFIGURACOES_H
#define ATRITOCONFIGURACOES_H

#include <QObject>

class KPageDialog;
class KPageWidgetItem;
class QWidget;

namespace AtritoConfiguracoes
{
/// A página do Illustra, a primeira da lista. As escolhas valem quando a tela é aceita
void poePagina(KPageDialog *tela, KPageWidgetItem *antesDe);
/// Esconde o que mexe em peças do Krita que o Illustra não usa. As opções continuam existindo, só não aparecem
void escondeSobras(QWidget *geral, QWidget *exibicao);
/// Páginas inteiras que não mudam nada aqui: a roda antiga do Krita, a paleta que saltava no botão direito e o modo só tela
bool paginaSemEfeito(const QString &id);
}

#endif
