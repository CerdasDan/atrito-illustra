/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoPagina.h"
#include "AtritoEstado.h"

#include <KisDocument.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <KoColor.h>
#include <KoColorBackground.h>
#include <KoColorSpaceRegistry.h>
#include <KoPathShape.h>
#include <KoShapeController.h>
#include <KoShapeGroup.h>
#include <KoShapeStroke.h>
#include <KoStopGradient.h>
#include <kis_canvas2.h>
#include <kis_canvas_resource_provider.h>
#include <kis_default_bounds.h>
#include <kis_fill_painter.h>
#include <KisImageResolutionProxy.h>
#include <kis_gradient_painter.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_node_manager.h>
#include <kis_paint_device.h>
#include <kis_paint_layer.h>
#include <kis_painter.h>
#include <kis_pixel_selection.h>
#include <kis_selection.h>
#include <kis_shape_layer.h>
#include <kis_transaction.h>
#include <commands/kis_image_layer_add_command.h>
#include <kis_processing_applicator.h>
#include <kundo2magicstring.h>

#include <QElapsedTimer>
#include <QFont>
#include <QSharedPointer>
#include <QFontMetricsF>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QtMath>
#include <cmath>

namespace AtritoPagina
{

static const QString NOME_QUADROS = QStringLiteral("atrito-quadros");
// quando um quadro cobre outro, o que se vê é esta forma, e a de cima só guarda as medidas
static const QString NOME_COBERTOS = QStringLiteral("atrito-cobertos");
static const QString NOME_BALAO = QStringLiteral("atrito-balao-");
static const QString CAMADA_QUADROS = QStringLiteral("Quadros");
static const QString CAMADA_BALOES = QStringLiteral("Balões e texto");

static KUndo2MagicString desfazer(const QString &s) { return kundo2_noi18n(s); }

double ppp(KisImageSP img)
{
    const double v = img ? img->xRes() * 72.0 : 150;
    return v < 100 ? 150 : v;
}

static KisNodeSP procura(KisNodeSP raiz, const QString &nome)
{
    for (KisNodeSP n = raiz ? raiz->firstChild() : KisNodeSP(); n; n = n->nextSibling()) {
        if (n->name() == nome) return n;
        if (KisNodeSP d = procura(n, nome)) return d;
    }
    return KisNodeSP();
}

KisNodeSP camada(KisImageSP img, const QString &nome) { return img ? procura(img->root(), nome) : KisNodeSP(); }

KisShapeLayer *camadaDeVetor(KisView *v, const QString &nome)
{
    KisImageSP img = v->image();
    if (KisShapeLayer *c = dynamic_cast<KisShapeLayer *>(camada(img, nome).data())) return c;
    KisShapeLayerSP nova = new KisShapeLayer(v->document()->shapeController(), img, nome, OPACITY_OPAQUE_U8);
    // os quadros ficam embaixo dos balões, e os dois por cima do desenho
    KisNodeSP embaixo = img->root()->lastChild();
    if (nome == CAMADA_QUADROS && embaixo && embaixo->name() == CAMADA_BALOES) embaixo = embaixo->prevSibling();
    KisNodeSP ativa = v->viewManager()->nodeManager()->activeNode();
    KisProcessingApplicator::runSingleCommandStroke(img, new KisImageLayerAddCommand(img, nova, img->root(), embaixo, false, false));
    img->waitForDone();
    // a camada escolhida pelo artista continua a mesma
    if (ativa) v->viewManager()->nodeManager()->slotNonUiActivatedNode(ativa);
    return nova.data();
}

static KoShape *porNome(KisShapeLayer *c, const QString &nome)
{
    if (!c) return nullptr;
    for (KoShape *s : c->shapes()) if (s->name().startsWith(nome)) return s;
    return nullptr;
}

static QTransform paraPonto(KisImageSP img) { return QTransform::fromScale(1.0 / img->xRes(), 1.0 / img->yRes()); }
static QTransform paraPixel(KisImageSP img) { return QTransform::fromScale(img->xRes(), img->yRes()); }

//-------------------------------------------------------------- quadros

QRectF areaUtil(KisImageSP img)
{
    const double p = img->xRes() * 72.0;
    const double m = p > 100 ? mm(img, 8) : qMin(img->width(), img->height()) * .05;
    return QRectF(m, m, img->width() - 2 * m, img->height() - 2 * m);
}

QList<QPolygonF> quadros(KisImageSP img, double *borda)
{
    QList<QPolygonF> r;
    KisShapeLayer *c = dynamic_cast<KisShapeLayer *>(camada(img, CAMADA_QUADROS).data());
    KoShape *s = porNome(c, NOME_QUADROS);
    if (!s) return r;
    const QPainterPath p = paraPixel(img).map(s->absoluteTransformation().map(s->outline()));
    const QList<QPolygonF> todos = p.toSubpathPolygons();
    for (int i = 1; i < todos.size(); i++) {
        QPolygonF q = todos[i];
        if (q.size() > 1 && QLineF(q.first(), q.last()).length() < .5) q.removeLast();
        if (q.size() >= 3) r << q;
    }
    if (borda) {
        const KoShapeStroke *t = dynamic_cast<const KoShapeStroke *>(s->stroke().data());
        *borda = t ? t->lineWidth() * img->xRes() : 0;
    }
    return r;
}

/// Vários ajustes seguidos num passo só do desfazer. As partes são divididas porque o Qt descarta o comando juntado
class AjusteAoVivo : public KUndo2Command
{
public:
    AjusteAoVivo(const KUndo2MagicString &nome, KUndo2Command *c, const void *folha) : KUndo2Command(nome), m_folha(folha) { m_partes << QSharedPointer<KUndo2Command>(c); m_hora.start(); }
    int id() const override { return 0x41545251; }
    bool mergeWith(const KUndo2Command *outro) override
    {
        const AjusteAoVivo *o = dynamic_cast<const AjusteAoVivo *>(outro);
        if (!o || o->m_folha != m_folha || o->text() != text() || m_hora.elapsed() > 1500) return false;
        m_partes << o->m_partes;
        m_hora.restart();
        return true;
    }
    void redo() override { for (const auto &c : m_partes) c->redo(); }
    void undo() override { for (int i = m_partes.size() - 1; i >= 0; i--) m_partes[i]->undo(); }
private:
    QList<QSharedPointer<KUndo2Command>> m_partes;
    const void *m_folha;
    QElapsedTimer m_hora;
};

static QPainterPath area(const QPolygonF &q)
{
    QPainterPath p;
    p.addPolygon(q);
    p.closeSubpath();
    return p;
}

static bool algumCobre(const QList<QPolygonF> &l)
{
    for (int i = 0; i < l.size(); i++) for (int j = i + 1; j < l.size(); j++) {
        if (!l[i].boundingRect().intersects(l[j].boundingRect())) continue;
        const QRectF r = area(l[i]).intersected(area(l[j])).boundingRect();
        if (r.width() > 1 && r.height() > 1) return true;
    }
    return false;
}

/// As bordas que aparecem: o quadro mais novo fica por cima e esconde a linha dos outros
static QPainterPath bordasAVista(const QList<QPolygonF> &l, double borda)
{
    QPainterPathStroker s;
    s.setWidth(borda);
    s.setJoinStyle(Qt::MiterJoin);
    s.setMiterLimit(10);
    QPainterPath r;
    for (int i = 0; i < l.size(); i++) {
        QPainterPath b = s.createStroke(area(l[i])).simplified();
        for (int j = i + 1; j < l.size(); j++) b = b.subtracted(area(l[j]));
        r = r.united(b);
    }
    return r;
}

void setQuadros(KisView *v, const QList<QPolygonF> &lista, double borda, const QString &nome, bool aoVivo)
{
    KisImageSP img = v->image();
    KisShapeLayer *c = camadaDeVetor(v, CAMADA_QUADROS);
    KoShapeController *controle = v->canvasBase()->shapeController();
    KUndo2Command *cmd = new KUndo2Command(desfazer(nome));
    if (KoShape *velho = porNome(c, NOME_QUADROS)) controle->removeShape(velho, cmd);
    if (KoShape *velho = porNome(c, NOME_COBERTOS)) controle->removeShape(velho, cmd);
    if (!lista.isEmpty()) {
        // a folha passa bem da página, para a borda dela nunca aparecer
        const double fora = borda * 4 + 20;
        QPainterPath p;
        p.addRect(QRectF(-fora, -fora, img->width() + 2 * fora, img->height() + 2 * fora));
        for (const QPolygonF &q : lista) {
            p.addPolygon(q);
            p.closeSubpath();
        }
        KoPathShape *s = KoPathShape::createShapeFromPainterPath(paraPonto(img).map(p));
        s->setFillRule(Qt::OddEvenFill);
        const bool cobre = algumCobre(lista);
        if (!cobre) s->setBackground(QSharedPointer<KoShapeBackground>(new KoColorBackground(Qt::white)));
        if (borda > 0) {
            KoShapeStrokeSP t(new KoShapeStroke(borda / img->xRes(), cobre ? QColor(17, 17, 17, 0) : QColor(17, 17, 17)));
            t->setJoinStyle(Qt::MiterJoin);
            s->setStroke(t);
        }
        s->setName(NOME_QUADROS);
        controle->addShapeDirect(s, c, cmd);
        if (cobre) {
            QPainterPath folha, dentro;
            folha.addRect(QRectF(-fora, -fora, img->width() + 2 * fora, img->height() + 2 * fora));
            for (const QPolygonF &q : lista) dentro = dentro.united(area(q));
            KoShapeGroup *g = new KoShapeGroup;
            auto poe = [&](const QPainterPath &x, const QColor &cor) {
                if (x.isEmpty()) return;
                KoPathShape *f = KoPathShape::createShapeFromPainterPath(paraPonto(img).map(x));
                f->setFillRule(x.fillRule());
                f->setBackground(QSharedPointer<KoShapeBackground>(new KoColorBackground(cor)));
                f->setZIndex(g->shapeCount());
                g->addShape(f);
            };
            poe(folha.subtracted(dentro), Qt::white);
            if (borda > 0) poe(bordasAVista(lista, borda), QColor(17, 17, 17));
            g->setName(NOME_COBERTOS);
            controle->addShapeDirect(g, c, cmd);
        }
    }
    v->canvasBase()->addCommand(aoVivo ? new AjusteAoVivo(desfazer(nome), cmd, img.data()) : cmd);
}

//-------------------------------------------------------------- lados dos quadros e calhas

static double areaDe(const QPolygonF &q)
{
    double a = 0;
    for (int i = 0; i < q.size(); i++) { const QPointF p = q[i], r = q[(i + 1) % q.size()]; a += p.x() * r.y() - r.x() * p.y(); }
    return a / 2;
}

static QPointF normalDe(const QPolygonF &q, int i)
{
    const QPointF d = q[(i + 1) % q.size()] - q[i];
    const double L = std::hypot(d.x(), d.y());
    if (L < 1e-6) return QPointF();
    return (areaDe(q) > 0 ? QPointF(d.y(), -d.x()) : QPointF(-d.y(), d.x())) / L;
}

QPointF normalDoLado(const QList<QPolygonF> &l, const Lado &x) { return normalDe(l[x.quadro], x.i); }

/// O espaço entre dois lados que se olham, medido no meio do trecho em comum; menor que zero se eles não se olham
static double calhaEntre(const QList<QPolygonF> &l, const Lado &A, const Lado &B, double maxima)
{
    if (A.quadro == B.quadro) return -1;
    const QPolygonF &qa = l[A.quadro], &qb = l[B.quadro];
    const QPointF na = normalDe(qa, A.i), nb = normalDe(qb, B.i);
    if (QPointF::dotProduct(na, nb) > -.97) return -1;   // até uns 14 graus de diferença
    const QPointF t(-na.y(), na.x()), a0 = qa[A.i], a1 = qa[(A.i + 1) % qa.size()], b0 = qb[B.i], b1 = qb[(B.i + 1) % qb.size()];
    auto T = [&](const QPointF &p) { return QPointF::dotProduct(p - a0, t); };
    const double ini = qMax(qMin(T(a0), T(a1)), qMin(T(b0), T(b1))), fim = qMin(qMax(T(a0), T(a1)), qMax(T(b0), T(b1)));
    if (fim - ini < 4) return -1;
    const double meio = (ini + fim) / 2, db = T(b1) - T(b0);
    const QPointF pa = a0 + t * meio, pb = b0 + (b1 - b0) * (qAbs(db) > 1e-6 ? (meio - T(b0)) / db : 0);
    const double g = QPointF::dotProduct(pb - pa, na);
    // com outro quadro no meio do caminho, não é uma calha entre os dois
    if (g > 2 && g <= maxima) for (int i = 0; i < l.size(); i++) {
        if (i == A.quadro || i == B.quadro) continue;
        for (double k : {.1, .3, .5, .7, .9}) if (l[i].containsPoint(pa + na * g * k, Qt::OddEvenFill)) return -1;
    }
    return g > -1 && g <= maxima ? qMax(0.0, g) : -1;
}

template<class F> static void cadaLado(const QList<QPolygonF> &l, F f)
{
    for (int q = 0; q < l.size(); q++) for (int i = 0; i < l[q].size(); i++) { Lado x; x.quadro = q; x.i = i; f(x); }
}

QList<Lado> ladosJuntos(const QList<QPolygonF> &l, const Lado &inicio, double maxima)
{
    QList<Lado> r {inicio};
    for (int k = 0; k < r.size(); k++) {
        const Lado a = r[k];
        cadaLado(l, [&](const Lado &b) { if (!r.contains(b) && calhaEntre(l, a, b, maxima) >= 0) r << b; });
    }
    return r;
}

Lado ladoEm(const QList<QPolygonF> &l, const QPointF &p, double perto, double maxima)
{
    Lado melhor;
    const int emCima = quadroEm(l, p);
    const bool naCalha = emCima < 0;
    double menos = 1e12;
    cadaLado(l, [&](const Lado &x) {
        if (x.quadro < emCima) {   // um lado coberto por outro quadro não se pega; o que só encosta, sim
            const QPolygonF &c = l[x.quadro];
            if (l[emCima].containsPoint((c[x.i] + c[(x.i + 1) % c.size()]) / 2, Qt::OddEvenFill) || c.containsPoint(p, Qt::OddEvenFill)) return;
        }
        const QPolygonF &q = l[x.quadro];
        const QPointF a = q[x.i], d = q[(x.i + 1) % q.size()] - a;
        const double L2 = QPointF::dotProduct(d, d), t = L2 > 0 ? qBound(0.0, QPointF::dotProduct(p - a, d) / L2, 1.0) : 0;
        const double dist = QLineF(p, a + d * t).length();
        if (dist >= menos) return;
        if (dist > perto && !(naCalha && dist <= maxima && ladosJuntos(l, x, maxima).size() > 1)) return;
        menos = dist;
        melhor = x;
    });
    return melhor;
}

/// Empurra cada lado para fora (ou para dentro, se negativo) e acha os cantos novos
static QPolygonF afasta(const QPolygonF &q, const QVector<double> &fora)
{
    const int n = q.size();
    QPolygonF r;
    for (int i = 0; i < n; i++) {
        const int j = (i + n - 1) % n;   // o canto i fica entre o lado j e o lado i
        const QPointF nj = normalDe(q, j), ni = normalDe(q, i);
        const double det = nj.x() * ni.y() - nj.y() * ni.x(), a = fora[j], b = fora[i];
        if (qAbs(det) < .08) r << q[i] + (qAbs(a) > qAbs(b) ? nj * a : ni * b);
        else r << q[i] + QPointF((a * ni.y() - b * nj.y()) / det, (b * nj.x() - a * ni.x()) / det);
    }
    return r;
}

static bool cabe(const QPolygonF &antes, const QPolygonF &depois, double menor)
{
    const double a = areaDe(antes), b = areaDe(depois);
    if (a * b <= 0) return false;
    for (int i = 0; i < depois.size(); i++) {
        // nenhum lado virou do avesso, e o quadro continua com um tamanho que dá para ver
        const QPointF d0 = antes[(i + 1) % antes.size()] - antes[i], d1 = depois[(i + 1) % depois.size()] - depois[i];
        if (QPointF::dotProduct(d0, d1) < 0) return false;
    }
    const QRectF r = depois.boundingRect(), r0 = antes.boundingRect();
    return r.width() >= qMin(menor, r0.width() - .01) && r.height() >= qMin(menor, r0.height() - .01);
}

QList<QPolygonF> andaLados(const QList<QPolygonF> &l, const QList<Lado> &lados, const QPointF &n, double k, double menor)
{
    QList<QPolygonF> r = l;
    for (int q = 0; q < l.size(); q++) {
        QVector<double> fora(l[q].size(), 0);
        bool mexe = false;
        for (const Lado &x : lados) if (x.quadro == q) { fora[x.i] = k * QPointF::dotProduct(n, normalDe(l[q], x.i)); mexe = true; }
        if (!mexe) continue;
        r[q] = afasta(l[q], fora);
        if (!cabe(l[q], r[q], menor)) return {};
    }
    return r;
}

QList<QPolygonF> comCalha(const QList<QPolygonF> &l, double h, double v, double maxima, double menor)
{
    QList<QPolygonF> r = l;
    for (int q = 0; q < l.size(); q++) {
        QVector<double> fora(l[q].size(), 0);
        for (int i = 0; i < l[q].size(); i++) {
            Lado a;
            a.quadro = q;
            a.i = i;
            const QPointF n = normalDe(l[q], i);
            const double nova = qAbs(n.y()) > qAbs(n.x()) ? h : v;
            if (nova < 0) continue;
            double agora = -1;
            cadaLado(l, [&](const Lado &b) { const double g = calhaEntre(l, a, b, maxima); if (g >= 0 && (agora < 0 || g < agora)) agora = g; });
            if (agora >= 0) fora[i] = (agora - nova) / 2;
        }
        const QPolygonF novo = afasta(l[q], fora);
        if (!cabe(l[q], novo, menor)) return {};
        r[q] = novo;
    }
    return r;
}

int quadroEm(const QList<QPolygonF> &lista, const QPointF &p)
{
    for (int i = lista.size() - 1; i >= 0; i--) if (lista[i].containsPoint(p, Qt::OddEvenFill)) return i;
    return -1;
}

QList<QPolygonF> modelo(int i, const QRectF &a, double gh, double gv)
{
    QList<QPolygonF> r;
    const QJsonArray tiras = AtritoEstado::dados().value(QLatin1String("modelos")).toArray().at(i).toArray();
    double total = 0;
    for (const QJsonValue &t : tiras) total += t.toObject().value(QLatin1String("altura")).toDouble();
    const double H = a.height() - gh * (tiras.size() - 1);
    double y = a.top();
    for (const QJsonValue &t : tiras) {
        const double h = H * t.toObject().value(QLatin1String("altura")).toDouble() / total;
        const QJsonArray larguras = t.toObject().value(QLatin1String("larguras")).toArray();
        double soma = 0;
        for (const QJsonValue &l : larguras) soma += l.toDouble();
        const double W = a.width() - gv * (larguras.size() - 1);
        double x = a.left();
        for (const QJsonValue &l : larguras) {
            const double w = W * l.toDouble() / soma;
            r << QPolygonF({QPointF(x, y), QPointF(x + w, y), QPointF(x + w, y + h), QPointF(x, y + h)});
            x += w + gv;
        }
        y += h + gh;
    }
    return r;
}

void aplicaModelo(KisView *v, int i, double calhaH, double calhaV, double borda)
{
    KisImageSP img = v->image();
    setQuadros(v, modelo(i, areaUtil(img), mm(img, calhaH), mm(img, calhaV)), borda, QStringLiteral("Modelo de página"));
}

static QPolygonF meioPlano(const QPolygonF &P, const QPointF &a, const QPointF &n, double k)
{
    QPolygonF o;
    auto dist = [&](const QPointF &p) { return QPointF::dotProduct(p - a, n) - k; };
    for (int i = 0; i < P.size(); i++) {
        const int j = (i + 1) % P.size();
        const double di = dist(P[i]), dj = dist(P[j]);
        if (di >= 0) o << P[i];
        if ((di >= 0) != (dj >= 0)) o << P[i] + (P[j] - P[i]) * (di / (di - dj));
    }
    return o;
}

bool corta(KisView *v, const QPointF &a, const QPointF &b, double calhaH, double calhaV)
{
    KisImageSP img = v->image();
    double borda = 0;
    QList<QPolygonF> lista = quadros(img, &borda);
    const double L = QLineF(a, b).length();
    if (L < 6) return false;
    int alvo = quadroEm(lista, (a + b) / 2);
    if (alvo < 0) alvo = quadroEm(lista, a);
    if (alvo < 0) alvo = quadroEm(lista, b);
    if (alvo < 0) return false;
    const QPointF d = (b - a) / L, n(-d.y(), d.x());
    const double g = mm(img, qAbs(d.x()) > qAbs(d.y()) ? calhaH : calhaV) / 2;
    const QPolygonF A = meioPlano(lista[alvo], a, n, g), B = meioPlano(lista[alvo], a, -n, g);
    if (A.size() < 3 || B.size() < 3) return false;
    lista[alvo] = A;
    lista.insert(alvo + 1, B);
    setQuadros(v, lista, borda, QStringLiteral("Cortar quadro"));
    return true;
}

//-------------------------------------------------------------- balões

static QString guardaNome(const Balao &b, const QRectF &caixa)
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), b.id);
    o.insert(QStringLiteral("t"), b.tipo);
    const QPair<const char *, double> n[] = {{"x", b.x}, {"y", b.y}, {"w", b.w}, {"h", b.h}, {"e", b.borda}, {"c", b.corpo}, {"g", b.giro},
                                             {"bx", caixa.x()}, {"by", caixa.y()}, {"bw", caixa.width()}, {"bh", caixa.height()}};
    for (const auto &p : n) o.insert(QLatin1String(p.first), qRound(p.second * 100) / 100.0);
    if (b.rabicho) { o.insert(QStringLiteral("rx"), b.rx); o.insert(QStringLiteral("ry"), b.ry); }
    o.insert(QStringLiteral("f"), b.fonte);
    o.insert(QStringLiteral("k"), b.cor.name());
    o.insert(QStringLiteral("s"), b.texto);
    return NOME_BALAO + QString::fromLatin1(QJsonDocument(o).toJson(QJsonDocument::Compact)
                                            .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

static bool leNome(KisImageSP img, KoShape *s, Balao &b)
{
    if (!s->name().startsWith(NOME_BALAO)) return false;
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromBase64(s->name().mid(NOME_BALAO.size()).toLatin1(),
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)).object();
    if (o.isEmpty()) return false;
    auto n = [&](const char *k) { return o.value(QLatin1String(k)).toDouble(); };
    b.id = o.value(QLatin1String("id")).toInt();
    b.tipo = o.value(QLatin1String("t")).toString();
    b.x = n("x"); b.y = n("y"); b.w = n("w"); b.h = n("h"); b.borda = n("e"); b.corpo = n("c"); b.giro = n("g");
    b.rabicho = o.contains(QLatin1String("rx"));
    b.rx = n("rx"); b.ry = n("ry");
    b.fonte = o.value(QLatin1String("f")).toString();
    b.cor = QColor(o.value(QLatin1String("k")).toString());
    b.texto = o.value(QLatin1String("s")).toString();
    b.forma = s;
    // se o grupo foi movido ou a página mudou de tamanho, acompanha
    const QRectF agora = paraPixel(img).mapRect(s->absoluteOutlineRect());
    const QRectF antes(n("bx"), n("by"), n("bw"), n("bh"));
    if (antes.width() > 1 && agora.width() > 1) {
        const double k = agora.width() / antes.width();
        if (qAbs(k - 1) > .01) {
            b.x = (b.x - antes.x()) * k + agora.x();
            b.y = (b.y - antes.y()) * k + agora.y();
            b.w *= k; b.h *= k; b.rx *= k; b.ry *= k; b.corpo *= k; b.borda *= k;
        } else {
            b.x += agora.x() - antes.x();
            b.y += agora.y() - antes.y();
        }
    }
    return true;
}

QList<Balao> baloes(KisImageSP img)
{
    QList<Balao> r;
    if (KisShapeLayer *c = dynamic_cast<KisShapeLayer *>(camada(img, CAMADA_BALOES).data())) {
        QList<KoShape *> formas = c->shapes();
        std::sort(formas.begin(), formas.end(), KoShape::compareShapeZIndex);
        for (KoShape *s : formas) {
            Balao b;
            if (leNome(img, s, b)) r << b;
        }
    }
    return r;
}

static QPainterPath corpoDoBalao(const Balao &b)
{
    QPainterPath p;
    const double w = b.w / 2, h = b.h / 2;
    QRandomGenerator R(11 + (b.id + 1) * 13);
    if (b.tipo == QLatin1String("caixa")) {
        p.addRect(QRectF(-w, -h, 2 * w, 2 * h));
    } else if (b.tipo == QLatin1String("ret")) {
        const double k = qMin(w, h) * .3;
        p.addPolygon(QPolygonF({{-w + k, -h}, {w - k, -h}, {w, -h + k}, {w, h - k}, {w - k, h}, {-w + k, h}, {-w, h - k}, {-w, -h + k}}));
        p.closeSubpath();
    } else if (b.tipo == QLatin1String("pensa")) {
        const int n = qBound(8, qRound((w + h) / qMax(1.0, (w + h) / 14)), 18);
        for (int i = 0; i <= n; i++) {
            const double a = i / double(n) * 2 * M_PI, m = a - M_PI / n;
            const QPointF q(std::cos(a) * w * .9, std::sin(a) * h * .9);
            if (i) p.quadTo(QPointF(std::cos(m) * w * 1.24, std::sin(m) * h * 1.24), q);
            else p.moveTo(q);
        }
        p.closeSubpath();
    } else if (b.tipo == QLatin1String("grito")) {
        const int n = 44;
        for (int i = 0; i < n; i++) {
            const double a = i / double(n) * 2 * M_PI, k = i % 2 ? .84 : 1.06 + R.generateDouble() * .24;
            const QPointF q(std::cos(a) * w * k, std::sin(a) * h * k);
            if (i) p.lineTo(q);
            else p.moveTo(q);
        }
        p.closeSubpath();
    } else {
        p.addEllipse(QPointF(0, 0), w, h);
    }
    return p;
}

QPainterPath contorno(const Balao &b)
{
    if (b.solto()) {
        QPainterPath p;
        p.addRect(QRectF(-b.w / 2, -b.h / 2, b.w, b.h));
        return QTransform().translate(b.x, b.y).rotateRadians(b.giro).map(p);
    }
    QPainterPath p = corpoDoBalao(b);
    if (b.rabicho) {
        const double L = std::hypot(b.rx, b.ry) > 0 ? std::hypot(b.rx, b.ry) : 1;
        if (b.tipo == QLatin1String("pensa")) {
            const double z[3][2] = {{.62, .1}, {.82, .068}, {.98, .04}};
            for (const auto &q : z) {
                const double r = qMax(3.0, qMin(b.w, b.h) * q[1]);
                p.addEllipse(QPointF(b.rx * q[0], b.ry * q[0]), r, r);
            }
        } else {
            const double nx = -b.ry / L, ny = b.rx / L, k = qMin(b.w, b.h) * .13;
            QPainterPath r;
            r.moveTo(nx * k, ny * k);
            r.quadTo(QPointF(b.rx * .6 + nx * k * .9, b.ry * .6 + ny * k * .9), QPointF(b.rx, b.ry));
            r.quadTo(QPointF(b.rx * .55 - nx * k * .2, b.ry * .55 - ny * k * .2), QPointF(-nx * k, -ny * k));
            r.closeSubpath();
            p = p.united(r);
        }
    }
    return QTransform::fromTranslate(b.x, b.y).map(p);
}

static QFont letra(const QString &familia)
{
    QFont f(familia);
    f.setPixelSize(100);
    f.setBold(familia == QLatin1String("Comic Neue") || familia == QLatin1String("Aleo"));
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

static QStringList linhasDoTexto(const Balao &b, double *corpo)
{
    const bool reto = b.tipo == QLatin1String("caixa") || b.tipo == QLatin1String("ret");
    const double larg = b.solto() ? 1e9 : b.w * (reto ? .88 : .74), alt = b.solto() ? 1e9 : b.h * (reto ? .9 : .76);
    const QFontMetricsF fm(letra(b.fonte));
    double f = b.corpo;
    for (;; f *= .93) {
        QStringList o;
        bool ok = true;
        for (const QString &par : b.texto.split(QLatin1Char('\n'))) {
            QString l;
            for (const QString &pal : par.split(QLatin1Char(' '))) {
                const QString t = l.isEmpty() ? pal : l + QLatin1Char(' ') + pal;
                if (fm.horizontalAdvance(t) * f / 100 > larg && !l.isEmpty()) { o << l; l = pal; }
                else l = t;
                if (fm.horizontalAdvance(pal) * f / 100 > larg) ok = false;
            }
            o << l;
        }
        if ((ok && o.size() * f * 1.14 <= alt) || f < 7) {
            *corpo = f;
            return o;
        }
    }
}

QPainterPath letras(const Balao &b)
{
    double f = b.corpo;
    const QStringList linhas = linhasDoTexto(b, &f);
    const QFont fonte = letra(b.fonte);
    const QFontMetricsF fm(fonte);
    QPainterPath p;
    p.setFillRule(Qt::WindingFill);
    for (int i = 0; i < linhas.size(); i++) {
        // a altura das maiúsculas manda no centro: balão quase sempre é escrito em caixa alta
        const double y = (i - (linhas.size() - 1) / 2.0) * 114 + fm.capHeight() / 2;
        p.addText(QPointF(-fm.horizontalAdvance(linhas[i]) / 2, y), fonte, linhas[i]);
    }
    return QTransform().translate(b.x, b.y).rotateRadians(b.giro).scale(f / 100, f / 100).map(p);
}

void medeSolto(Balao &b)
{
    double f = b.corpo;
    const QStringList linhas = linhasDoTexto(b, &f);
    const QFontMetricsF fm(letra(b.fonte));
    double w = 0;
    for (const QString &l : linhas) w = qMax(w, fm.horizontalAdvance(l) * f / 100);
    b.w = qMax(b.corpo, w) + b.corpo * .5;
    b.h = linhas.size() * f * 1.14 + b.corpo * .35;
}

Balao poeBalao(KisView *v, const Balao &novo, const QString &nome, bool aoVivo)
{
    KisImageSP img = v->image();
    KisShapeLayer *c = camadaDeVetor(v, CAMADA_BALOES);
    KoShapeController *controle = v->canvasBase()->shapeController();
    Balao b = novo;
    int z = 0;
    for (KoShape *s : c->shapes()) z = qMax(z, int(s->zIndex()) + 1);
    if (!b.id) for (const Balao &o : baloes(img)) b.id = qMax(b.id, o.id);
    if (!novo.id) b.id++;
    KUndo2Command *cmd = new KUndo2Command(desfazer(nome));
    if (b.forma) {
        z = b.forma->zIndex();
        controle->removeShape(b.forma, cmd);
    }
    const QTransform t = paraPonto(img);
    KoShapeGroup *g = new KoShapeGroup;
    auto poe = [&](const QPainterPath &p, const QColor &enche, double traco, const QColor &corTraco, bool tracejado) {
        KoPathShape *s = KoPathShape::createShapeFromPainterPath(t.map(p));
        s->setFillRule(p.fillRule());
        if (enche.isValid()) s->setBackground(QSharedPointer<KoShapeBackground>(new KoColorBackground(enche)));
        if (traco > 0) {
            KoShapeStrokeSP k(new KoShapeStroke(traco / img->xRes(), corTraco));
            k->setJoinStyle(b.tipo == QLatin1String("ono") ? Qt::RoundJoin : Qt::MiterJoin);
            if (tracejado) k->setLineStyle(Qt::CustomDashLine, {3.4, 2.4});
            s->setStroke(k);
        }
        s->setZIndex(g->shapeCount());
        g->addShape(s);
    };
    if (!b.solto()) poe(contorno(b), Qt::white, b.borda, QColor(17, 17, 17), b.tipo == QLatin1String("sussurro"));
    if (!b.texto.trimmed().isEmpty()) {
        const QPainterPath l = letras(b);
        if (b.tipo == QLatin1String("ono")) poe(l, QColor(17, 17, 17), b.corpo * .16, QColor(17, 17, 17), false);
        poe(l, b.cor, 0, QColor(), false);
    }
    if (!g->shapeCount()) {   // texto solto que ficou vazio: some
        delete g;
        v->canvasBase()->addCommand(cmd);
        b.forma = nullptr;
        return b;
    }
    g->setZIndex(z);
    g->setName(guardaNome(b, paraPixel(img).mapRect(g->absoluteOutlineRect())));
    controle->addShapeDirect(g, c, cmd);
    v->canvasBase()->addCommand(aoVivo ? new AjusteAoVivo(desfazer(nome), cmd, img.data()) : cmd);
    b.forma = g;
    return b;
}

void apagaBalao(KisView *v, const Balao &b)
{
    if (!b.forma) return;
    KUndo2Command *cmd = new KUndo2Command(desfazer(QStringLiteral("Apagar balão")));
    v->canvasBase()->shapeController()->removeShape(b.forma, cmd);
    v->canvasBase()->addCommand(cmd);
}

//-------------------------------------------------------------- pintura

double tom(const QString &tipo, double x, double y, double dens, double per, double ang)
{
    const double c = std::cos(ang), s = std::sin(ang), u = (x * c + y * s) / per, v = (-x * s + y * c) / per;
    double k;
    const bool cruz = tipo == QLatin1String("cruz");
    if (tipo == QLatin1String("linhas")) k = std::abs((u - std::floor(u)) - .5) * 2;
    else if (cruz) k = qMax(std::abs((u - std::floor(u)) - .5), std::abs((v - std::floor(v)) - .5)) * 2;
    else if (tipo == QLatin1String("areia")) {
        const double q = std::sin(std::floor(x / (per * .3)) * 127.1 + std::floor(y / (per * .3)) * 311.7) * 43758.5453;
        k = q - std::floor(q);
    } else k = (std::cos(u * 2 * M_PI) + std::cos(v * 2 * M_PI) + 2) / 4;
    const double corte = cruz ? std::sqrt(qMax(0.0, 1 - dens)) : 1 - dens;
    return qBound(0.0, (k - corte) * per * .55 + .5, 1.0);
}

/// A camada de pintura em uso; se for outra coisa, a primeira de pintura que servir
static KisNodeSP camadaDePintura(KisView *v, const QString &preferida = QString())
{
    if (!preferida.isEmpty()) {
        KisNodeSP n = camada(v->image(), preferida);
        if (n && n->paintDevice()) return n;
    }
    KisNodeSP n = v->viewManager()->nodeManager()->activeNode();
    if (n && n->paintDevice() && n->isEditable()) return n;
    return KisNodeSP();
}

/// A página sem a camada de retículas: os pontinhos não são parede, então dá para trocar o tom de um quadro
static KisPaintDeviceSP semReticulas(KisImageSP img)
{
    KisNodeSP tons = camada(img, QStringLiteral("Retículas"));
    if (!tons || !tons->visible() || tons->parent() != img->root() || tons->exactBounds().isEmpty()) return img->projection();
    KisPaintDeviceSP d = new KisPaintDevice(img->colorSpace());
    KisPainter g(d);
    const QRect r = img->bounds();
    for (KisNodeSP n = img->root()->firstChild(); n; n = n->nextSibling()) {
        const KisLayer *c = qobject_cast<KisLayer *>(n.data());
        if (!c || n == tons || !n->visible() || !n->projection()) continue;
        g.setOpacityU8(n->opacity());
        g.setCompositeOpId(n->compositeOpId());
        g.bitBlt(r.topLeft(), n->projection(), r);
    }
    return d;
}

KisSelectionSP areaEm(KisView *v, const QPoint &p, const Encher &e)
{
    KisImageSP img = v->image();
    if (!img->bounds().contains(p)) return KisSelectionSP();
    img->waitForDone();
    KisPaintDeviceSP olha = e.todas ? semReticulas(img) : img->projection();
    if (!e.todas) if (KisNodeSP n = camadaDePintura(v)) olha = n->paintDevice();
    KisFillPainter f;
    f.setWidth(img->width());
    f.setHeight(img->height());
    f.setFillThreshold(qRound(e.tolerancia * 1.4));
    f.setOpacitySpread(100);
    f.setCloseGap(e.vao);
    f.setAntiAlias(true);
    f.setSizemod(e.entra);
    KisSelectionSP jaTem = v->selection();
    KisPixelSelectionSP px = f.createFloodSelection(p.x(), p.y(), olha, jaTem ? KisPaintDeviceSP(jaTem->pixelSelection()) : KisPaintDeviceSP());
    if (!px || px->selectedExactRect().isEmpty()) return KisSelectionSP();
    KisSelectionSP s = new KisSelection(px->defaultBounds(), toQShared(new KisImageResolutionProxy(img)));
    s->pixelSelection()->applySelection(px, SELECTION_REPLACE);
    if (jaTem) s->pixelSelection()->applySelection(jaTem->pixelSelection(), SELECTION_INTERSECT);
    s->updateProjection();
    return s;
}

template<class F>
static bool pinta(KisView *v, KisNodeSP n, const QString &nome, F f)
{
    if (!n || !n->paintDevice()) return false;
    KisImageSP img = v->image();
    img->waitForDone();
    KisPaintDeviceSP d = n->paintDevice();
    KisTransaction t(desfazer(nome), d);
    const QRect suja = f(d);
    t.commit(img->undoAdapter());
    n->setDirty(suja.isEmpty() ? img->bounds() : suja);
    v->document()->setModified(true);
    return true;
}

bool enche(KisView *v, const QPoint &p, const Encher &e)
{
    KisSelectionSP s = areaEm(v, p, e);
    KisNodeSP n = camadaDePintura(v);
    if (!s || !n) return false;
    const KoColor cor = v->viewManager()->canvasResourceProvider()->fgColor();
    return pinta(v, n, QStringLiteral("Encher"), [&](KisPaintDeviceSP d) {
        KisFillPainter f(d, s);
        const QRect r = s->selectedExactRect();
        f.fillRect(r, cor);
        return r;
    });
}

bool reticula(KisView *v, const QPoint &p, const QString &tipo, double dens, double lpi, double angulo, int vao, const QLineF &direcao, bool inverte)
{
    Encher e;
    e.vao = vao;
    e.entra = qMax(1, qRound(ppp(v->image()) / 150));
    KisSelectionSP s = areaEm(v, p, e);
    if (!s) return false;
    KisImageSP img = v->image();
    KisNodeSP n = camadaDePintura(v, QStringLiteral("Retículas"));
    if (!n) return false;
    const QRect r = s->selectedExactRect() & img->bounds();
    const double per = ppp(img) / qMax(1.0, lpi), a = qDegreesToRadians(angulo);
    const bool grad = tipo == QLatin1String("grad");
    // sem direção, o degradê vai de cima para baixo da área
    const QLineF dir = direcao.length() > 2 ? direcao : QLineF(r.center().x(), r.top(), r.center().x(), r.bottom() + 1);
    const double L2 = qMax(1.0, dir.dx() * dir.dx() + dir.dy() * dir.dy());
    QImage pontos(r.size(), QImage::Format_ARGB32);
    for (int j = 0; j < r.height(); j++) {
        QRgb *l = reinterpret_cast<QRgb *>(pontos.scanLine(j));
        for (int i = 0; i < r.width(); i++) {
            double d = dens;
            if (grad) {
                const double u = qBound(0.0, ((i + r.x() - dir.x1()) * dir.dx() + (j + r.y() - dir.y1()) * dir.dy()) / L2, 1.0);
                d = dens * 1.5 * (inverte ? u : 1 - u);
            }
            l[i] = qRgba(17, 17, 17, qRound(tom(tipo, i + r.x(), j + r.y(), d, per, a) * 255));
        }
    }
    return pinta(v, n, QStringLiteral("Retícula"), [&](KisPaintDeviceSP d) {
        KisPaintDeviceSP fonte = new KisPaintDevice(d->colorSpace());
        fonte->convertFromQImage(pontos, nullptr, r.x(), r.y());
        // troca o tom que já estava ali, em vez de somar
        KisSelectionSP fora = s;
        d->clearSelection(fora);
        KisPainter g(d, s);
        g.bitBlt(r.topLeft(), fonte, r);
        return r;
    });
}

QPainterPath linhasDeAcao(const QString &tipo, const QPointF &a, const QPointF &b, const QRectF &area, int n, double e, double irr, int semente)
{
    QPainterPath p;
    QRandomGenerator R(semente);
    auto rnd = [&] { return R.generateDouble(); };
    const double G = std::hypot(area.width(), area.height()) + QLineF(area.center(), a).length(), r = qMax(10.0, QLineF(a, b).length());
    if (tipo == QLatin1String("explosao")) {
        const int m = n * 2;
        for (int i = 0; i < m; i++) {
            const double g = i / double(m) * 2 * M_PI, k = r * (i % 2 ? .92 : 1.05 + rnd() * irr * 1.6);
            const QPointF q = a + QPointF(std::cos(g), std::sin(g)) * k;
            if (i) p.lineTo(q);
            else p.moveTo(q);
        }
        p.closeSubpath();
    } else if (tipo == QLatin1String("foco")) {
        for (int i = 0; i < n; i++) {
            const double g = (i + (rnd() - .5) * irr * 1.4) / n * 2 * M_PI, k = r * (1 + rnd() * irr * 1.1), w = e * (.4 + rnd() * 1.2) / 2 / (G * .35);
            p.moveTo(a + QPointF(std::cos(g), std::sin(g)) * k);
            p.lineTo(a + QPointF(std::cos(g - w), std::sin(g - w)) * G);
            p.lineTo(a + QPointF(std::cos(g + w), std::sin(g + w)) * G);
            p.closeSubpath();
        }
    } else {
        const QPointF d = (b - a) / qMax(1.0, QLineF(a, b).length()), t(-d.y(), d.x());
        double p0 = 1e18, p1 = -1e18, q0 = 1e18, q1 = -1e18;
        for (const QPointF &c : {area.topLeft(), area.topRight(), area.bottomRight(), area.bottomLeft()}) {
            p0 = qMin(p0, QPointF::dotProduct(c, t)); p1 = qMax(p1, QPointF::dotProduct(c, t));
            q0 = qMin(q0, QPointF::dotProduct(c, d)); q1 = qMax(q1, QPointF::dotProduct(c, d));
        }
        for (int i = 0; i < n; i++) {
            const double k = p0 + (i + (rnd() - .5) * irr * 3) / n * (p1 - p0), i0 = q0 + (q1 - q0) * rnd() * irr * .7,
                         i1 = q1 - (q1 - q0) * rnd() * irr * .5, w = e * (.3 + rnd()) / 2;
            p.moveTo(d * i0 + t * (k - w));
            p.lineTo(d * i1 + t * k);
            p.lineTo(d * i0 + t * (k + w));
            p.closeSubpath();
        }
    }
    p.setFillRule(Qt::WindingFill);
    return p;
}

static KisSelectionSP selecaoDe(KisView *v, const QPainterPath &p)
{
    KisImageSP img = v->image();
    KisSelectionSP s = new KisSelection(new KisDefaultBounds(img), toQShared(new KisImageResolutionProxy(img)));
    KisPixelSelectionSP px = s->pixelSelection();
    KisPainter g(px);
    g.setPaintColor(KoColor(Qt::black, px->colorSpace()));
    g.setAntiAliasPolygonFill(true);
    g.setFillStyle(KisPainter::FillStyleForegroundColor);
    g.setStrokeStyle(KisPainter::StrokeStyleNone);
    g.fillPainterPath(p);
    g.end();
    px->invalidateOutlineCache();
    if (KisSelectionSP ja = v->selection()) px->applySelection(ja->pixelSelection(), SELECTION_INTERSECT);
    s->updateProjection();
    return s;
}

bool poeLinhas(KisView *v, const QPainterPath &linhas, const QPolygonF &dentro, bool fundoPreto)
{
    KisImageSP img = v->image();
    KisNodeSP n = camadaDePintura(v);
    if (!n) return false;
    QPainterPath quadro;
    if (dentro.size() > 2) quadro.addPolygon(dentro);
    else quadro.addRect(img->bounds());
    quadro.closeSubpath();
    KisSelectionSP s = selecaoDe(v, quadro);
    KoColor cor = v->viewManager()->canvasResourceProvider()->fgColor();
    return pinta(v, n, QStringLiteral("Linhas de ação"), [&](KisPaintDeviceSP d) {
        cor.convertTo(d->colorSpace());
        KisPainter g(d, s);
        g.setPaintColor(cor);
        g.setAntiAliasPolygonFill(true);
        g.setFillStyle(KisPainter::FillStyleForegroundColor);
        g.setStrokeStyle(KisPainter::StrokeStyleNone);
        QPainterPath p = linhas;
        if (fundoPreto) {
            p.addRect(QRectF(img->bounds()).adjusted(-4, -4, 4, 4));
            p.setFillRule(Qt::OddEvenFill);
        }
        g.fillPainterPath(p, img->bounds());
        return quadro.boundingRect().toAlignedRect() & img->bounds();
    });
}

bool poeForma(KisView *v, const QPainterPath &forma, double espessura, bool cheia)
{
    KisImageSP img = v->image();
    KisNodeSP n = camadaDePintura(v);
    if (!n) return false;
    KoColor cor = v->viewManager()->canvasResourceProvider()->fgColor();
    QPainterPath tudo = forma;
    if (espessura > 0) {
        QPainterPathStroker t;
        t.setWidth(espessura);
        t.setCapStyle(Qt::RoundCap);
        t.setJoinStyle(Qt::MiterJoin);
        const QPainterPath borda = t.createStroke(forma);
        tudo = cheia ? forma.united(borda) : borda;
    }
    return pinta(v, n, QStringLiteral("Forma"), [&](KisPaintDeviceSP d) {
        cor.convertTo(d->colorSpace());
        KisPainter g(d, v->selection());
        g.setPaintColor(cor);
        g.setAntiAliasPolygonFill(true);
        g.setFillStyle(KisPainter::FillStyleForegroundColor);
        g.setStrokeStyle(KisPainter::StrokeStyleNone);
        g.fillPainterPath(tudo);
        return tudo.boundingRect().toAlignedRect().adjusted(-3, -3, 3, 3);
    });
}

bool degrade(KisView *v, const QPointF &a, const QPointF &b, const QString &tipo, double opacidade)
{
    KisImageSP img = v->image();
    KisNodeSP n = camadaDePintura(v);
    if (!n || QLineF(a, b).length() < 2) return false;
    KisCanvasResourceProvider *r = v->viewManager()->canvasResourceProvider();
    const KoColorSpace *cs = KoColorSpaceRegistry::instance()->rgb8();
    KoColor de(r->fgColor()), ate(tipo == QLatin1String("fundo") ? r->bgColor() : r->fgColor());
    de.convertTo(cs);
    ate.convertTo(cs);
    if (tipo != QLatin1String("fundo")) ate.setOpacity(OPACITY_TRANSPARENT_U8);
    KoStopGradientSP g(new KoStopGradient);
    g->setStops({KoGradientStop(0.0, de, COLORSTOP), KoGradientStop(1.0, ate, COLORSTOP)});
    g->setType(QGradient::LinearGradient);
    return pinta(v, n, QStringLiteral("Degradê"), [&](KisPaintDeviceSP d) {
        KisGradientPainter p(d, v->selection());
        p.setGradient(g);
        p.setOpacityF(opacidade);
        p.setGradientShape(tipo == QLatin1String("radial") ? KisGradientPainter::GradientShapeRadial : KisGradientPainter::GradientShapeLinear);
        const QRect area = img->bounds();
        p.paintGradient(a, b, KisGradientPainter::GradientRepeatNone, 0.05, false, area.x(), area.y(), area.width(), area.height(), false);
        return area;
    });
}

} // namespace AtritoPagina
