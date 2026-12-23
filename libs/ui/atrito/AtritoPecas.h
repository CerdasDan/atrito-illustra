/*
 * Atrito Illustra: as peças da interface (botões, faixas, painéis, listas), desenhadas por nós.
 * As medidas e cores são as do protótipo aprovado: cinza de paint dos anos 90, relevo só no que
 * se clica e o amarelo só como lâmpada, sempre sobre preto.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOPECAS_H
#define ATRITOPECAS_H

#include "kritaui_export.h"

#include <QAbstractButton>
#include <QJsonObject>
#include <QLayout>
#include <QPixmap>
#include <QScrollArea>
#include <QWidget>
#include <functional>

class QLineEdit;
class QVBoxLayout;

namespace Atrito
{

struct Cores {
    QColor corpo, corpo2, tinta, fraca, luz, sombra, poco, linha, fio, titulo, palco, mesa1, mesa2, ativo, ifundo;
};
KRITAUI_EXPORT const Cores &cores();
inline QColor lampada() { return QColor(0xed, 0xff, 0x00); }
inline QColor preto() { return QColor(0x11, 0x11, 0x11); }

KRITAUI_EXPORT QFont texto(double px, bool negrito = false);
KRITAUI_EXPORT QFont boldonse(double px);

/// O ícone do protótipo, em vetor, com a tinta e o corpo pedidos
KRITAUI_EXPORT void pintaIcone(QPainter &p, const QString &nome, const QRectF &r, const QColor &tinta, const QColor &corpo);
KRITAUI_EXPORT void relevo(QPainter &p, const QRect &r, const QColor &fundo);
KRITAUI_EXPORT int alturaDoTexto(const QFont &f, int largura, const QString &s, double entrelinha = 1.25);
KRITAUI_EXPORT void pintaTexto(QPainter &p, const QFont &f, const QRect &r, const QString &s, Qt::Alignment al = Qt::AlignLeft, double entrelinha = 1.25);

/// Botão. A aparência muda conforme o papel dele na tela
class KRITAUI_EXPORT Botao : public QAbstractButton
{
    Q_OBJECT
public:
    enum Papel { Relevo, Forte, Ferramenta, Comando, Aba, Tipo, Tamanho, Menu, Coluna, Titulo, Nu };
    explicit Botao(Papel papel, const QString &texto = QString(), const QString &icone = QString(), QWidget *pai = nullptr);

    void setLigado(bool v);
    bool ligado() const { return m_ligado; }
    void setSub(const QString &s);
    void setLargura(int w);
    void setAlturaMinima(int h) { m_hMin = h; ajeita(); }
    void setTamanhoDoTexto(double px) { m_px = px; ajeita(); }
    void setFonte(const QFont &f) { m_fonte = f; m_temFonte = true; ajeita(); }
    void setAmostra(const QImage &img, bool colorida = false);
    void setPonto(double d) { m_ponto = d; }
    void setDica(const QString &nome, const QString &tecla, const QString &sobre);
    void setFechado(bool v) { m_fechado = v; update(); }
    /// volta ao normal depois que um menu tomou o mouse
    void solta() { m_sobre = false; m_ligado = false; setDown(false); ajeita(); }
    void setLampada(bool v) { m_lampada = v; }
    void mudaTexto(const QString &t) { setText(t); ajeita(); }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *) override;
    bool event(QEvent *e) override;

private:
    void ajeita();
    QFont fonte() const;
    Papel m_papel;
    QString m_icone, m_sub;
    QImage m_amostra;
    QFont m_fonte;
    double m_px {14}, m_ponto {0};
    int m_largura {0}, m_hMin {30};
    bool m_ligado {false}, m_sobre {false}, m_temFonte {false}, m_colorida {false}, m_fechado {false}, m_lampada {true};
};

/// Faixa de valor: nome, número e trilho. A curva deixa os valores pequenos mais fáceis de acertar
class KRITAUI_EXPORT Faixa : public QWidget
{
    Q_OBJECT
public:
    Faixa(const QString &nome, int min, int max, const QString &un, double curva, const QString &dica, int largura, QWidget *pai = nullptr);
    void setValor(int v);
    int valor() const { return m_v; }
Q_SIGNALS:
    void mudou(int v);
    void soltou(int v);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
private:
    double pos() const;
    void dePos(double x);
    QString m_nome, m_un, m_dica;
    int m_min, m_max, m_v {0};
    double m_curva;
    bool m_arrasta {false};
    QLineEdit *m_edita {nullptr};
};

/// Liga e desliga, com quadradinho
class KRITAUI_EXPORT Liga : public QAbstractButton
{
    Q_OBJECT
public:
    Liga(const QString &nome, const QString &dica, int largura, QWidget *pai = nullptr);
    void setLigado(bool v) { m_ligado = v; update(); }
    bool ligado() const { return m_ligado; }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_dica;
    bool m_ligado {false};
};

/// Texto parado
class KRITAUI_EXPORT Rotulo : public QWidget
{
    Q_OBJECT
public:
    enum Cor { Tinta, Fraca };
    Rotulo(const QString &t, const QFont &f, int largura = 0, Cor cor = Tinta, bool comLinha = false, QWidget *pai = nullptr);
    void setTexto(const QString &t);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_t;
    QFont m_f;
    int m_largura;
    Cor m_cor;
    bool m_linha;
};

/// Um painel: fundo, contorno e título que abre e fecha
class KRITAUI_EXPORT Painel : public QWidget
{
    Q_OBJECT
public:
    explicit Painel(const QString &titulo = QString(), QWidget *pai = nullptr);
    QVBoxLayout *miolo() const { return m_miolo; }
    void setFechado(bool v);
    bool fechado() const { return m_fechado; }
Q_SIGNALS:
    void mudou(bool fechado);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    Botao *m_titulo {nullptr};
    QWidget *m_corpo;
    QVBoxLayout *m_miolo;
    bool m_fechado {false};
};

/// O fundo atrás dos painéis, com o xadrez de 2 px
class KRITAUI_EXPORT Mesa : public QWidget
{
    Q_OBJECT
public:
    explicit Mesa(QWidget *pai = nullptr) : QWidget(pai) {}
protected:
    void paintEvent(QPaintEvent *) override;
};

/// Uma faixa lisa do corpo, com linha embaixo ou em cima
class KRITAUI_EXPORT Barra : public QWidget
{
    Q_OBJECT
public:
    enum Linha { Embaixo, EmCima, Nenhuma, Poco };
    explicit Barra(Linha l, QWidget *pai = nullptr) : QWidget(pai), m_l(l) {}
protected:
    void paintEvent(QPaintEvent *) override;
private:
    Linha m_l;
};

/// Rolagem sem moldura (ou com moldura de poço)
class KRITAUI_EXPORT Rolagem : public QScrollArea
{
    Q_OBJECT
public:
    explicit Rolagem(bool poco = false, QWidget *pai = nullptr);
    void setConteudo(QWidget *w);
protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *e) override;
private:
    bool m_poco;
};

/// Coloca lado a lado e quebra a linha quando não cabe; pode esticar para encher a linha
class KRITAUI_EXPORT Fluxo : public QLayout
{
public:
    Fluxo(QWidget *pai, int espaco, bool estica = false);
    ~Fluxo() override;
    void addItem(QLayoutItem *item) override { m_itens << item; }
    int count() const override { return m_itens.size(); }
    QLayoutItem *itemAt(int i) const override { return m_itens.value(i); }
    QLayoutItem *takeAt(int i) override { return i >= 0 && i < m_itens.size() ? m_itens.takeAt(i) : nullptr; }
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return arruma(QRect(0, 0, w, 0), true); }
    QSize sizeHint() const override { return minimumSize(); }
    QSize minimumSize() const override;
    void setGeometry(const QRect &r) override { QLayout::setGeometry(r); arruma(r, false); }
private:
    int arruma(const QRect &r, bool soMede) const;
    QList<QLayoutItem *> m_itens;
    int m_espaco;
    bool m_estica;
};

/// Um item de menu. Com "titulo", é só o nome do grupo
struct ItemDeMenu {
    QString nome, tecla, icone;
    std::function<void()> faz;
    std::function<bool()> ligado;
    bool titulo {false};
    bool vale {true};
};

/// A lista que abre dos menus
class KRITAUI_EXPORT Lista : public QWidget
{
    Q_OBJECT
public:
    explicit Lista(const QList<ItemDeMenu> &itens, QWidget *pai = nullptr);
    void abre(const QPoint &global);
    /// chamado com o mouse fora da lista, para trocar de menu sem clicar de novo
    std::function<bool(const QPoint &)> aoPassarFora;
Q_SIGNALS:
    void fechou();
protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void hideEvent(QHideEvent *e) override;
private:
    int linhaEm(const QPoint &p) const;
    QList<ItemDeMenu> m_itens;
    QList<QRect> m_linhas;
    int m_sel {-1};
    bool m_mexeu {false};
};

} // namespace Atrito

#endif
