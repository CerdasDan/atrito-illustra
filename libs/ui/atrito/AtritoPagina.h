/*
 * Atrito Illustra: o que existe numa página de quadrinho: quadros, balões, retículas e linhas de ação.
 * Tudo aqui conversa em pixels da página e já entra no desfazer.
 *
 * Os quadros são um desenho vetorial só (a folha branca com um buraco para cada quadro), numa camada
 * chamada "Quadros". Cada balão é um grupo na camada "Balões e texto"; o nome do grupo guarda o texto e as
 * medidas, para poder mexer nele depois, inclusive depois de salvar e abrir.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOPAGINA_H
#define ATRITOPAGINA_H

#include "kritaui_export.h"

#include <kis_types.h>

#include <QColor>
#include <QImage>
#include <QLineF>
#include <QList>
#include <QPainterPath>
#include <QPolygonF>
#include <QRectF>
#include <QString>

class KisView;
class KisShapeLayer;
class KoShape;

namespace AtritoPagina
{

struct Balao {
    int id {0};
    QString tipo;       // oval, pensa, grito, sussurro, ret, caixa, livre, ono
    double x {0}, y {0}, w {0}, h {0};
    double borda {4}, corpo {26}, giro {0};
    QString fonte {QStringLiteral("Comic Neue")};
    QString texto;
    QColor cor {17, 17, 17};
    bool rabicho {false};
    double rx {0}, ry {0};
    KoShape *forma {nullptr};   // o grupo na página, quando já existe
    bool solto() const { return tipo == QLatin1String("livre") || tipo == QLatin1String("ono"); }
};

/// Pixels por polegada usados para mm e retículas. Páginas de tela (72) contam como 150
KRITAUI_EXPORT double ppp(KisImageSP img);
inline double mm(KisImageSP img, double v) { return v / 25.4 * ppp(img); }

KRITAUI_EXPORT KisNodeSP camada(KisImageSP img, const QString &nome);
KRITAUI_EXPORT KisShapeLayer *camadaDeVetor(KisView *v, const QString &nome);

// quadros
KRITAUI_EXPORT QList<QPolygonF> quadros(KisImageSP img, double *borda = nullptr);
/// aoVivo: mudanças seguidas (arrastando um controle) viram um passo só no desfazer
KRITAUI_EXPORT void setQuadros(KisView *v, const QList<QPolygonF> &quadros, double borda, const QString &nomeNoDesfazer, bool aoVivo = false);
/// Um lado de um quadro: do vértice i ao seguinte
struct Lado {
    int quadro {-1}, i {-1};
    bool vale() const { return quadro >= 0; }
    bool operator==(const Lado &o) const { return quadro == o.quadro && i == o.i; }
};
/// O lado mais perto do ponto, até a distância dada. Na calha, vale o lado mais perto que tem outro na frente
KRITAUI_EXPORT Lado ladoEm(const QList<QPolygonF> &quadros, const QPointF &p, double perto, double calhaMaxima);
/// O lado e todos os que andam com ele: os que ficam do outro lado da calha, e assim por diante
KRITAUI_EXPORT QList<Lado> ladosJuntos(const QList<QPolygonF> &quadros, const Lado &l, double calhaMaxima);
/// Para onde o lado aponta (para fora do quadro)
KRITAUI_EXPORT QPointF normalDoLado(const QList<QPolygonF> &quadros, const Lado &l);
/// Anda com os lados na direção n. Devolve lista vazia se algum quadro ficaria fino demais
KRITAUI_EXPORT QList<QPolygonF> andaLados(const QList<QPolygonF> &quadros, const QList<Lado> &lados, const QPointF &n, double k, double menor);
/// Muda o espaço entre os quadros sem mexer no desenho deles. Medidas em pixels; negativo deixa como está
KRITAUI_EXPORT QList<QPolygonF> comCalha(const QList<QPolygonF> &quadros, double calhaH, double calhaV, double calhaMaxima, double menor);
KRITAUI_EXPORT int quadroEm(const QList<QPolygonF> &quadros, const QPointF &p);
KRITAUI_EXPORT QList<QPolygonF> modelo(int i, const QRectF &area, double calhaH, double calhaV);
KRITAUI_EXPORT QRectF areaUtil(KisImageSP img);
KRITAUI_EXPORT void aplicaModelo(KisView *v, int i, double calhaH, double calhaV, double borda);
KRITAUI_EXPORT bool corta(KisView *v, const QPointF &a, const QPointF &b, double calhaH, double calhaV);

// balões
KRITAUI_EXPORT QList<Balao> baloes(KisImageSP img);
KRITAUI_EXPORT QPainterPath contorno(const Balao &b);
KRITAUI_EXPORT QPainterPath letras(const Balao &b);
KRITAUI_EXPORT void medeSolto(Balao &b);
/// Põe ou troca um balão (troca quando b.forma existe). Devolve o balão que ficou na página
KRITAUI_EXPORT Balao poeBalao(KisView *v, const Balao &b, const QString &nomeNoDesfazer, bool aoVivo = false);
KRITAUI_EXPORT void apagaBalao(KisView *v, const Balao &b);

// retícula, balde e linhas
KRITAUI_EXPORT double tom(const QString &tipo, double x, double y, double densidade, double periodo, double angulo);
struct Encher { int tolerancia {25}, vao {3}, entra {1}; bool todas {true}; };
KRITAUI_EXPORT KisSelectionSP areaEm(KisView *v, const QPoint &p, const Encher &e);
KRITAUI_EXPORT bool enche(KisView *v, const QPoint &p, const Encher &e);
KRITAUI_EXPORT bool reticula(KisView *v, const QPoint &p, const QString &tipo, double densidade, double lpi, double angulo, int vao, const QLineF &direcao = QLineF(), bool inverte = false);
KRITAUI_EXPORT QPainterPath linhasDeAcao(const QString &tipo, const QPointF &a, const QPointF &b, const QRectF &area, int quantas, double espessura, double irregular, int semente);
KRITAUI_EXPORT bool poeLinhas(KisView *v, const QPainterPath &linhas, const QPolygonF &dentro, bool fundoPreto);
KRITAUI_EXPORT bool poeForma(KisView *v, const QPainterPath &forma, double espessura, bool cheia);
KRITAUI_EXPORT bool degrade(KisView *v, const QPointF &a, const QPointF &b, const QString &tipo, double opacidade);

} // namespace AtritoPagina

#endif
