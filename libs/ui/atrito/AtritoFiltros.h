/*
 * Atrito Illustra: os filtros do dia a dia, com poucos controles e o resultado aparecendo na página.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOFILTROS_H
#define ATRITOFILTROS_H

#include <QList>
#include <QString>

class AtritoJanela;

namespace AtritoFiltros
{
struct Controle { QString k, nome; int min, max, v; QString un; };
struct Filtro { QString id, nome, busca; QList<Controle> controles; };
const QList<Filtro> &lista();
void abre(AtritoJanela *janela, const QString &id);
}

#endif
