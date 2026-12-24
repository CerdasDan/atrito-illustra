/*
 * Atrito Illustra: a janela do app. O Krita fica embaixo, só como motor;
 * o que aparece na tela (menus, abas, ferramentas, ajustes e painéis) é nosso.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOJANELA_H
#define ATRITOJANELA_H

#include "kritaui_export.h"

#include <KisMainWindow.h>
#include <QHash>
#include <QPointer>
#include <QWidget>
#include <functional>

class AtritoInicio;
class AtritoMisturador;
class AtritoMotor;
class AtritoTira;

class QAction;
class QLabel;
class QStackedLayout;
class QTimer;
class QVBoxLayout;

namespace Atrito
{
class Barra;
class Botao;
class Lista;
class Painel;
class Rolagem;
class Rotulo;
}

struct AtritoComando {
    QString id, nome, tecla, icone, busca;
    std::function<void()> faz;
    std::function<bool()> ligado;
    QString motor;   // o comando do Krita por trás, quando há um
};

class KRITAUI_EXPORT AtritoJanela : public QWidget
{
    Q_OBJECT
public:
    AtritoJanela(KisMainWindow *janela, QWidget *palco);

    static AtritoJanela *instancia();
    static void semAbas(class QMdiArea *area);

    AtritoMotor *motor() const { return m_motor; }
    void avisa(const QString &texto);
    void roda(const QString &comando);
    QString nomeDoArquivo(class KisDocument *d) const;
    void abreInicio();
    void fechaInicio();
    bool noInicio() const;
    void setSoTela(bool v);
    bool soTela() const { return m_soTela; }

    /// Uma janela nossa por cima do app. O conteúdo passa a ser dela
    QWidget *abreFolha(const QString &titulo, QWidget *conteudo, int largura, QWidget *rodape = nullptr);
    void fechaFolha();
    /// O menu do botão direito: tamanho, opacidade, cor e os tipos da ferramenta, junto do cursor
    void abreRapido(const QPoint &global);
    std::function<void()> aoFecharFolha;
    /// Pergunta antes de fechar um arquivo com mudanças. Devolve Yes, No ou Cancel do QMessageBox
    int perguntaSalvar(class KisDocument *doc);

    /// esconde de novo o que o Krita tentar mostrar (barras, painéis e menus dele)
    void escondeKrita();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private Q_SLOTS:
    void refazCaixa();
    void refazAjustes();
    void refazDireita();
    void refazComandos();
    void atualizaValor(const QString &k);
    void mudouDocumento();
    void mudouNome();
    void mudouVistaDaPagina();

private:
    QPointer<AtritoMisturador> m_mistura;
    bool m_repete {false};
    void criaComandos();
    void criaAtalhos();
    bool tecla(QObject *o, class QKeyEvent *e);
    void criaMenus();
    void criaCorpo(QWidget *palco);
    void abreMenu(int i);
    void abreTodas();
    void abreBusca();
    void abreAtalhos();
    void abreFalas();
    void abrePaginas();
    void arrumaAjustes();
    void posicionaSoltos();
    Atrito::Botao *botaoDaFerramenta(const QString &id, int largura);

    QPointer<KisMainWindow> m_mw;
    AtritoMotor *m_motor;
    QHash<QString, AtritoComando> m_cmd;
    QList<QPair<QString, QStringList>> m_menus;
    QHash<QString, std::function<void()>> m_teclas;
    int m_engole {0};

    QWidget *m_trabalho {nullptr};
    QStackedLayout *m_pilha {nullptr};
    AtritoInicio *m_inicio {nullptr};
    QList<Atrito::Botao *> m_botoesDeMenu, m_abas;
    QPointer<Atrito::Lista> m_lista;
    int m_menuAberto {-1};
    QWidget *m_comandos {nullptr}, *m_caixaDentro {nullptr};
    Atrito::Painel *m_caixa {nullptr}, *m_ajustes {nullptr};
    Atrito::Rolagem *m_tipos {nullptr}, *m_props {nullptr};
    QWidget *m_ajTopo {nullptr}, *m_ajRotuloTipo {nullptr}, *m_ajRotuloProps {nullptr};
    Atrito::Rolagem *m_direita {nullptr};
    QWidget *m_centro {nullptr}, *m_palco {nullptr}, *m_titulo {nullptr}, *m_vista {nullptr}, *m_flutua {nullptr}, *m_selecao {nullptr};
    Atrito::Botao *m_zoom {nullptr}, *m_giro {nullptr};
    AtritoTira *m_tira {nullptr};
    Atrito::Rotulo *m_dica {nullptr}, *m_info {nullptr};
    QHash<QString, QWidget *> m_controles;
    QPointer<QWidget> m_folha, m_todas;
    QLabel *m_aviso {nullptr};
    QTimer *m_tAviso {nullptr};
    bool m_soTela {false};
};

#endif
