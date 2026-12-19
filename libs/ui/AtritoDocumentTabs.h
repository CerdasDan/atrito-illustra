/*
 * Atrito Illustra: a aba do documento como a barra da janela do Atrito Studio:
 * cinza escuro, listras brancas e o nome do arquivo no meio, em Boldonse.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITODOCUMENTTABS_H
#define ATRITODOCUMENTTABS_H

#include <QObject>

class QMdiArea;

class AtritoDocumentTabs : public QObject
{
    Q_OBJECT
public:
    /// Pinta as abas de documento da área (se houver) no estilo do Atrito; pode ser chamado várias vezes
    static void install(QMdiArea *area);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    explicit AtritoDocumentTabs(QObject *parent);
};

#endif // ATRITODOCUMENTTABS_H
