/*
 * Atrito Illustra: os painéis da coluna da direita, a tira de páginas e a tela inicial.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOPAINEIS_H
#define ATRITOPAINEIS_H

#include "kritaui_export.h"

#include <kis_types.h>

#include <QColor>
#include <QImage>
#include <QPointer>
#include <QWidget>

class AtritoMotor;
class QComboBox;
class QGridLayout;
class QVBoxLayout;

namespace Atrito
{
class Botao;
class Faixa;
class Liga;
class Painel;
class Rolagem;
}

/// Roda de matiz com o quadrado de luz e saturação dentro
class AtritoRoda : public QWidget
{
    Q_OBJECT
public:
    AtritoRoda(int lado, QWidget *pai = nullptr);
    void setCor(const QColor &c);
Q_SIGNALS:
    void mudou(const QColor &c);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
private:
    void toca(const QPointF &p);
    void cantos(QPointF &pura, QPointF &branco, QPointF &escuro) const;
    void pesos(const QPointF &p, double &c, double &b) const;
    bool m_triangulo;
    QImage m_desenho;
    double m_desenhoH {-1};
    double m_h {0}, m_s {0}, m_v {.07};
    bool m_noAnel {false};
};

/// Quadradinhos de cor
class AtritoAmostras : public QWidget
{
    Q_OBJECT
public:
    AtritoAmostras(int colunas, int largura, QWidget *pai = nullptr);
    void setCores(const QStringList &cores, const QString &atual);
Q_SIGNALS:
    void escolheu(const QColor &c);
    void botaoDireito(int i, const QPoint &onde);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
private:
    QRect casa(int i) const;
    QStringList m_cores;
    QString m_atual;
    int m_colunas;
};

class AtritoPainelCor : public QWidget
{
    Q_OBJECT
public:
    AtritoPainelCor(AtritoMotor *motor, bool tons, QWidget *pai = nullptr);
private Q_SLOTS:
    void atualiza();
    void menuDaPaleta(int i, const QPoint &onde);
private:
    void monta();
    AtritoMotor *m_motor;
    bool m_tons, m_colorida {false};
    QVBoxLayout *m_l;
    AtritoRoda *m_roda {nullptr};
    AtritoAmostras *m_paleta {nullptr}, *m_cinzas {nullptr}, *m_recentes {nullptr};
    QWidget *m_salvas {nullptr}, *m_rotuloRecentes {nullptr};
    QWidget *m_duas {nullptr};
};

class AtritoReticulas : public QWidget
{
    Q_OBJECT
public:
    explicit AtritoReticulas(QWidget *pai = nullptr);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
private:
    QRect casa(int i) const;
    QList<QImage> m_amostras;
};

/// Paletinha onde a tinta mistura
class AtritoMisturador : public QWidget
{
    Q_OBJECT
public:
    explicit AtritoMisturador(AtritoMotor *motor, QWidget *pai = nullptr);
    void setPega(bool v) { m_pega = v; }
    void limpa();
    bool desfaz();
    static bool temVolta();
    /// Quanto de tinta cada passada deixa e quanto ela puxa da cor de baixo, de 1 a 100
    static int opacidade();
    static int forca();
    static void setOpacidade(int v);
    static void setForca(int v);
Q_SIGNALS:
    void mudouVolta();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
private:
    void passa(const QPointF &p);
    void pegaCor(const QPointF &p);
    AtritoMotor *m_motor;
    QImage m_carga;
    QPointF m_ultimo;
    bool m_pega {false}, m_comeco {false};
    int m_op {45}, m_forca {50};
};

class AtritoReferencia : public QWidget
{
    Q_OBJECT
public:
    explicit AtritoReferencia(QWidget *pai = nullptr);
protected:
    void paintEvent(QPaintEvent *) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
};

/// Uma linha da lista de camadas
struct AtritoLinhaDeCamada {
    KisNodeSP no;
    int nivel {0};
    QImage mini;
};

class AtritoListaDeCamadas : public QWidget
{
    Q_OBJECT
public:
    explicit AtritoListaDeCamadas(AtritoMotor *motor, QWidget *pai = nullptr);
    void refaz(bool comMinis);
    void renomeiaAtiva();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
Q_SIGNALS:
    void selecionou(int y);
private:
    int linhaEm(int y) const;
    void renomeia(int i);
    AtritoMotor *m_motor;
    QList<AtritoLinhaDeCamada> m_linhas;
    int m_pega {-1}, m_alvo {-1}, m_y0 {0};
};

class AtritoPainelCamadas : public QWidget
{
    Q_OBJECT
public:
    explicit AtritoPainelCamadas(AtritoMotor *motor, QWidget *pai = nullptr);
private Q_SLOTS:
    void atualiza();
    void atualizaMinis();
private:
    void efeito(const QString &qual);
    AtritoMotor *m_motor;
    QComboBox *m_modo;
    Atrito::Faixa *m_op;
    Atrito::Rolagem *m_rola;
    AtritoListaDeCamadas *m_lista;
    QHash<QString, Atrito::Liga *> m_ligas;
    Atrito::Faixa *m_borda {nullptr}, *m_lpi {nullptr};
    bool m_mexendo {false};
};

/// As páginas da história: cada arquivo aberto na aba Quadrinhos é uma página
class AtritoTira : public QWidget
{
    Q_OBJECT
public:
    explicit AtritoTira(AtritoMotor *motor, QWidget *pai = nullptr);
    /// As páginas abertas, na ordem que a pessoa arrumou
    static QList<class KisDocument *> paginas(AtritoMotor *motor);
    static void setOrdem(const QList<class KisDocument *> &ordem);
public Q_SLOTS:
    void refaz();
    void atualizaAtual();
private:
    AtritoMotor *m_motor;
    QWidget *m_dentro;
    QList<QPair<QPointer<QObject>, Atrito::Botao *>> m_botoes;
};

/// Todas as páginas, grandes e em pares, como o gibi aberto. Clicar abre; arrastar muda a ordem
class AtritoMesa : public QWidget
{
    Q_OBJECT
public:
    explicit AtritoMesa(AtritoMotor *motor, QWidget *pai = nullptr);
    void setAlturaDaPagina(int h);
    int alturaDaPagina() const { return m_alt; }
    void setCapa(bool v);
    /// Refaz as contas para a largura que existe na tela
    void arruma(int largura);
Q_SIGNALS:
    void escolheu(int i);
    void mudouOrdem();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
    void resizeEvent(QResizeEvent *) override;
private:
    int paginaEm(const QPoint &p) const;
    int vagaEm(const QPoint &p) const;
    struct Folha { QPointer<class KisDocument> doc; QImage img; QRect r; };
    AtritoMotor *m_motor;
    QList<Folha> m_folhas;
    int m_alt {440}, m_larg {900}, m_pega {-1}, m_vaga {-1}, m_sobre {-1};
    bool m_capa {true}, m_arrasta {false};
    QPoint m_ini, m_agora;
};

class AtritoInicio : public QWidget
{
    Q_OBJECT
public:
    explicit AtritoInicio(AtritoMotor *motor, QWidget *pai = nullptr);
    void refaz();
    void setAba(const QString &aba) { m_aba = aba; m_tam = 0; }
Q_SIGNALS:
    void criou(const QString &aba);
    void pediu(const QString &comando);
    void voltou();
protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
private:
    AtritoMotor *m_motor;
    QString m_aba;
    int m_tam {0};
    Atrito::Rolagem *m_rola;
};

#endif
