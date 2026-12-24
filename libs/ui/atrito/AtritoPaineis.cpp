/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoPaineis.h"
#include "AtritoEstado.h"
#include "AtritoJanela.h"
#include "AtritoMotor.h"
#include "AtritoPagina.h"
#include "AtritoPecas.h"

#include <AtritoLook.h>
#include <KisDocument.h>
#include <KisMainWindow.h>
#include <KisPart.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <KisGlobalResourcesInterface.h>
#include <KoCompositeOpRegistry.h>
#include <kis_group_layer.h>
#include <kis_config.h>
#include <kritaversion.h>
#include <kis_image.h>
#include <kis_layer.h>
#include <kis_layer_properties_icons.h>
#include <kis_mask.h>
#include <kis_node_manager.h>
#include <kis_paint_layer.h>
#include <kis_processing_applicator.h>
#include <kis_psd_layer_style.h>
#include <kis_shape_layer.h>
#include <commands/kis_image_layer_add_command.h>
#include <commands/kis_image_layer_move_command.h>
#include <commands/kis_node_property_list_command.h>
#include <commands_new/kis_set_layer_style_command.h>
#include <kundo2magicstring.h>

#include <QComboBox>
#include <QContextMenuEvent>
#include <QConicalGradient>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QMdiSubWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QtMath>
#include <cmath>

using namespace Atrito;

//-------------------------------------------------------------- roda de cor

/// O botãozinho no canto da roda, com o desenho da outra forma
class AtritoTrocaRoda : public QWidget
{
public:
    explicit AtritoTrocaRoda(QWidget *pai) : QWidget(pai)
    {
        setFixedSize(21, 21);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        dica();
    }
    void dica() { setToolTip(AtritoEstado::rodaTriangulo() ? QStringLiteral("Trocar para o quadrado") : QStringLiteral("Trocar para o triângulo")); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        relevo(p, rect(), cores().corpo);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(cores().tinta);
        if (AtritoEstado::rodaTriangulo()) p.drawRect(QRectF(6, 6, 9, 9));
        else p.drawPolygon(QPolygonF({QPointF(6, 5), QPointF(16, 10.5), QPointF(6, 16)}));
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        e->accept();
        AtritoEstado::instance()->setRodaTriangulo(!AtritoEstado::rodaTriangulo());
    }
};

AtritoRoda::AtritoRoda(int lado, QWidget *pai) : QWidget(pai), m_triangulo(AtritoEstado::rodaTriangulo())
{
    setFixedSize(lado, lado);
    setCursor(Qt::CrossCursor);
    AtritoTrocaRoda *b = new AtritoTrocaRoda(this);
    b->move(0, lado - b->height());
    connect(AtritoEstado::instance(), &AtritoEstado::mudouRoda, this, [this, b] {
        m_triangulo = AtritoEstado::rodaTriangulo();
        b->dica();
        b->update();
        update();
    });
}

/// Os cantos do triângulo: a cor pura à direita, o branco em cima e o preto embaixo
void AtritoRoda::cantos(QPointF &pura, QPointF &branco, QPointF &escuro) const
{
    const double m = width() / 2.0, r = m - 1 - width() * .1 - 3;
    pura = QPointF(m + r, m);
    branco = QPointF(m - r / 2, m - r * std::sqrt(3.0) / 2);
    escuro = QPointF(m - r / 2, m + r * std::sqrt(3.0) / 2);
}

/// Quanto de cor pura e de branco há num ponto do triângulo (o resto é preto)
void AtritoRoda::pesos(const QPointF &p, double &c, double &b) const
{
    QPointF C, B, K;
    cantos(C, B, K);
    const QPointF u = C - K, v = B - K, d = p - K;
    const double det = u.x() * v.y() - u.y() * v.x();
    c = (d.x() * v.y() - d.y() * v.x()) / det;
    b = (u.x() * d.y() - u.y() * d.x()) / det;
}

void AtritoRoda::setCor(const QColor &c)
{
    if (QColor::fromHsvF(m_h, m_s, m_v).rgb() == c.rgb()) return;
    if (c.hsvSaturationF() > 0 && c.valueF() > 0) m_h = qMax(0.0, double(c.hsvHueF()));
    m_s = c.hsvSaturationF();
    m_v = c.valueF();
    update();
}

void AtritoRoda::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double m = width() / 2.0, R = m - 1, r = R - width() * .1, q = r * .69;
    QConicalGradient g(m, m, 0);
    // o Qt gira no sentido contrário ao da tela
    for (int i = 0; i <= 12; i++) g.setColorAt(i / 12.0, QColor::fromHsvF(std::fmod(1.0 - i / 12.0, 1.0), 1, 1));
    QPainterPath anel;
    anel.addEllipse(QPointF(m, m), R, R);
    anel.addEllipse(QPointF(m, m), r, r);
    p.fillPath(anel, g);
    if (m_triangulo) {
        if (m_desenhoH != m_h || m_desenho.isNull()) {
            const double z = 2;   // desenhado no dobro, para a beirada sair lisa
            const QColor h = QColor::fromHsvF(m_h, 1, 1);
            m_desenho = QImage(int(width() * z), int(height() * z), QImage::Format_ARGB32_Premultiplied);
            m_desenho.fill(Qt::transparent);
            for (int y = 0; y < m_desenho.height(); y++) {
                QRgb *l = reinterpret_cast<QRgb *>(m_desenho.scanLine(y));
                for (int x = 0; x < m_desenho.width(); x++) {
                    double c, b;
                    pesos(QPointF((x + .5) / z, (y + .5) / z), c, b);
                    if (c < -.02 || b < -.02 || c + b > 1.02) continue;
                    c = qBound(0.0, c, 1.0);
                    b = qBound(0.0, b, 1.0 - c);
                    l[x] = qRgb(qRound(h.red() * c + 255 * b), qRound(h.green() * c + 255 * b), qRound(h.blue() * c + 255 * b));
                }
            }
            m_desenhoH = m_h;
        }
        QPointF C, B, K;
        cantos(C, B, K);
        QPainterPath t;
        t.addPolygon(QPolygonF({C, B, K}));
        t.closeSubpath();
        QBrush tinta(m_desenho);
        tinta.setTransform(QTransform::fromScale(.5, .5));
        p.fillPath(t, tinta);
    }
    const QRectF quad(m - q, m - q, 2 * q, 2 * q);
    if (!m_triangulo) {
    p.fillRect(quad, QColor::fromHsvF(m_h, 1, 1));
    QLinearGradient h(quad.topLeft(), quad.topRight());
    h.setColorAt(0, Qt::white);
    h.setColorAt(1, QColor(255, 255, 255, 0));
    p.fillRect(quad, h);
    QLinearGradient v(quad.topLeft(), quad.bottomLeft());
    v.setColorAt(0, QColor(0, 0, 0, 0));
    v.setColorAt(1, Qt::black);
    p.fillRect(quad, v);
    }
    auto alvo = [&](const QPointF &c) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(preto(), 2.5));
        p.drawEllipse(c, 4.5, 4.5);
        p.setPen(QPen(Qt::white, 1.3));
        p.drawEllipse(c, 4.5, 4.5);
    };
    const double a = m_h * 2 * M_PI;
    alvo(QPointF(m + std::cos(a) * (R + r) / 2, m + std::sin(a) * (R + r) / 2));
    if (m_triangulo) {
        QPointF C, B, K;
        cantos(C, B, K);
        alvo(K + (C - K) * (m_s * m_v) + (B - K) * ((1 - m_s) * m_v));
    } else {
        alvo(QPointF(m - q + m_s * 2 * q, m + q - m_v * 2 * q));
    }
}

void AtritoRoda::toca(const QPointF &e)
{
    const double m = width() / 2.0, R = m - 1, r = R - width() * .1, q = r * .69;
    const QPointF d = e - QPointF(m, m);
    if (m_noAnel) {
        m_h = std::fmod(std::atan2(d.y(), d.x()) / (2 * M_PI) + 1, 1.0);
        // num preto ou cinza, girar a roda já mostra a cor
        if (m_s < .05) m_s = .8;
        if (m_v < .1) m_v = .85;
    } else if (m_triangulo) {
        QPointF C, B, K, x = e;
        cantos(C, B, K);
        double c, b;
        pesos(e, c, b);
        if (c < 0 || b < 0 || c + b > 1) {   // fora do triângulo vale o ponto mais perto da beirada
            double menos = 1e12;
            const QPair<QPointF, QPointF> lados[] = {{C, B}, {B, K}, {K, C}};
            for (const auto &l : lados) {
                const QPointF u = l.second - l.first;
                const QPointF t = l.first + u * qBound(0.0, QPointF::dotProduct(e - l.first, u) / QPointF::dotProduct(u, u), 1.0);
                const double dist = QLineF(e, t).length();
                if (dist < menos) { menos = dist; x = t; }
            }
            pesos(x, c, b);
        }
        c = qBound(0.0, c, 1.0);
        b = qBound(0.0, b, 1.0 - c);
        m_v = qMin(1.0, c + b);
        if (m_v > .002) m_s = qBound(0.0, c / (c + b), 1.0);
    } else {
        m_s = qBound(0.0, (d.x() + q) / (2 * q), 1.0);
        m_v = qBound(0.0, (q - d.y()) / (2 * q), 1.0);
    }
    update();
    Q_EMIT mudou(QColor::fromHsvF(m_h, m_s, m_v));
}

void AtritoRoda::mousePressEvent(QMouseEvent *e)
{
    const double m = width() / 2.0;
    m_noAnel = QLineF(QPointF(m, m), e->pos()).length() > (m - 1 - width() * .1) - 3;
    toca(e->pos());
}

void AtritoRoda::mouseMoveEvent(QMouseEvent *e) { if (e->buttons() & Qt::LeftButton) toca(e->pos()); }

//-------------------------------------------------------------- amostras

AtritoAmostras::AtritoAmostras(int colunas, int largura, QWidget *pai) : QWidget(pai), m_colunas(colunas)
{
    setFixedWidth(largura);
    setCursor(Qt::PointingHandCursor);
}

void AtritoAmostras::setCores(const QStringList &c, const QString &atual)
{
    m_cores = c;
    m_atual = atual;
    const int linhas = (c.size() + m_colunas - 1) / m_colunas;
    setFixedHeight(casa((linhas - 1) * m_colunas).bottom() + 4);
    update();
}

QRect AtritoAmostras::casa(int i) const
{
    const double w = (width() - 4 - (m_colunas - 1) * 2.0) / m_colunas;
    const int c = i % m_colunas, l = i / m_colunas;
    const int x0 = 2 + qRound(c * (w + 2)), x1 = 2 + qRound(c * (w + 2) + w);
    return QRect(x0, 3 + qRound(l * (w + 2)), x1 - x0, qRound(w));
}

void AtritoAmostras::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    int marcada = -1;
    for (int i = 0; i < m_cores.size(); i++) {
        const QRect r = casa(i);
        p.fillRect(r, cores().linha);
        p.fillRect(r.adjusted(1, 1, -1, -1), QColor(m_cores[i]));
        if (marcada < 0 && m_cores[i] == m_atual) marcada = i;
    }
    if (marcada >= 0) {
        const QRect r = casa(marcada);
        p.fillRect(r.adjusted(-3, -3, 3, 3), cores().tinta);
        p.fillRect(r.adjusted(-1, -1, 1, 1), cores().corpo);
        p.fillRect(r, cores().linha);
        p.fillRect(r.adjusted(1, 1, -1, -1), QColor(m_cores[marcada]));
    }
}

void AtritoAmostras::mousePressEvent(QMouseEvent *e)
{
    for (int i = 0; i < m_cores.size(); i++) {
        if (!casa(i).adjusted(0, 0, 2, 2).contains(e->pos())) continue;
        if (e->button() != Qt::RightButton) return Q_EMIT escolheu(QColor(m_cores[i]));
        return Q_EMIT botaoDireito(i, mapToGlobal(e->pos()));
    }
}

//-------------------------------------------------------------- cor

/// A cor em uso e a segunda cor; clicar na segunda troca as duas
class AtritoDuasCores : public QWidget
{
public:
    AtritoDuasCores(AtritoMotor *m, QWidget *pai) : QWidget(pai), m_motor(m) { setCursor(Qt::PointingHandCursor); setToolTip(QStringLiteral("Trocar as duas cores (X)")); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRect a(2, 2, width() - 4, 42), b(2, 50, width() - 4, 40);
        p.fillRect(a.adjusted(-2, -2, 2, 2), cores().tinta);
        p.fillRect(a, cores().corpo);
        p.fillRect(a.adjusted(1, 1, -1, -1), m_motor->cor());
        p.fillRect(b, cores().linha);
        p.fillRect(b.adjusted(1, 1, -1, -1), m_motor->cor2());
        p.setPen(cores().tinta);
        pintaTexto(p, texto(12.5), QRect(2, 97, width() - 2, 16), m_motor->cor().name());
        pintaTexto(p, texto(12.5), QRect(2, 115, width() - 2, 34), QStringLiteral("X troca as duas"), Qt::AlignLeft, 1.15);
    }
    void mousePressEvent(QMouseEvent *) override { m_motor->trocaCores(); }
private:
    AtritoMotor *m_motor;
};

AtritoPainelCor::AtritoPainelCor(AtritoMotor *motor, bool tons, QWidget *pai)
    : QWidget(pai), m_motor(motor), m_tons(tons), m_l(new QVBoxLayout(this))
{
    m_l->setContentsMargins(8, 8, 8, 8);
    m_l->setSpacing(7);
    monta();
    connect(motor, &AtritoMotor::mudouCor, this, &AtritoPainelCor::atualiza);
}

void AtritoPainelCor::monta()
{
    if (m_tons) {
        m_cinzas = new AtritoAmostras(8, 250);
        connect(m_cinzas, &AtritoAmostras::escolheu, m_motor, &AtritoMotor::setCor);
        Botao *troca = new Botao(Botao::Relevo, QStringLiteral("Trocar com a segunda cor"));
        troca->setTamanhoDoTexto(13);
        troca->setLargura(250);
        connect(troca, &Botao::clicked, m_motor, &AtritoMotor::trocaCores);
        Liga *colorida = new Liga(QStringLiteral("Página colorida"), QString(), 250);
        m_l->addWidget(m_cinzas);
        m_l->addWidget(troca);
        m_l->addWidget(colorida);
        connect(colorida, &Liga::clicked, this, [this, colorida] {
            m_colorida = !m_colorida;
            colorida->setLigado(m_colorida);
            if (m_roda) m_roda->parentWidget()->setVisible(m_colorida);
            if (m_salvas) m_salvas->setVisible(m_colorida);
        });
    }
    QWidget *par = new QWidget;
    QHBoxLayout *h = new QHBoxLayout(par);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(9);
    m_roda = new AtritoRoda(150);
    m_duas = new AtritoDuasCores(m_motor, par);
    m_duas->setFixedHeight(150);
    h->addWidget(m_roda);
    h->addWidget(m_duas, 1);
    connect(m_roda, &AtritoRoda::mudou, m_motor, &AtritoMotor::setCor);
    m_paleta = new AtritoAmostras(11, 250);
    connect(m_paleta, &AtritoAmostras::escolheu, m_motor, &AtritoMotor::setCor);
    m_paleta->setToolTip(QStringLiteral("Clique para usar a cor. Botão direito para guardar a cor atual no lugar dela."));
    connect(m_paleta, &AtritoAmostras::botaoDireito, this, &AtritoPainelCor::menuDaPaleta);
    m_recentes = new AtritoAmostras(11, 250);
    connect(m_recentes, &AtritoAmostras::escolheu, m_motor, &AtritoMotor::setCor);
    // as cores guardadas e as usadas há pouco, cada uma com o seu nome
    m_salvas = new QWidget;
    QVBoxLayout *ls = new QVBoxLayout(m_salvas);
    ls->setContentsMargins(0, 0, 0, 0);
    ls->setSpacing(2);
    ls->addWidget(new Rotulo(QStringLiteral("Suas cores · botão direito troca"), texto(12), 250, Rotulo::Fraca));
    ls->addWidget(m_paleta);
    m_rotuloRecentes = new Rotulo(QStringLiteral("Usadas há pouco"), texto(12), 250, Rotulo::Fraca);
    ls->addWidget(m_rotuloRecentes);
    ls->addWidget(m_recentes);
    m_l->addWidget(par);
    m_l->addWidget(m_salvas);
    if (m_tons) {
        par->hide();
        m_salvas->hide();
    }
    connect(m_motor, &AtritoMotor::mudouPaleta, this, &AtritoPainelCor::atualiza);
    atualiza();
}

void AtritoPainelCor::atualiza()
{
    const QString atual = m_motor->cor().name();
    auto lista = [](const char *k) {
        QStringList l;
        for (const QJsonValue &v : AtritoEstado::dados().value(QLatin1String(k)).toArray()) l << v.toString();
        return l;
    };
    if (m_cinzas) m_cinzas->setCores(lista("cinzas"), atual);
    m_roda->setCor(m_motor->cor());
    m_duas->update();
    const QStringList p = m_motor->paleta(), r = m_motor->recentes();
    m_paleta->setCores(p, atual);
    m_recentes->setCores(r, p.contains(atual) ? QString() : atual);
    m_rotuloRecentes->setVisible(!r.isEmpty());
    m_recentes->setVisible(!r.isEmpty());
}

void AtritoPainelCor::menuDaPaleta(int i, const QPoint &onde)
{
    AtritoMotor *m = m_motor;
    const QString cor = m->cor().name();
    ItemDeMenu guarda, volta, todas;
    guarda.nome = QStringLiteral("Guardar a cor atual aqui");
    guarda.vale = m->paleta().value(i) != cor;
    guarda.faz = [m, i, cor] { m->guardaNaPaleta(i, cor); };
    volta.nome = QStringLiteral("Voltar à cor original");
    volta.vale = m->paleta().value(i) != AtritoMotor::paletaDeFabrica().value(i);
    volta.faz = [m, i] { m->guardaNaPaleta(i, AtritoMotor::paletaDeFabrica().value(i)); };
    todas.nome = QStringLiteral("Voltar todas às originais");
    todas.vale = m->paleta() != AtritoMotor::paletaDeFabrica();
    todas.faz = [m] { m->guardaNaPaleta(-1, QString()); };
    Lista *l = new Lista({guarda, volta, todas}, window());
    connect(l, &Lista::fechou, l, &QObject::deleteLater);
    l->abre(onde);
}

//-------------------------------------------------------------- retículas prontas

struct Pronta { int dens, lpi; const char *tipo; };
static const Pronta PRONTAS[] = {{10, 45, "pontos"}, {20, 45, "pontos"}, {30, 45, "pontos"}, {50, 45, "pontos"}, {70, 45, "pontos"},
                                 {30, 30, "pontos"}, {30, 40, "linhas"}, {35, 35, "cruz"}, {25, 40, "areia"}, {60, 40, "grad"}};

AtritoReticulas::AtritoReticulas(QWidget *pai) : QWidget(pai)
{
    setFixedSize(266, 8 + 2 * 52 + 4 + 8);
    setCursor(Qt::PointingHandCursor);
    for (const Pronta &r : PRONTAS) {
        QImage img(44, 30, QImage::Format_RGB32);
        for (int y = 0; y < 30; y++) for (int x = 0; x < 44; x++) {
            const QString t = QLatin1String(r.tipo);
            const double d = t == QLatin1String("grad") ? r.dens / 100.0 * 1.6 * (1 - y / 30.0) : r.dens / 100.0;
            const int v = 255 - qRound(AtritoPagina::tom(t, x, y, d, 260.0 / r.lpi, M_PI / 4) * 238);
            img.setPixel(x, y, qRgb(v, v, v));
        }
        m_amostras << img;
    }
    connect(AtritoEstado::instance(), &AtritoEstado::mudouFerramenta, this, QOverload<>::of(&QWidget::update));
    connect(AtritoEstado::instance(), &AtritoEstado::mudouValor, this, QOverload<>::of(&QWidget::update));
}

QRect AtritoReticulas::casa(int i) const { return QRect(8 + (i % 5) * 50 + (i % 5 ? 0 : 0), 8 + (i / 5) * 56, 47, 52); }

void AtritoReticulas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const AtritoEstado *e = AtritoEstado::instance();
    for (int i = 0; i < m_amostras.size(); i++) {
        const QRect r = casa(i);
        const Pronta &q = PRONTAS[i];
        const QString t = QLatin1String(q.tipo);
        const bool on = e->ferr() == QLatin1String("reticula") && e->tipo() == t
            && e->inteiro(QStringLiteral("dens")) == q.dens && e->inteiro(QStringLiteral("lpi")) == q.lpi;
        if (on) { p.fillRect(r.adjusted(-3, -3, 3, 3), cores().tinta); p.fillRect(r.adjusted(-1, -1, 1, 1), cores().corpo); }
        p.fillRect(r, cores().linha);
        p.fillRect(r.adjusted(1, 1, -1, -1), Qt::white);
        p.drawImage(QRect(r.x() + 1, r.y() + 1, 45, 31), m_amostras[i]);
        p.fillRect(QRect(r.x() + 1, r.y() + 32, 45, 1), preto());
        p.setPen(preto());
        pintaTexto(p, texto(12), QRect(r.x(), r.y() + 34, r.width(), 17), QStringLiteral("%1%").arg(q.dens), Qt::AlignHCenter);
    }
}

void AtritoReticulas::mousePressEvent(QMouseEvent *ev)
{
    for (int i = 0; i < m_amostras.size(); i++) {
        if (!casa(i).contains(ev->pos())) continue;
        const Pronta &q = PRONTAS[i];
        AtritoEstado *e = AtritoEstado::instance();
        const QString t = QLatin1String(q.tipo);
        e->setValorDe(QStringLiteral("reticula"), t, QStringLiteral("dens"), q.dens);
        e->setValorDe(QStringLiteral("reticula"), t, QStringLiteral("lpi"), q.lpi);
        e->escolhe(QStringLiteral("reticula"), t);
        AtritoJanela::instancia()->avisa(QStringLiteral("Agora clique numa área cercada por traço"));
    }
}

//-------------------------------------------------------------- misturador

static QImage &paletaDoMisturador()
{
    static QImage q;
    if (q.isNull()) {
        q = QImage(500, 168, QImage::Format_ARGB32_Premultiplied);
        q.fill(QColor(0xf2, 0xee, 0xe6));
        QPainter p(&q);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        struct M { const char *c; int x, y; };
        for (const M &m : {M{"#d8392b", 70, 46}, M{"#f6c343", 175, 46}, M{"#2f78c4", 280, 46}, M{"#2d5d34", 385, 46}, M{"#5a3320", 450, 118}}) {
            p.save();
            p.translate(m.x, m.y);
            p.rotate(17);
            p.setBrush(QColor(QLatin1String(m.c)));
            p.drawEllipse(QPointF(0, 0), 42, 32);
            p.restore();
        }
    }
    return q;
}

static QList<QImage> &voltasDoMisturador() { static QList<QImage> l; return l; }

static void guardaVolta()
{
    QList<QImage> &l = voltasDoMisturador();
    l << paletaDoMisturador();
    while (l.size() > 30) l.removeFirst();
}

int AtritoMisturador::opacidade() { return KisConfig(true).readEntry<int>("AtritoMisturaOpacidade", 45); }
int AtritoMisturador::forca() { return KisConfig(true).readEntry<int>("AtritoMisturaForca", 50); }
void AtritoMisturador::setOpacidade(int v) { KisConfig(false).writeEntry<int>("AtritoMisturaOpacidade", v); }
void AtritoMisturador::setForca(int v) { KisConfig(false).writeEntry<int>("AtritoMisturaForca", v); }
bool AtritoMisturador::temVolta() { return !voltasDoMisturador().isEmpty(); }

bool AtritoMisturador::desfaz()
{
    if (!temVolta()) return false;
    paletaDoMisturador() = voltasDoMisturador().takeLast();
    update();
    Q_EMIT mudouVolta();
    return true;
}

AtritoMisturador::AtritoMisturador(AtritoMotor *motor, QWidget *pai) : QWidget(pai), m_motor(motor)
{
    setFixedSize(250, 84);
    setCursor(Qt::CrossCursor);
}

void AtritoMisturador::limpa()
{
    guardaVolta();
    paletaDoMisturador() = QImage();
    paletaDoMisturador();
    update();
    Q_EMIT mudouVolta();
}

void AtritoMisturador::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.fillRect(rect(), cores().linha);
    p.drawImage(rect().adjusted(1, 1, -1, -1), paletaDoMisturador());
}

void AtritoMisturador::pegaCor(const QPointF &p)
{
    const QImage &q = paletaDoMisturador();
    m_motor->setCor(q.pixelColor(qBound(0, int(p.x()), q.width() - 1), qBound(0, int(p.y()), q.height() - 1)));
}

void AtritoMisturador::passa(const QPointF &ate)
{
    const int T = 54;
    static const QImage ponta = [] {
        QImage i(T, T, QImage::Format_ARGB32_Premultiplied);
        i.fill(Qt::transparent);
        QPainter p(&i);
        QRadialGradient g(T / 2.0, T / 2.0, T / 2.0);
        g.setColorAt(0, QColor(0, 0, 0, 235));
        g.setColorAt(.75, QColor(0, 0, 0, 200));
        g.setColorAt(1, QColor(0, 0, 0, 0));
        p.fillRect(i.rect(), g);
        return i;
    }();
    // Um passo a cada 4 pixels andados, nem mais nem menos: parar o mouse ou ir devagar não carrega na tinta.
    // Uma passada inteira dá uns 13 passos em cada ponto, e juntos eles somam a opacidade pedida.
    const double L = QLineF(m_ultimo, ate).length(), passo = 4;
    const int n = m_comeco ? 1 : int(L / passo);
    if (n < 1) return;
    QImage &q = paletaDoMisturador();
    const double op = qBound(.01, m_op / 100.0, .99), tinta = m_comeco ? op * .5 : 1 - std::pow(1 - op, 1 / 7.0), suja = m_forca / 100.0 * .26;
    const QPointF de = m_ultimo, vai = L > 0 ? (ate - de) / L * passo : QPointF();
    for (int i = 1; i <= n; i++) {
        const QPointF c = m_comeco ? ate : de + vai * i, o = c - QPointF(T / 2.0, T / 2.0);
        QImage t = m_carga;
        QPainter a(&t);
        a.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        a.drawImage(0, 0, ponta);
        a.end();
        // a ponta vai se sujando com a tinta de baixo
        QPainter d(&m_carga);
        d.setOpacity(suja);
        d.drawImage(QRectF(0, 0, T, T), q, QRectF(o, QSizeF(T, T)));
        d.end();
        QPainter b(&q);
        b.setOpacity(tinta);
        b.drawImage(o, t);
        m_ultimo = c;
    }
    m_comeco = false;
    update();
}

void AtritoMisturador::mousePressEvent(QMouseEvent *e)
{
    const QPointF p = QPointF(e->pos()) * 2;
    if (m_pega || (e->modifiers() & Qt::AltModifier)) return pegaCor(p);
    guardaVolta();
    m_op = opacidade();
    m_forca = forca();
    m_comeco = true;
    m_carga = QImage(54, 54, QImage::Format_ARGB32_Premultiplied);
    m_carga.fill(m_motor->cor());
    m_ultimo = p;
    passa(p);
    Q_EMIT mudouVolta();
}

void AtritoMisturador::mouseMoveEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton)) return;
    const QPointF p = QPointF(e->pos()) * 2;
    if (m_pega || (e->modifiers() & Qt::AltModifier)) pegaCor(p);
    else passa(p);
}

//-------------------------------------------------------------- referência

static QImage &imagemDeReferencia() { static QImage i; return i; }

AtritoReferencia::AtritoReferencia(QWidget *pai) : QWidget(pai)
{
    setFixedSize(266, 112);
    setCursor(Qt::PointingHandCursor);
}

void AtritoReferencia::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRect r = rect().adjusted(8, 8, -8, -8);
    p.fillRect(r, cores().poco);
    p.setPen(QPen(cores().fraca, 1, Qt::DashLine));
    p.drawRect(r.adjusted(0, 0, -1, -1));
    const QImage &img = imagemDeReferencia();
    if (img.isNull()) {
        p.setPen(cores().tinta);
        pintaTexto(p, texto(13.5), QRect(r.x(), r.center().y() - 17, r.width(), 40), QStringLiteral("Clique para abrir\numa foto de referência"), Qt::AlignHCenter);
        return;
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QSize s = img.size().scaled(r.size(), Qt::KeepAspectRatio);
    p.drawImage(QRect(r.center() - QPoint(s.width() / 2, s.height() / 2), s), img);
}

void AtritoReferencia::mouseReleaseEvent(QMouseEvent *)
{
    const QString f = QFileDialog::getOpenFileName(window(), QStringLiteral("Foto de referência"), QString(),
                                                   QStringLiteral("Imagens (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"));
    if (f.isEmpty()) return;
    QImage i(f);
    if (i.isNull()) return AtritoJanela::instancia()->avisa(QStringLiteral("Não consegui abrir essa imagem"));
    imagemDeReferencia() = i.width() > 1600 || i.height() > 1600 ? i.scaled(1600, 1600, Qt::KeepAspectRatio, Qt::SmoothTransformation) : i;
    update();
}

//-------------------------------------------------------------- camadas

static const QString CORTE = QStringLiteral("Corte · ");

static bool prop(KisNodeSP n, const KoID &id) { return n && KisLayerPropertiesIcons::nodeProperty(n, id, false).toBool(); }

static QString nomeDaMistura(const QString &id)
{
    for (const QJsonValue &v : AtritoEstado::dados().value(QLatin1String("misturas")).toArray()) {
        if (v.toObject().value(QLatin1String("id")).toString() == id) return v.toObject().value(QLatin1String("nome")).toString();
    }
    return KoCompositeOpRegistry::instance().getCompositeOpDisplayName(id);
}

/// Rascunho é a camada marcada de azul: aparece na tela e fica fora da exportação
static bool rascunho(KisNodeSP n) { return n && n->colorLabelIndex() == 1; }

AtritoListaDeCamadas::AtritoListaDeCamadas(AtritoMotor *motor, QWidget *pai) : QWidget(pai), m_motor(motor)
{
    setMinimumHeight(47);
    setToolTip(QString());
}

static void junta(KisNodeSP pai, int nivel, QList<AtritoLinhaDeCamada> &l)
{
    for (KisNodeSP n = pai->lastChild(); n; n = n->prevSibling()) {
        if (KisNodeManager::isNodeHidden(n, true) || n->isFakeNode()) continue;
        const bool corte = n->inherits("KisGroupLayer") && n->name().startsWith(CORTE);
        if (!corte) l << AtritoLinhaDeCamada{n, nivel, QImage()};
        junta(n, corte ? nivel : nivel + 1, l);
    }
}

void AtritoListaDeCamadas::refaz(bool comMinis)
{
    const QList<AtritoLinhaDeCamada> antes = m_linhas;
    m_linhas.clear();
    if (KisImageSP img = m_motor->imagem()) junta(img->root(), 0, m_linhas);
    for (AtritoLinhaDeCamada &l : m_linhas) {
        for (const AtritoLinhaDeCamada &a : antes) if (a.no == l.no) l.mini = a.mini;
        if (comMinis || l.mini.isNull()) l.mini = l.no->createThumbnail(180, 216, Qt::KeepAspectRatio).scaled(60, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    setFixedHeight(qMax(47, int(m_linhas.size()) * 47));
    update();
    KisNodeSP ativo = m_motor->vm() ? m_motor->vm()->nodeManager()->activeNode() : KisNodeSP();
    for (int i = 0; i < m_linhas.size(); i++) if (m_linhas[i].no == ativo) Q_EMIT selecionou(i * 47 + 23);
}

int AtritoListaDeCamadas::linhaEm(int y) const { const int i = y / 47; return i >= 0 && i < m_linhas.size() ? i : -1; }

void AtritoListaDeCamadas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Cores &c = cores();
    KisNodeSP ativo = m_motor->vm() ? m_motor->vm()->nodeManager()->activeNode() : KisNodeSP();
    for (int i = 0; i < m_linhas.size(); i++) {
        const AtritoLinhaDeCamada &l = m_linhas[i];
        KisNodeSP n = l.no;
        const QRect r(0, i * 47, width(), 47);
        const bool on = n == ativo, vis = n->visible(), presa = prop(n, KisLayerPropertiesIcons::inheritAlpha);
        if (on) p.fillRect(r, preto());
        int x = 3 + l.nivel * 13;
        if (presa) {
            p.fillRect(QRect(x + 4, r.y(), 3, r.height() - 1), on ? lampada() : c.tinta);
            x += 12;
        }
        const QColor tinta = on ? QColor(Qt::white) : c.tinta;
        pintaIcone(p, vis ? QStringLiteral("olho") : QStringLiteral("olhofechado"), QRectF(x + 4, r.y() + 13, 20, 20), tinta, on ? preto() : c.ifundo);
        x += 35;
        p.setOpacity(vis ? 1 : .45);
        const QRect q(x, r.y() + 4, 32, 38);
        p.fillRect(q, c.linha);
        p.fillRect(q.adjusted(1, 1, -1, -1), Qt::white);
        if (!l.mini.isNull()) {
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            const QSize s = l.mini.size().scaled(30, 36, Qt::KeepAspectRatio);
            p.drawImage(QRect(q.x() + 1 + (30 - s.width()) / 2, q.y() + 1 + (36 - s.height()) / 2, s.width(), s.height()), l.mini);
        }
        x += 39;
        p.setPen(tinta);
        const bool trava = n->userLocked(), alfa = prop(n, KisLayerPropertiesIcons::alphaLocked);
        const int larg = width() - x - (trava || alfa ? 26 : 8);
        const QFont f = texto(13.5, true);
        p.setFont(f);
        p.drawText(QPointF(x, r.y() + 21), QFontMetricsF(f).elidedText(n->name(), Qt::ElideRight, larg));
        p.setOpacity(1);
        QString sub;
        if (n->name() == QLatin1String("Quadros") && n->inherits("KisShapeLayer")) sub = QStringLiteral("Bordas e calhas");
        else if (n->name() == QStringLiteral("Balões e texto")) sub = QStringLiteral("Texto editável");
        else if (rascunho(n)) sub = QStringLiteral("Rascunho · não exporta");
        else if (n->inherits("KisMask")) sub = QStringLiteral("Máscara");
        else sub = QStringLiteral("%1 · %2%").arg(nomeDaMistura(n->compositeOpId())).arg(qRound(n->opacity() / 2.55));
        const QFont g = texto(12);
        p.setFont(g);
        p.setPen(on ? QColor(0xe0, 0xe0, 0xe0) : c.fraca);
        p.drawText(QPointF(x, r.y() + 36), QFontMetricsF(g).elidedText(sub, Qt::ElideRight, larg));
        if (trava || alfa) pintaIcone(p, trava ? QStringLiteral("cadeado") : QStringLiteral("alfa"), QRectF(width() - 23, r.y() + 15, 16, 16), tinta, on ? preto() : c.ifundo);
        p.fillRect(QRect(0, r.bottom(), width(), 1), c.fio);
        if (i == m_alvo && m_alvo != m_pega) {
            p.fillRect(QRect(0, r.y(), width(), 5), preto());
            p.fillRect(QRect(0, r.y(), width(), 3), lampada());
        }
    }
}

void AtritoListaDeCamadas::mousePressEvent(QMouseEvent *e)
{
    const int i = linhaEm(e->pos().y());
    if (i < 0) return;
    KisNodeSP n = m_linhas[i].no;
    const int x0 = 3 + m_linhas[i].nivel * 13 + (prop(n, KisLayerPropertiesIcons::inheritAlpha) ? 12 : 0);
    if (e->button() == Qt::LeftButton && e->pos().x() < x0 + 30) {
        KisLayerPropertiesIcons::setNodePropertyAutoUndo(n, KisLayerPropertiesIcons::visible, !n->visible(), m_motor->imagem());
        update();
        return;
    }
    m_motor->vm()->nodeManager()->slotNonUiActivatedNode(n);
    if (e->button() == Qt::LeftButton) { m_pega = i; m_y0 = e->pos().y(); }
    update();
}

void AtritoListaDeCamadas::mouseMoveEvent(QMouseEvent *e)
{
    if (m_pega < 0 || qAbs(e->pos().y() - m_y0) < 8) return;
    const int i = linhaEm(e->pos().y());
    if (i != m_alvo) { m_alvo = i; update(); }
}

void AtritoListaDeCamadas::mouseReleaseEvent(QMouseEvent *)
{
    const int de = m_pega, para = m_alvo;
    m_pega = m_alvo = -1;
    update();
    if (de < 0 || para < 0 || de == para) return;
    KisNodeSP n = m_linhas[de].no, a = m_linhas[para].no;
    for (KisNodeSP p = a; p; p = p->parent()) if (p == n) return;   // não cabe dentro dela mesma
    if (n->inherits("KisMask") != a->inherits("KisMask")) return;
    // soltar embaixo põe embaixo; soltar em cima põe em cima
    KisNodeSP acimaDe = para < de ? a : a->prevSibling();
    if (acimaDe == n) acimaDe = n->prevSibling();
    m_motor->vm()->nodeManager()->moveNodesDirect({n}, a->parent(), acimaDe);
}

void AtritoListaDeCamadas::mouseDoubleClickEvent(QMouseEvent *e) { renomeia(linhaEm(e->pos().y())); }

void AtritoListaDeCamadas::renomeiaAtiva()
{
    KisNodeSP ativo = m_motor->vm() ? m_motor->vm()->nodeManager()->activeNode() : KisNodeSP();
    for (int i = 0; i < m_linhas.size(); i++) if (m_linhas[i].no == ativo) return renomeia(i);
}

void AtritoListaDeCamadas::renomeia(int i)
{
    if (i < 0) return;
    KisNodeSP n = m_linhas[i].no;
    QLineEdit *l = new QLineEdit(n->name(), this);
    const int x = 74 + m_linhas[i].nivel * 13;
    l->setGeometry(x, i * 47 + 10, width() - x - 6, 27);
    l->show();
    l->selectAll();
    l->setFocus();
    connect(l, &QLineEdit::editingFinished, this, [this, l, n] {
        const QString t = l->text().trimmed();
        l->disconnect(this);
        l->hide();
        l->deleteLater();
        if (!t.isEmpty() && t != n->name()) m_motor->vm()->nodeManager()->setNodeName(n, t);
    });
}

void AtritoListaDeCamadas::contextMenuEvent(QContextMenuEvent *e)
{
    if (linhaEm(e->pos().y()) < 0) return;
    AtritoJanela *j = AtritoJanela::instancia();
    QList<ItemDeMenu> itens;
    auto poe = [&](const QString &nome, const QString &icone, const QString &cmd) {
        ItemDeMenu i;
        i.nome = nome;
        i.icone = icone;
        i.faz = [j, cmd] { j->roda(cmd); };
        itens << i;
    };
    poe(QStringLiteral("Nova camada"), QStringLiteral("novo"), QStringLiteral("cnova"));
    poe(QStringLiteral("Nova pasta"), QString(), QStringLiteral("pasta"));
    poe(QStringLiteral("Mudar o nome"), QStringLiteral("texto"), QStringLiteral("crenome"));
    poe(QStringLiteral("Duplicar"), QStringLiteral("duplicar"), QStringLiteral("cdup"));
    poe(QStringLiteral("Juntar com a de baixo"), QStringLiteral("mesclar"), QStringLiteral("cmescla"));
    poe(QStringLiteral("Prender na camada de baixo"), QStringLiteral("recortar"), QStringLiteral("crec"));
    poe(QStringLiteral("Selecionar o desenho da camada"), QString(), QStringLiteral("scam"));
    poe(QStringLiteral("Apagar"), QStringLiteral("lixeira"), QStringLiteral("capaga"));
    (new Lista(itens, this))->abre(e->globalPos());
}

AtritoPainelCamadas::AtritoPainelCamadas(AtritoMotor *motor, QWidget *pai) : QWidget(pai), m_motor(motor)
{
    QVBoxLayout *l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    QWidget *topo = new QWidget;
    QHBoxLayout *t = new QHBoxLayout(topo);
    t->setContentsMargins(8, 0, 8, 3);
    t->setSpacing(8);
    m_modo = new QComboBox;
    m_modo->setFixedSize(108, 28);
    m_modo->setFont(texto(14));
    m_modo->setFocusPolicy(Qt::NoFocus);
    for (const QJsonValue &v : AtritoEstado::dados().value(QLatin1String("misturas")).toArray()) {
        m_modo->addItem(v.toObject().value(QLatin1String("nome")).toString(), v.toObject().value(QLatin1String("id")).toString());
    }
    m_op = new Faixa(QStringLiteral("Opacidade"), 0, 100, QStringLiteral("%"), 1, QString(), 134);
    t->addWidget(m_modo, 0, Qt::AlignVCenter);
    t->addWidget(m_op);
    l->addWidget(topo);

    m_rola = new Rolagem(true);
    m_lista = new AtritoListaDeCamadas(motor);
    m_rola->setConteudo(m_lista);
    m_rola->setMinimumHeight(72);
    QHBoxLayout *meio = new QHBoxLayout;
    meio->setContentsMargins(8, 0, 8, 0);
    meio->addWidget(m_rola);
    l->addLayout(meio, 1);

    QWidget *bot = new QWidget;
    QHBoxLayout *b = new QHBoxLayout(bot);
    b->setContentsMargins(8, 6, 8, 7);
    b->setSpacing(4);
    const QStringList bots[] = {{QStringLiteral("cnova"), QStringLiteral("Nova"), QStringLiteral("novo")}, {QStringLiteral("cdup"), QStringLiteral("Duplicar"), QStringLiteral("duplicar")},
                                {QStringLiteral("cmescla"), QStringLiteral("Juntar"), QStringLiteral("mesclar")}, {QStringLiteral("capaga"), QStringLiteral("Apagar"), QStringLiteral("lixeira")}};
    for (const QStringList &x : bots) {
        Botao *q = new Botao(Botao::Coluna, x[1], x[2]);
        q->setLargura(59);
        connect(q, &Botao::clicked, this, [x] { AtritoJanela::instancia()->roda(x[0]); });
        b->addWidget(q);
    }
    l->addWidget(bot);

    Painel *ef = new Painel(QStringLiteral("Opções e efeitos da camada"));
    ef->setFechado(true);
    ef->miolo()->setContentsMargins(9, 4, 9, 9);
    auto liga = [&](const QString &k, const QString &nome, std::function<void()> f) {
        Liga *g = new Liga(nome, QString(), 246);
        connect(g, &Liga::clicked, this, f);
        m_ligas.insert(k, g);
        ef->miolo()->addWidget(g);
    };
    auto cmd = [](const QString &c) { return [c] { AtritoJanela::instancia()->roda(c); }; };
    liga(QStringLiteral("crec"), QStringLiteral("Prender na camada de baixo"), cmd(QStringLiteral("crec")));
    liga(QStringLiteral("calfa"), QStringLiteral("Pintar só onde já tem tinta"), cmd(QStringLiteral("calfa")));
    liga(QStringLiteral("ctrava"), QStringLiteral("Travar"), cmd(QStringLiteral("ctrava")));
    liga(QStringLiteral("crasc"), QStringLiteral("É rascunho, não exporta"), cmd(QStringLiteral("crasc")));
    liga(QStringLiteral("efborda"), QStringLiteral("Efeito: borda em volta"), cmd(QStringLiteral("efborda")));
    m_borda = new Faixa(QStringLiteral("Largura"), 1, 80, QStringLiteral("px"), 1.5, QString(), 246);
    ef->miolo()->addWidget(m_borda);
    liga(QStringLiteral("efcor"), QStringLiteral("Efeito: uma cor só (a cor atual)"), cmd(QStringLiteral("efcor")));
    l->addWidget(ef);
    connect(ef, &Painel::mudou, this, [this, ef](bool fechado) {
        // aberto, ele cresce para baixo: a coluna rola até ele aparecer
        if (fechado) return;
        for (QWidget *w = parentWidget(); w; w = w->parentWidget()) {
            if (Rolagem *r = qobject_cast<Rolagem *>(w)) { QTimer::singleShot(30, r, [r, ef] { r->ensureWidgetVisible(ef, 0, 0); }); break; }
        }
    });

    connect(m_modo, QOverload<int>::of(&QComboBox::activated), this, [this](int i) {
        KisNodeSP n = m_motor->vm()->nodeManager()->activeNode();
        if (n) m_motor->vm()->nodeManager()->setNodeCompositeOp(n, n->colorSpace()->compositeOp(m_modo->itemData(i).toString()));
    });
    connect(m_op, &Faixa::mudou, this, [this](int v) {
        if (KisNodeSP n = m_motor->vm()->nodeManager()->activeNode()) m_motor->vm()->nodeManager()->setNodeOpacity(n, qRound(v * 2.55));
    });
    connect(m_borda, &Faixa::soltou, this, [](int) { AtritoJanela::instancia()->roda(QStringLiteral("efborda+")); });
    m_borda->setObjectName(QStringLiteral("atritoBordaDaCamada"));
    connect(m_lista, &AtritoListaDeCamadas::selecionou, this, [this](int y) { m_rola->ensureVisible(10, y, 0, 24); });
    connect(motor, &AtritoMotor::mudouCamada, this, &AtritoPainelCamadas::atualiza);
    connect(motor, &AtritoMotor::mudouDocumento, this, &AtritoPainelCamadas::atualizaMinis);
    connect(motor, &AtritoMotor::mudouImagem, this, &AtritoPainelCamadas::atualizaMinis);
    atualizaMinis();
}

void AtritoPainelCamadas::atualizaMinis()
{
    m_lista->refaz(true);
    atualiza();
}

void AtritoPainelCamadas::atualiza()
{
    m_lista->refaz(false);
    KisNodeSP n = m_motor->vm() && m_motor->imagem() ? m_motor->vm()->nodeManager()->activeNode() : KisNodeSP();
    setEnabled(n);
    if (!n) return;
    int i = m_modo->findData(n->compositeOpId());
    if (i < 0) {   // uma mistura do motor que não está na lista curta
        m_modo->addItem(nomeDaMistura(n->compositeOpId()), n->compositeOpId());
        i = m_modo->count() - 1;
    }
    m_modo->setCurrentIndex(i);
    m_op->setValor(qRound(n->opacity() / 2.55));
    KisLayerSP camada = qobject_cast<KisLayer *>(n.data());
    KisPSDLayerStyleSP st = camada ? camada->layerStyle() : KisPSDLayerStyleSP();
    const bool borda = st && st->stroke()->effectEnabled(), cor = st && st->colorOverlay()->effectEnabled();
    m_ligas[QStringLiteral("crec")]->setLigado(prop(n, KisLayerPropertiesIcons::inheritAlpha));
    m_ligas[QStringLiteral("calfa")]->setLigado(prop(n, KisLayerPropertiesIcons::alphaLocked));
    m_ligas[QStringLiteral("ctrava")]->setLigado(n->userLocked());
    m_ligas[QStringLiteral("crasc")]->setLigado(rascunho(n));
    m_ligas[QStringLiteral("efborda")]->setLigado(borda);
    m_ligas[QStringLiteral("efcor")]->setLigado(cor);
    const bool temBorda = borda;
    if (temBorda && m_borda->isHidden()) {
        for (QWidget *w = parentWidget(); w; w = w->parentWidget()) {
            if (Rolagem *r = qobject_cast<Rolagem *>(w)) { QTimer::singleShot(30, r, [r, this] { r->ensureWidgetVisible(m_borda, 0, 12); }); break; }
        }
    }
    m_borda->setVisible(temBorda);
    if (borda) m_borda->setValor(st->stroke()->size());
}

//-------------------------------------------------------------- páginas

AtritoTira::AtritoTira(AtritoMotor *motor, QWidget *pai) : QWidget(pai), m_motor(motor)
{
    setFixedHeight(106);
    QHBoxLayout *l = new QHBoxLayout(this);
    l->setContentsMargins(8, 1, 8, 0);
    l->setSpacing(8);
    m_dentro = new QWidget;
    Rolagem *r = new Rolagem;
    r->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    r->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    r->setConteudo(m_dentro);
    l->addWidget(r, 1);
    QGridLayout *g = new QGridLayout;
    g->setSpacing(4);
    const QStringList b[] = {{QStringLiteral("Página"), QStringLiteral("mais"), QStringLiteral("pnova")}, {QStringLiteral("Duplicar"), QString(), QStringLiteral("pdup")},
                             {QStringLiteral("Modelos"), QString(), QStringLiteral("modelos")}, {QStringLiteral("Fechar"), QString(), QStringLiteral("papaga")}};
    Botao *todas = new Botao(Botao::Relevo, QStringLiteral("Ver todas as páginas"));
    todas->setTamanhoDoTexto(13);
    connect(todas, &Botao::clicked, this, [] { AtritoJanela::instancia()->roda(QStringLiteral("paginas")); });
    g->addWidget(todas, 2, 0, 1, 2);
    for (int i = 0; i < 4; i++) {
        Botao *q = new Botao(Botao::Relevo, b[i][0], b[i][1]);
        q->setTamanhoDoTexto(13);
        q->setLargura(i % 2 ? 74 : 84);
        const QString c = b[i][2];
        connect(q, &Botao::clicked, this, [c] { AtritoJanela::instancia()->roda(c); });
        g->addWidget(q, i / 2, i % 2);
    }
    QVBoxLayout *lado = new QVBoxLayout;
    lado->addStretch(1);
    lado->addLayout(g);
    lado->addStretch(1);
    l->addLayout(lado);
    connect(KisPart::instance(), SIGNAL(documentOpened(QString)), this, SLOT(refaz()));
    connect(KisPart::instance(), SIGNAL(documentClosed(QString)), this, SLOT(refaz()));
    connect(motor, &AtritoMotor::mudouDocumento, this, &AtritoTira::refaz);
    connect(motor, &AtritoMotor::mudouImagem, this, &AtritoTira::atualizaAtual);
}

static QList<QPointer<KisDocument>> &ordemDasPaginas() { static QList<QPointer<KisDocument>> o; return o; }

void AtritoTira::setOrdem(const QList<KisDocument *> &ordem)
{
    ordemDasPaginas().clear();
    for (KisDocument *d : ordem) ordemDasPaginas() << QPointer<KisDocument>(d);
}

QList<KisDocument *> AtritoTira::paginas(AtritoMotor *motor)
{
    QList<KisDocument *> l;
    for (QPointer<KisView> v : KisPart::instance()->views()) {
        if (v && v->mainWindow() == motor->janela() && !l.contains(v->document())) l << v->document();
    }
    // as arrumadas à mão vêm primeiro, na ordem delas; as novas entram no fim
    QList<KisDocument *> r;
    for (const QPointer<KisDocument> &d : ordemDasPaginas()) if (d && l.removeAll(d.data())) r << d.data();
    l = r + l;
    return l;
}

/// A miniatura de uma página, com o número embaixo
class AtritoPagininha : public QAbstractButton
{
public:
    AtritoPagininha(KisDocument *d, int n) : m_doc(d), m_n(n)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        refaz();
    }
    void refaz()
    {
        if (!m_doc || !m_doc->image()) return;
        const QSize s = m_doc->image()->size().scaled(400, 140, Qt::KeepAspectRatio);
        QImage f(s, QImage::Format_RGB32);
        f.fill(Qt::white);
        QPainter(&f).drawImage(0, 0, m_doc->image()->convertToQImage(s, nullptr));
        m_img = f;
        setFixedSize(s.width() / 2 + 8, 95);
        update();
    }
    void setAtual(bool v) { m_atual = v; update(); }
    QPointer<KisDocument> doc() const { return m_doc; }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRect r(4, 5, width() - 8, 70);
        if (m_atual) p.fillRect(r.adjusted(-3, -3, 3, 3), AtritoLook::graphite() ? QColor(Qt::white) : preto());
        p.fillRect(r, cores().linha);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(r.adjusted(1, 1, -1, -1), m_img);
        const QRect n(width() / 2 - 11, 78, 22, 16);
        if (m_atual) p.fillRect(n, preto());
        p.setPen(m_atual ? QColor(Qt::white) : cores().tinta);
        pintaTexto(p, texto(12.5), n, QString::number(m_n), Qt::AlignHCenter);
    }
private:
    QPointer<KisDocument> m_doc;
    QImage m_img;
    int m_n;
    bool m_atual {false};
};

void AtritoTira::refaz()
{
    delete m_dentro->layout();
    qDeleteAll(m_dentro->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly));
    QHBoxLayout *l = new QHBoxLayout(m_dentro);
    l->setContentsMargins(0, 3, 0, 0);
    l->setSpacing(3);
    int n = 1;
    for (KisDocument *d : paginas(m_motor)) {
        AtritoPagininha *b = new AtritoPagininha(d, n++);
        b->setAtual(d == m_motor->documento());
        b->setToolTip(AtritoJanela::instancia() ? AtritoJanela::instancia()->nomeDoArquivo(d) : QString());
        QPointer<KisDocument> doc(d);
        connect(b, &QAbstractButton::clicked, this, [this, doc] {
            if (doc) m_motor->mostra(doc);
        });
        l->addWidget(b, 0, Qt::AlignTop);
    }
    l->addStretch(1);
}

void AtritoTira::atualizaAtual()
{
    if (!isVisible()) return;
    for (QWidget *w : m_dentro->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
        AtritoPagininha *b = dynamic_cast<AtritoPagininha *>(w);
        if (b && b->doc() == m_motor->documento()) b->refaz();
    }
}

//-------------------------------------------------------------- todas as páginas

AtritoMesa::AtritoMesa(AtritoMotor *motor, QWidget *pai) : QWidget(pai), m_motor(motor)
{
    setMouseTracking(true);
    for (KisDocument *d : AtritoTira::paginas(motor)) {
        Folha f;
        f.doc = d;
        if (KisImageSP i = d->image()) {
            const QSize s = i->size().scaled(1400, 900, Qt::KeepAspectRatio);
            f.img = QImage(s, QImage::Format_RGB32);
            f.img.fill(Qt::white);
            QPainter(&f.img).drawImage(0, 0, i->convertToQImage(s, nullptr));
        }
        m_folhas << f;
    }
}

void AtritoMesa::setAlturaDaPagina(int h) { m_alt = qBound(160, h, 900); arruma(m_larg); }
void AtritoMesa::setCapa(bool v) { m_capa = v; arruma(m_larg); }

void AtritoMesa::arruma(int largura)
{
    m_larg = largura;
    const int vao = 34, pe = 30;
    auto larg = [&](int i) { const QSize s = m_folhas[i].img.size(); return s.height() > 0 ? qMax(40, qRound(m_alt * double(s.width()) / s.height())) : m_alt * 2 / 3; };
    // os pares: com capa, a página 1 fica sozinha do lado direito
    QList<QPair<int, int>> pares;
    int i = 0;
    if (m_capa && !m_folhas.isEmpty()) { pares << qMakePair(-1, 0); i = 1; }
    for (; i < m_folhas.size(); i += 2) pares << qMakePair(i, i + 1 < m_folhas.size() ? i + 1 : -1);
    int x = 20, y = 18, fim = 20;
    for (const auto &p : pares) {
        const int a = p.first >= 0 ? larg(p.first) : larg(p.second), b = p.second >= 0 ? larg(p.second) : larg(p.first);
        if (x > 20 && x + a + b + 20 > largura) { x = 20; y += m_alt + pe + 14; }
        if (p.first >= 0) m_folhas[p.first].r = QRect(x, y, a, m_alt);
        if (p.second >= 0) m_folhas[p.second].r = QRect(x + a, y, b, m_alt);
        fim = qMax(fim, x + a + b);
        x += a + b + vao;
    }
    // o conjunto fica no meio da tela
    for (Folha &f : m_folhas) f.r.translate(qMax(0, (largura - fim - 20) / 2), 0);
    setMinimumHeight(y + m_alt + pe + 10);
    update();
}

void AtritoMesa::resizeEvent(QResizeEvent *) { if (width() != m_larg) arruma(width()); }

int AtritoMesa::paginaEm(const QPoint &p) const
{
    for (int i = 0; i < m_folhas.size(); i++) if (m_folhas[i].r.adjusted(0, 0, 0, 26).contains(p)) return i;
    return -1;
}

int AtritoMesa::vagaEm(const QPoint &p) const
{
    int melhor = -1;
    double menos = 1e12;
    for (int i = 0; i < m_folhas.size(); i++) {
        const QRect r = m_folhas[i].r;
        const double d = QLineF(p, r.center()).length();
        if (d < menos) { menos = d; melhor = p.x() < r.center().x() ? i : i + 1; }
    }
    return melhor;
}

void AtritoMesa::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.fillRect(rect(), cores().palco);
    for (int i = 0; i < m_folhas.size(); i++) {
        const Folha &f = m_folhas[i];
        const bool atual = f.doc == m_motor->documento();
        p.setOpacity(m_arrasta && i == m_pega ? .35 : 1);
        p.fillRect(f.r.adjusted(-1, -1, 1, 1), cores().linha);
        p.drawImage(f.r, f.img);
        if (atual || i == m_sobre) {
            p.setPen(QPen(atual ? preto() : cores().linha, 3));
            p.drawRect(f.r.adjusted(1, 1, -2, -2));
        }
        const QRect n(f.r.center().x() - 16, f.r.bottom() + 6, 32, 19);
        if (atual) p.fillRect(n, preto());
        p.setPen(atual ? QColor(Qt::white) : cores().tinta);
        pintaTexto(p, texto(14, atual), n, QString::number(i + 1), Qt::AlignHCenter);
    }
    p.setOpacity(1);
    if (!m_arrasta || m_pega < 0) return;
    if (m_vaga >= 0) {   // onde a página vai cair
        const bool fim = m_vaga >= m_folhas.size();
        const QRect r = m_folhas[fim ? m_folhas.size() - 1 : m_vaga].r;
        const QRect barra((fim ? r.right() : r.left()) - 4, r.top() - 6, 8, r.height() + 12);
        p.fillRect(barra, preto());
        p.fillRect(barra.adjusted(2, 2, -2, -2), QColor(0xed, 0xff, 0x00));
    }
    const QSize s = m_folhas[m_pega].r.size().scaled(220, 220, Qt::KeepAspectRatio);
    const QRect solta(m_agora - QPoint(s.width() / 2, s.height() / 2), s);
    p.fillRect(solta.adjusted(-2, -2, 4, 4), preto());
    p.drawImage(solta, m_folhas[m_pega].img);
}

void AtritoMesa::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) return;
    m_pega = paginaEm(e->pos());
    m_ini = m_agora = e->pos();
    m_arrasta = false;
}

void AtritoMesa::mouseMoveEvent(QMouseEvent *e)
{
    m_agora = e->pos();
    if (m_pega >= 0 && (e->buttons() & Qt::LeftButton)) {
        if (!m_arrasta && (m_agora - m_ini).manhattanLength() > 10 && m_folhas.size() > 1) { m_arrasta = true; setCursor(Qt::ClosedHandCursor); }
        if (m_arrasta) {
            m_vaga = vagaEm(m_agora);
            for (QWidget *w = parentWidget(); w; w = w->parentWidget()) if (Rolagem *r = qobject_cast<Rolagem *>(w)) { r->ensureVisible(m_agora.x(), m_agora.y(), 0, 50); break; }
            update();
        }
        return;
    }
    const int s = paginaEm(m_agora);
    if (s != m_sobre) { m_sobre = s; setCursor(s >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor); update(); }
}

void AtritoMesa::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) return;
    const int de = m_pega, para = m_vaga;
    const bool arrastou = m_arrasta;
    m_pega = m_vaga = -1;
    m_arrasta = false;
    setCursor(Qt::ArrowCursor);
    if (de < 0) return;
    if (!arrastou) {
        if (paginaEm(e->pos()) == de) Q_EMIT escolheu(de);
        return;
    }
    if (para >= 0 && para != de && para != de + 1) {
        m_folhas.insert(para > de ? para - 1 : para, m_folhas.takeAt(de));
        QList<KisDocument *> o;
        for (const Folha &f : m_folhas) if (f.doc) o << f.doc.data();
        AtritoTira::setOrdem(o);
        arruma(m_larg);
        m_sobre = paginaEm(e->pos());
        Q_EMIT mudouOrdem();
    }
    update();
}

void AtritoMesa::leaveEvent(QEvent *) { m_sobre = -1; update(); }

//-------------------------------------------------------------- tela inicial

/// O cartão de cada aba, com o desenho em cima
class AtritoCartao : public QAbstractButton
{
public:
    AtritoCartao(const QString &aba, const QString &sobre, int altura) : m_sobreT(sobre), m_alt(altura)
    {
        const QJsonObject a = AtritoEstado::aba(aba);
        m_nome = a.value(QLatin1String("nome")).toString();
        m_icone = a.value(QLatin1String("icone")).toString();
        m_capa = QImage(QStringLiteral(":/atrito/interface/capa_%1.png").arg(aba));
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        setFocusPolicy(Qt::NoFocus);
        setMinimumHeight(altura + 82);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    void setLigado(bool v) { m_on = v; }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const Cores &c = cores();
        if (m_on) { p.fillRect(rect(), c.linha); p.fillRect(rect().adjusted(1, 1, -1, -1), preto()); }
        else relevo(p, rect(), underMouse() ? c.corpo2 : c.corpo);
        const QRect r(1, 1, width() - 2, m_alt);
        if (!m_capa.isNull()) {
            // enche o espaço sem deformar
            const double k = qMax(r.width() / double(m_capa.width()), r.height() / double(m_capa.height()));
            const QSizeF s(r.width() / k, r.height() / k);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(QRectF(r), m_capa, QRectF(QPointF((m_capa.width() - s.width()) / 2, (m_capa.height() - s.height()) / 2), s));
        }
        p.fillRect(QRect(1, m_alt + 1, width() - 2, 1), c.linha);
        const QColor tinta = m_on ? QColor(Qt::white) : c.tinta;
        pintaIcone(p, m_icone, QRectF(15, m_alt + 13, 26, 26), tinta, m_on ? preto() : c.ifundo);
        p.setPen(tinta);
        const QFont f = boldonse(13.5);
        p.setFont(f);
        p.drawText(QPointF(52, m_alt + 26 + QFontMetricsF(f).capHeight() / 2), m_nome);
        pintaTexto(p, texto(14.5), QRect(52, m_alt + 41, width() - 90, 40), m_sobreT);
        if (m_on) p.fillRect(QRect(width() - 25, height() - 28, 10, 10), lampada());
    }
private:
    QString m_nome, m_icone, m_sobreT;
    QImage m_capa;
    int m_alt;
    bool m_on {false};
};

class AtritoBotaoTamanho : public QAbstractButton
{
public:
    AtritoBotaoTamanho(const QJsonObject &t, bool on) : m_on(on)
    {
        m_nome = t.value(QLatin1String("nome")).toString();
        m_w = t.value(QLatin1String("w")).toDouble();
        m_h = t.value(QLatin1String("h")).toDouble();
        m_sub = QStringLiteral("%1 × %2 %3").arg(m_w).arg(m_h).arg(t.value(QLatin1String("un")).toString());
        const int w = qCeil(qMax(QFontMetricsF(texto(14.5)).horizontalAdvance(m_nome), QFontMetricsF(texto(13)).horizontalAdvance(m_sub)));
        const double e = 30 / qMax(m_w, m_h);
        m_iw = qMax(7, qRound(m_w * e));
        m_ih = qMax(7, qRound(m_h * e));
        setFixedSize(14 + m_iw + 11 + w + 15, 51);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        setFocusPolicy(Qt::NoFocus);
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const Cores &c = cores();
        if (m_on) { p.fillRect(rect(), c.linha); p.fillRect(rect().adjusted(1, 1, -1, -1), preto()); }
        else relevo(p, rect(), underMouse() ? c.corpo2 : c.corpo);
        const QRect f(14, (height() - m_ih) / 2, m_iw, m_ih);
        p.fillRect(f, preto());
        p.fillRect(f.adjusted(1, 1, -1, -1), Qt::white);
        p.setPen(m_on ? QColor(Qt::white) : c.tinta);
        pintaTexto(p, texto(14.5), QRect(14 + m_iw + 11, 8, width(), 18), m_nome, Qt::AlignLeft, 1.2);
        p.setOpacity(.8);
        pintaTexto(p, texto(13), QRect(14 + m_iw + 11, 26, width(), 17), m_sub, Qt::AlignLeft, 1.2);
    }
private:
    QString m_nome, m_sub;
    double m_w, m_h;
    int m_iw, m_ih;
    bool m_on;
};

class AtritoCaixaNova : public QWidget
{
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), cores().linha);
        p.fillRect(rect().adjusted(1, 1, -1, -1), cores().corpo2);
    }
};

AtritoInicio::AtritoInicio(AtritoMotor *motor, QWidget *pai)
    : QWidget(pai), m_motor(motor), m_aba(AtritoEstado::instance()->abaAtual()), m_rola(new Rolagem)
{
    QVBoxLayout *l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(m_rola);
    refaz();
}

void AtritoInicio::paintEvent(QPaintEvent *) { QPainter(this).fillRect(rect(), cores().corpo); }
void AtritoInicio::resizeEvent(QResizeEvent *) { if (isVisible()) refaz(); }

void AtritoInicio::refaz()
{
    QWidget *w = new QWidget;
    QVBoxLayout *l = new QVBoxLayout(w);
    const int margem = qBound(16, width() / 25, 56);
    l->setContentsMargins(margem, qBound(16, height() / 32, 34), margem, 24);
    l->setSpacing(0);
    // a versão fica no alto, à direita: é a primeira coisa a conferir quando alguém relata um problema
    QHBoxLayout *cabeca = new QHBoxLayout;
    cabeca->setSpacing(12);
    Rotulo *versao = new Rotulo(QStringLiteral("Versão ") + QStringLiteral(ATRITO_ILLUSTRA_VERSION_STRING), texto(15, true));
    versao->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    versao->setMinimumWidth(versao->sizeHint().width());
    cabeca->addWidget(new Rotulo(QStringLiteral("O que você vai fazer hoje?"), boldonse(qBound(20.0, width() * .023, 29.0))), 1);
    cabeca->addWidget(versao);
    l->addLayout(cabeca);
    l->addSpacing(6);
    l->addWidget(new Rotulo(QStringLiteral("Cada escolha abre com as ferramentas certas já à mão. Dá para trocar depois, nas três abas do topo."), texto(16)));
    l->addSpacing(16);

    QHBoxLayout *tres = new QHBoxLayout;
    tres->setSpacing(14);
    const QPair<const char *, const char *> abas[] = {{"ilustracao", "Personagem, capa, pôster, post. Traço limpo e cor."},
        {"quadrinhos", "Páginas com requadros, balões, retículas e linhas de ação."}, {"pintura", "Óleo e aquarela que misturam na tela, como tinta."}};
    for (const auto &a : abas) {
        const QString id = QLatin1String(a.first);
        AtritoCartao *c = new AtritoCartao(id, QString::fromUtf8(a.second), qBound(130, int(height() * .34), 380));
        c->setLigado(id == m_aba);
        connect(c, &QAbstractButton::clicked, this, [this, id] { m_aba = id; m_tam = 0; refaz(); });
        tres->addWidget(c, 1);
    }
    l->addLayout(tres);
    l->addSpacing(16);

    AtritoCaixaNova *nova = new AtritoCaixaNova;
    QVBoxLayout *n = new QVBoxLayout(nova);
    n->setContentsMargins(15, 14, 15, 14);
    n->setSpacing(10);
    n->addWidget(new Rotulo(QStringLiteral("Tamanho"), texto(16, true)));
    QWidget *tams = new QWidget;
    Fluxo *f = new Fluxo(tams, 9);
    const QJsonArray lista = AtritoEstado::dados().value(QLatin1String("tamanhos")).toObject().value(m_aba).toArray();
    m_tam = qMin(m_tam, int(lista.size()) - 1);
    for (int i = 0; i < lista.size(); i++) {
        AtritoBotaoTamanho *b = new AtritoBotaoTamanho(lista[i].toObject(), i == m_tam);
        connect(b, &QAbstractButton::clicked, this, [this, i] { m_tam = i; refaz(); });
        f->addWidget(b);
    }
    tams->setFixedHeight(f->heightForWidth(qMax(300, width() - 2 * margem - 30)));
    n->addWidget(tams);
    QHBoxLayout *fim = new QHBoxLayout;
    fim->setSpacing(8);
    auto botao = [&](Botao::Papel papel, const QString &t, const QString &icone, std::function<void()> faz) {
        Botao *b = new Botao(papel, t, icone);
        b->setTamanhoDoTexto(15.5);
        b->setAlturaMinima(42);
        b->setLargura(b->sizeHint().width() + (papel == Botao::Forte ? 48 : 18));
        connect(b, &Botao::clicked, this, faz);
        fim->addWidget(b);
        return b;
    };
    botao(Botao::Forte, QStringLiteral("Criar"), QString(), [this, lista] {
        if (m_motor->novoArquivo(m_aba, lista[m_tam].toObject())) Q_EMIT criou(m_aba);
    });
    botao(Botao::Relevo, QStringLiteral("Outro tamanho…"), QString(), [this] { Q_EMIT pediu(QStringLiteral("novolivre")); });
    botao(Botao::Relevo, QStringLiteral("Abrir um arquivo"), QStringLiteral("abrir"), [this] { Q_EMIT pediu(QStringLiteral("abrir")); });
    if (m_motor->documento()) botao(Botao::Relevo, QStringLiteral("Voltar ao desenho"), QString(), [this] { Q_EMIT voltou(); });
    fim->addStretch(1);
    n->addLayout(fim);
    l->addWidget(nova);

    // os últimos arquivos, para continuar de onde parou
    const QStringList recentes = AtritoJanela::instancia() ? m_motor->arquivosRecentes().mid(0, 6) : QStringList();
    if (!recentes.isEmpty()) {
        l->addSpacing(16);
        l->addWidget(new Rotulo(QStringLiteral("Continuar"), texto(16, true)));
        l->addSpacing(8);
        QWidget *r = new QWidget;
        Fluxo *fr = new Fluxo(r, 8);
        for (const QString &c : recentes) {
            Botao *b = new Botao(Botao::Relevo, QFileInfo(c).completeBaseName());
            b->setAlturaMinima(34);
            b->setToolTip(c);
            connect(b, &Botao::clicked, this, [this, c] { m_motor->abre(c); });
            fr->addWidget(b);
        }
        r->setFixedHeight(fr->heightForWidth(qMax(300, width() - 2 * margem)));
        l->addWidget(r);
    }
    l->addStretch(1);
    m_rola->setConteudo(w);
}
