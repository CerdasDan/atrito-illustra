/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoFerramenta.h"

#include <atrito/AtritoEstado.h>
#include <atrito/AtritoJanela.h>
#include <atrito/AtritoMotor.h>

#include <KisDocument.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <KoPointerEvent.h>
#include <KoViewConverter.h>
#include <kis_algebra_2d.h>
#include <kis_canvas2.h>
#include <kis_canvas_controller.h>
#include <kis_canvas_resource_provider.h>
#include <kis_coordinates_converter.h>
#include <kis_guides_config.h>
#include <kis_image.h>
#include <kis_node_manager.h>
#include <kis_painting_assistants_decoration.h>
#include <kundo2command.h>
#include <kundo2magicstring.h>

#include <QKeyEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QTextCursor>
#include <QTimer>
#include <QXmlStreamReader>
#include <QtMath>
#include <cmath>

using AtritoPagina::Balao;

static void poeLinhasDaRegua(KisPaintingAssistantSP r, int raios);
static AtritoEstado *estado() { return AtritoEstado::instance(); }
static QString T(const char *s) { return QString::fromUtf8(s); }
static bool usa(const char *ferr) { return estado()->ferr() == QLatin1String(ferr); }
static bool tipo(const char *t) { return estado()->tipo() == QLatin1String(t); }
static void avisa(const char *s) { if (AtritoJanela *j = AtritoJanela::instancia()) j->avisa(T(s)); }

AtritoFerramenta::AtritoFerramenta(KoCanvasBase *canvas)
    : KisTool(canvas, Qt::CrossCursor)
{
    setObjectName(QStringLiteral("atrito_ferramenta"));
    connect(estado(), &AtritoEstado::mudouFerramenta, this, &AtritoFerramenta::mudouFerramenta);
    connect(estado(), &AtritoEstado::mudouValor, this, &AtritoFerramenta::mudouValor);
    m_tCalha = new QTimer(this);
    m_tCalha->setSingleShot(true);
    m_tCalha->setInterval(50);
    connect(m_tCalha, &QTimer::timeout, this, &AtritoFerramenta::aplicaCalha);
}

AtritoFerramenta::~AtritoFerramenta() { delete m_edita; }

KisView *AtritoFerramenta::vista() const
{
    KisCanvas2 *c = dynamic_cast<KisCanvas2 *>(canvas());
    return c ? c->imageView().data() : nullptr;
}

KisImageSP AtritoFerramenta::img() const { return KisImageSP(image()); }

double AtritoFerramenta::escala() const
{
    const QPointF a = pixelToView(QPointF(0, 0)), b = pixelToView(QPointF(100, 0));
    const double d = QLineF(a, b).length();
    return d > 0 ? 100 / d : 1;
}

void AtritoFerramenta::refresca()
{
    if (KisCanvas2 *c = dynamic_cast<KisCanvas2 *>(canvas())) c->updateCanvas();
}

void AtritoFerramenta::activate(const QSet<KoShape *> &shapes)
{
    KisTool::activate(shapes);
    m_ativa = true;
    mudouFerramenta();
}

void AtritoFerramenta::deactivate()
{
    terminaEdicao();
    m_ativa = false;
    m_pega = Nada;
    m_temBalao = false;
    m_quadro = -1;
    estado()->aoApagar = {};
    estado()->setEscolhido(QString());
    refresca();
    KisTool::deactivate();
}

void AtritoFerramenta::mudouFerramenta()
{
    if (!m_ativa) return;
    terminaEdicao();
    m_pega = Nada;
    // escolher outro tipo é começar outro balão: o que estava escolhido fica como está
    if (!usa("objeto") || estado()->tipo() != m_tipoAntes) m_temBalao = false;
    m_tipoAntes = estado()->tipo();
    if (!mexeEmQuadros()) m_quadro = -1;
    estado()->aoApagar = [this] { return apaga(); };
    const bool mao = usa("mao");
    setCursor(mao ? Qt::OpenHandCursor : usa("texto") ? Qt::IBeamCursor : usa("objeto") || mexeEmQuadros() ? Qt::ArrowCursor : Qt::CrossCursor);
    if (img()) m_quadros = AtritoPagina::quadros(img(), &m_borda);
    contaEscolhido();
    refresca();
}

void AtritoFerramenta::contaEscolhido()
{
    if (!m_ativa) return;
    const bool balao = m_temBalao, quadro = !balao && m_quadro >= 0 && m_quadro < m_quadros.size();
    QString o, fonte;
    m_contando = true;   // aqui a página é que manda nos controles
    if (usa("objeto") && tipo("obj") && balao) {
        o = m_balao.tipo;
        fonte = m_balao.fonte;
        const QString f = estado()->ferr(), t = estado()->tipo();
        estado()->setValorDe(f, t, QStringLiteral("esp"), qRound(m_balao.borda));
        estado()->setValorDe(f, t, QStringLiteral("corpo"), qRound(m_balao.corpo));
        estado()->setValorDe(f, t, QStringLiteral("fonte"), fonte);
    } else if (quadro && mexeEmQuadros()) {
        if (usa("objeto")) o = QStringLiteral("quadro");
        for (const char *t : {"cortar", "novo", "modelos"}) estado()->setValorDe(QStringLiteral("requadro"), QLatin1String(t), QStringLiteral("esp"), qRound(m_borda));
    }
    estado()->setEscolhido(o, fonte);
    m_contando = false;
}

bool AtritoFerramenta::mexeEmQuadros() const { return (usa("objeto") && tipo("obj")) || (usa("requadro") && tipo("modelos")); }

bool AtritoFerramenta::pegaLado(const QPointF &p)
{
    const AtritoPagina::Lado l = AtritoPagina::ladoEm(m_quadros, p, 8 * escala(), AtritoPagina::mm(img(), 21));
    if (!l.vale()) return false;
    m_lados = AtritoPagina::ladosJuntos(m_quadros, l, AtritoPagina::mm(img(), 21));
    m_normal = AtritoPagina::normalDoLado(m_quadros, l);
    m_quadro = l.quadro;
    m_quadrosAntes = m_quadros;
    m_pega = Aresta;
    return true;
}

void AtritoFerramenta::aplicaCalha()
{
    const bool h = m_calhaH, v = m_calhaV;
    m_calhaH = m_calhaV = false;
    if (!m_ativa || !vista() || !(usa("requadro") || estado()->escolhido() == QLatin1String("quadro")) || m_pega != Nada) return;
    if (AtritoJanela::instancia() && AtritoJanela::instancia()->motor()->vista() != vista()) return;
    double borda = 0;
    const QList<QPolygonF> antes = AtritoPagina::quadros(img(), &borda);
    if (antes.isEmpty()) return;
    const AtritoEstado *s = estado();
    QList<QPolygonF> novos = antes;
    if (h || v) {
        novos = AtritoPagina::comCalha(antes, h ? AtritoPagina::mm(img(), s->inteiro(QStringLiteral("calhah"))) : -1, v ? AtritoPagina::mm(img(), s->inteiro(QStringLiteral("calhav"))) : -1,
                                       AtritoPagina::mm(img(), 21), AtritoPagina::mm(img(), 5));
        if (novos.isEmpty()) return avisa("Os quadros não cabem com essa calha");
    }
    AtritoPagina::setQuadros(vista(), novos, s->inteiro(QStringLiteral("esp")), h || v ? T("Calha dos quadros") : T("Borda dos quadros"), true);
    m_quadros = novos;
    refresca();
}

void AtritoFerramenta::mudouValor(const QString &k)
{
    if (m_contando) return;
    if (m_ativa && (usa("requadro") || estado()->escolhido() == QLatin1String("quadro")) && (k == QLatin1String("calhah") || k == QLatin1String("calhav") || k == QLatin1String("esp"))) {
        // a página tem uma calha só: cortar, quadro novo e modelos andam juntos
        for (const char *t : {"cortar", "novo", "modelos"}) estado()->setValorDe(QStringLiteral("requadro"), QLatin1String(t), k, estado()->valor(k));
        m_calhaH |= k == QLatin1String("calhah");
        m_calhaV |= k == QLatin1String("calhav");
        if (!m_tCalha->isActive()) m_tCalha->start();
        return;
    }
    if (m_ativa && k == QLatin1String("lados") && AtritoJanela::instancia()) AtritoJanela::instancia()->motor()->mudaLados(estado()->inteiro(k));
    if (m_ativa && k == QLatin1String("raios") && canvas()) {
        for (KisPaintingAssistantSP a : static_cast<KisCanvas2 *>(canvas())->paintingAssistantsDecoration()->assistants()) poeLinhasDaRegua(a, estado()->inteiro(k));
        return refresca();
    }
    if (!m_ativa || !m_temBalao || !vista() || !(usa("balao") || usa("texto") || usa("objeto"))) return;
    // mexer nos ajustes muda o balão escolhido
    Balao b = m_balao;
    if (k == QLatin1String("corpo")) b.corpo = estado()->inteiro(k);
    else if (k == QLatin1String("fonte")) b.fonte = estado()->valor(k).toString();
    else if (k == QLatin1String("esp")) b.borda = estado()->inteiro(k);
    else return;
    if (b.solto()) AtritoPagina::medeSolto(b);
    m_balao = AtritoPagina::poeBalao(vista(), b, T("Ajustar balão"), true);
    if (m_edita) { m_editando = m_balao; posicionaEdicao(); }
    refresca();
}

//-------------------------------------------------------------- balões

void AtritoFerramenta::atualizaBaloes()
{
    if (!m_temBalao) return;
    m_temBalao = false;
    for (const Balao &b : AtritoPagina::baloes(img())) if (b.id == m_balao.id) { m_balao = b; m_temBalao = true; }
}

int AtritoFerramenta::balaoEm(const QPointF &p) const
{
    const QList<Balao> l = AtritoPagina::baloes(img());
    for (int i = l.size() - 1; i >= 0; i--) if (AtritoPagina::contorno(l[i]).contains(p)) return i;
    return -1;
}

static QList<QPointF> cantos(const Balao &b)
{
    return {QPointF(b.x - b.w / 2, b.y - b.h / 2), QPointF(b.x + b.w / 2, b.y - b.h / 2), QPointF(b.x + b.w / 2, b.y + b.h / 2), QPointF(b.x - b.w / 2, b.y + b.h / 2)};
}

Balao AtritoFerramenta::balaoNovo(const QString &t) const
{
    Balao b;
    b.tipo = t;
    b.fonte = estado()->valor(QStringLiteral("fonte")).toString();
    b.corpo = estado()->inteiro(QStringLiteral("corpo"));
    if (estado()->valor(QStringLiteral("esp")).isValid()) b.borda = estado()->inteiro(QStringLiteral("esp"));
    if (t == QLatin1String("ono")) b.cor = Qt::white;
    return b;
}

/// Tenta pegar algo que já está na página: alça de régua, balão ou quadro
bool AtritoFerramenta::pegaExistente(const QPointF &p, bool soSelecionado)
{
    const double z = escala(), perto = 11 * z;
    auto junto = [&](const QPointF &q) { return QLineF(p, q).length() < perto; };
    if (m_temBalao) {
        if (m_balao.rabicho && junto(QPointF(m_balao.x + m_balao.rx, m_balao.y + m_balao.ry))) { m_pega = Rabicho; m_antes = m_balao; return true; }
        const QList<QPointF> c = cantos(m_balao);
        for (int i = 0; i < 4; i++) if (junto(c[i])) { m_pega = CantoBalao; m_indice = i; m_antes = m_balao; return true; }
        if (AtritoPagina::contorno(m_balao).contains(p)) { m_pega = MoveBalao; m_antes = m_balao; return true; }
    }
    if (m_quadro >= 0 && m_quadro < m_quadros.size()) {
        const QPolygonF &q = m_quadros[m_quadro];
        for (int i = 0; i < q.size(); i++) if (junto(q[i])) { m_pega = Vertice; m_indice = i; return true; }
    }
    if ((usa("objeto") || usa("regua")) && estado()->mostraReguas()) {
        KisCanvas2 *c = static_cast<KisCanvas2 *>(canvas());
        for (KisPaintingAssistantSP a : c->paintingAssistantsDecoration()->assistants()) {
            for (KisPaintingAssistantHandleSP h : a->handles()) {
                if (!junto(img()->documentToPixel(QPointF(*h)))) continue;
                m_reguasAntes = KisPaintingAssistant::cloneAssistantList(c->paintingAssistantsDecoration()->assistants());
                m_alca = h;
                m_pega = Alca;
                return true;
            }
        }
    }
    if (soSelecionado) return false;
    const int i = balaoEm(p);
    if (i >= 0) {
        m_balao = m_antes = AtritoPagina::baloes(img())[i];
        m_temBalao = true;
        m_quadro = -1;
        m_pega = MoveBalao;
        return true;
    }
    return false;
}

bool AtritoFerramenta::apaga()
{
    if (m_edita) return true;
    if (m_temBalao) {
        AtritoPagina::apagaBalao(vista(), m_balao);
        m_temBalao = false;
        contaEscolhido();
        refresca();
        return true;
    }
    if (m_quadro >= 0 && m_quadro < m_quadros.size() && mexeEmQuadros()) {
        m_quadros.removeAt(m_quadro);
        m_quadro = -1;
        AtritoPagina::setQuadros(vista(), m_quadros, m_borda, T("Apagar quadro"));
        contaEscolhido();
        refresca();
        return true;
    }
    return false;
}

void AtritoFerramenta::deleteSelection() { apaga(); }

//-------------------------------------------------------------- escrever

void AtritoFerramenta::edita(const Balao &b)
{
    terminaEdicao();
    m_editando = m_balao = b;
    m_temBalao = true;
    QWidget *w = static_cast<KisCanvas2 *>(canvas())->canvasWidget();
    m_edita = new QPlainTextEdit(w->parentWidget() ? w->parentWidget() : w);
    m_edita->setPlainText(b.texto);
    m_edita->setObjectName(QStringLiteral("atritoEdita"));
    m_edita->setStyleSheet(QStringLiteral("#atritoEdita{background:#ffffff;color:#111;border:3px solid #EDFF00;padding:0}"));
    m_edita->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_edita->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QTextOption op = m_edita->document()->defaultTextOption();
    op.setAlignment(Qt::AlignHCenter);
    m_edita->document()->setDefaultTextOption(op);
    m_edita->installEventFilter(this);
    posicionaEdicao();
    m_edita->show();
    m_edita->raise();
    m_edita->setFocus();
    m_edita->selectAll();
    connect(m_edita.data(), &QPlainTextEdit::textChanged, this, [this] {
        m_editando.texto = m_edita->toPlainText();
        if (m_editando.solto()) posicionaEdicao();
    });
}

void AtritoFerramenta::posicionaEdicao()
{
    if (!m_edita) return;
    KisCanvas2 *c = static_cast<KisCanvas2 *>(canvas());
    Balao b = m_editando;
    if (b.solto()) AtritoPagina::medeSolto(b);
    const QRectF r = c->coordinatesConverter()->imageToWidget(QRectF(b.x - b.w / 2, b.y - b.h / 2, b.w, b.h));
    const double z = 1 / escala();
    QFont f(b.fonte);
    f.setPixelSize(qBound(11, qRound(b.corpo * z), 200));
    f.setBold(b.fonte == QLatin1String("Comic Neue") || b.fonte == QLatin1String("Aleo"));
    m_edita->setFont(f);
    QRect g = r.toAlignedRect();
    if (g.width() < 130) g.adjust(-(130 - g.width()) / 2, 0, (130 - g.width()) / 2, 0);
    if (g.height() < 40) g.adjust(0, -(40 - g.height()) / 2, 0, (40 - g.height()) / 2);
    QWidget *w = c->canvasWidget();
    m_edita->setGeometry(QRect(w->mapTo(m_edita->parentWidget(), g.topLeft()), g.size()));
}

void AtritoFerramenta::terminaEdicao(bool cancela)
{
    if (!m_edita) return;
    QPlainTextEdit *e = m_edita;
    m_edita = nullptr;
    e->removeEventFilter(this);
    e->hide();
    e->deleteLater();
    if (cancela || !vista()) {
        if (m_editando.forma || m_editando.solto()) return refresca();
        return;
    }
    Balao b = m_editando;
    b.texto = e->toPlainText();
    while (b.texto.endsWith(QLatin1Char('\n'))) b.texto.chop(1);
    if (b.solto()) AtritoPagina::medeSolto(b);
    if (b.texto != m_balao.texto || !b.forma) m_balao = AtritoPagina::poeBalao(vista(), b, b.solto() ? T("Texto") : T("Texto do balão"));
    m_temBalao = !(b.solto() && b.texto.trimmed().isEmpty());
    static_cast<KisCanvas2 *>(canvas())->canvasWidget()->setFocus();
    refresca();
}

bool AtritoFerramenta::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_edita) {
        if (e->type() == QEvent::ShortcutOverride) { e->accept(); return true; }
        if (e->type() == QEvent::KeyPress) {
            QKeyEvent *k = static_cast<QKeyEvent *>(e);
            if (k->key() == Qt::Key_Escape || ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && (k->modifiers() & Qt::ControlModifier))) {
                terminaEdicao();
                return true;
            }
        }
        if (e->type() == QEvent::FocusOut && static_cast<QFocusEvent *>(e)->reason() != Qt::PopupFocusReason && static_cast<QFocusEvent *>(e)->reason() != Qt::ActiveWindowFocusReason) {
            QTimer::singleShot(0, this, [this] { terminaEdicao(); });
        }
    }
    return KisTool::eventFilter(o, e);
}

//-------------------------------------------------------------- réguas

/// Quantas linhas de perspectiva aparecem na tela
static void poeLinhasDaRegua(KisPaintingAssistantSP r, int raios)
{
    const bool dois = r->id() == QLatin1String("two point");
    if (!dois && r->id() != QLatin1String("vanishing point")) return;
    const double v = dois ? 28.0 / qMax(4, raios) : 360.0 / qMax(4, raios);
    QXmlStreamReader x(QStringLiteral("<%1 value=\"%2\"/>").arg(dois ? QStringLiteral("gridDensity") : QStringLiteral("angleDensity")).arg(v));
    x.readNextStartElement();
    r->loadCustomXml(&x);
    r->uncache();
}

/// Troca a lista de réguas da página, com desfazer
class AtritoComandoDeReguas : public KUndo2Command
{
public:
    AtritoComandoDeReguas(const QString &nome, KisCanvas2 *c, const QList<KisPaintingAssistantSP> &antes, const QList<KisPaintingAssistantSP> &depois)
        : KUndo2Command(kundo2_noi18n(nome)), m_c(c), m_antes(antes), m_depois(depois) {}
    void redo() override { if (m_primeira) m_primeira = false; else poe(m_depois); }
    void undo() override { poe(m_antes); }
private:
    void poe(const QList<KisPaintingAssistantSP> &l)
    {
        m_c->paintingAssistantsDecoration()->setAssistants(KisPaintingAssistant::cloneAssistantList(l));
        m_c->updateCanvas();
        Q_EMIT AtritoEstado::instance()->mudouReguas();
    }
    KisCanvas2 *m_c;
    QList<KisPaintingAssistantSP> m_antes, m_depois;
    bool m_primeira {true};
};

void AtritoFerramenta::guardaReguas(const QString &nome)
{
    KisCanvas2 *c = static_cast<KisCanvas2 *>(canvas());
    for (KisPaintingAssistantSP a : c->paintingAssistantsDecoration()->assistants()) a->uncache();
    c->addCommand(new AtritoComandoDeReguas(nome, c, m_reguasAntes, KisPaintingAssistant::cloneAssistantList(c->paintingAssistantsDecoration()->assistants())));
    vista()->document()->setModified(true);
    Q_EMIT estado()->mudouReguas();
}

void AtritoFerramenta::criaRegua(const QPointF &a, const QPointF &bDado)
{
    KisCanvas2 *c = static_cast<KisCanvas2 *>(canvas());
    KisImageSP im = img();
    const double W = im->width(), H = im->height();
    const QPointF b = QLineF(a, bDado).length() < 4 ? a : bDado;
    const bool clique = a == b;
    const QPointF meio = (a + b) / 2;
    m_reguasAntes = KisPaintingAssistant::cloneAssistantList(c->paintingAssistantsDecoration()->assistants());
    auto poe = [&](const char *id, const QList<QPointF> &pts) {
        const KisPaintingAssistantFactory *f = KisPaintingAssistantFactoryRegistry::instance()->get(QLatin1String(id));
        if (!f) return;
        KisPaintingAssistantSP r = toQShared(f->createPaintingAssistant());
        for (const QPointF &p : pts) r->addHandle(new KisPaintingAssistantHandle(im->pixelToDocument(p)), HandleType::NORMAL);
        r->setSnappingActive(true);
        r->setAssistantGlobalColorCache(QColor(122, 61, 240, 190));
        c->paintingAssistantsDecoration()->addAssistant(r);
        if (estado()->valor(QStringLiteral("raios")).isValid()) poeLinhasDaRegua(r, estado()->inteiro(QStringLiteral("raios")));
    };
    const QString t = estado()->tipo();
    if (t == QLatin1String("reta")) poe("ruler", clique ? QList<QPointF>{a - QPointF(W * .25, 0), a + QPointF(W * .25, 0)} : QList<QPointF>{a, b});
    else if (t == QLatin1String("curva")) {
        const QPointF p = clique ? a - QPointF(W * .25, 0) : a, q = clique ? a + QPointF(W * .25, 0) : b, n(-(q - p).y(), (q - p).x());
        poe("spline", {p, q, p + (q - p) * .33 - n * .22, p + (q - p) * .67 - n * .22});
    } else if (t == QLatin1String("elipse")) {
        const QRectF r = clique ? QRectF(a - QPointF(W * .2, W * .13), QSizeF(W * .4, W * .26)) : QRectF(a, b).normalized();
        if (r.width() >= r.height()) poe("ellipse", {QPointF(r.left(), r.center().y()), QPointF(r.right(), r.center().y()), QPointF(r.center().x(), r.top())});
        else poe("ellipse", {QPointF(r.center().x(), r.top()), QPointF(r.center().x(), r.bottom()), QPointF(r.right(), r.center().y())});
    } else if (t == QLatin1String("figura")) {
        const QRectF r = clique ? QRectF(a - QPointF(W * .2, W * .13), QSizeF(W * .4, W * .26)) : QRectF(a, b).normalized();
        poe("ruler", {r.topLeft(), r.topRight()});
        poe("ruler", {r.topRight(), r.bottomRight()});
        poe("ruler", {r.bottomRight(), r.bottomLeft()});
        poe("ruler", {r.bottomLeft(), r.topLeft()});
    } else if (t == QLatin1String("paralela")) poe("parallel ruler", clique ? QList<QPointF>{a - QPointF(W * .2, 0), a + QPointF(W * .2, 0)} : QList<QPointF>{a, b});
    else if (t == QLatin1String("radial") || t == QLatin1String("persp1")) poe("vanishing point", {b});
    else if (t == QLatin1String("concentrica")) {
        const double r = clique ? qMin(W, H) * .2 : QLineF(a, b).length();
        poe("concentric ellipse", {a - QPointF(r, 0), a + QPointF(r, 0), a - QPointF(0, r)});
    } else if (t == QLatin1String("persp2") || t == QLatin1String("persp3")) {
        const double d = W * .85;
        poe("two point", {QPointF(b.x() - d, b.y()), QPointF(b.x() + d, b.y()), b});
        if (t == QLatin1String("persp3")) poe("vanishing point", {QPointF(b.x(), b.y() < H / 2 ? b.y() + H * 1.6 : b.y() - H * 1.6)});
    } else if (t == QLatin1String("simetria")) {
        // um clique põe o eixo em pé; arrastando, ele fica no ângulo que a pessoa quiser
        QPointF fim = clique ? a + QPointF(0, 100) : b;
        if (!clique) {
            const double g = std::fmod(QLineF(a, b).angle(), 90);
            if (g < 4 || g > 86) fim = qAbs(b.x() - a.x()) > qAbs(b.y() - a.y()) ? QPointF(b.x(), a.y()) : QPointF(a.x(), b.y());
        }
        const int lados = estado()->inteiro(QStringLiteral("lados"));
        if (AtritoJanela *j = AtritoJanela::instancia()) j->motor()->poeSimetria(a, fim, lados);
        avisa(lados > 2 ? "Simetria ligada: o traço se repete em volta do centro" : "Simetria ligada: o que você desenha de um lado aparece no outro");
        refresca();
        Q_EMIT estado()->mudouReguas();
        return;
    } else if (t == QLatin1String("guia")) {
        KisGuidesConfig g = vista()->document()->guidesConfig();
        const QPointF p = im->pixelToDocument(meio);
        QList<qreal> deitadas = g.horizontalGuideLines(), empe = g.verticalGuideLines();
        if (qAbs(b.x() - a.x()) > qAbs(b.y() - a.y())) deitadas << p.y();
        else empe << p.x();
        g.setHorizontalGuideLines(deitadas);
        g.setVerticalGuideLines(empe);
        g.setShowGuides(true);
        g.setSnapToGuides(true);
        g.setGuidesColor(QColor(10, 134, 196));
        g.setLockGuides(true);   // sem isso, desenhar perto da guia arrasta a guia
        vista()->document()->setGuidesConfig(g);
        refresca();
        Q_EMIT estado()->mudouReguas();
        return;
    }
    guardaReguas(T("Nova régua"));
    avisa("Régua pronta. Escolha qualquer pincel: o traço gruda nela.");
}

//-------------------------------------------------------------- gestos

void AtritoFerramenta::beginPrimaryAction(KoPointerEvent *e)
{
    if (!vista() || !img()) return e->ignore();
    const bool editava = m_edita;
    terminaEdicao();
    const QPointF p = convertToPixelCoord(e);
    m_a = m_b = p;
    m_arrastou = false;
    m_pega = Nada;
    m_quadros = AtritoPagina::quadros(img(), &m_borda);
    atualizaBaloes();

    if (usa("mao")) {
        m_pega = Gira;
        m_mouse = e->pos();
        return;
    }
    if (usa("objeto")) {
        if (pegaExistente(p, false)) return refresca();
        m_temBalao = false;
        if (mexeEmQuadros() && pegaLado(p)) return refresca();
        m_quadro = mexeEmQuadros() ? AtritoPagina::quadroEm(m_quadros, p) : -1;
        return refresca();
    }
    if (usa("balao")) {
        if (tipo("rabicho")) {
            const int i = balaoEm(p);
            if (i < 0) return avisa("Comece em cima de um balão");
            m_balao = m_antes = AtritoPagina::baloes(img())[i];
            m_temBalao = true;
            m_pega = Rabicho;
            return refresca();
        }
        if (pegaExistente(p, false)) return refresca();
        if (editava) { m_temBalao = false; return refresca(); }
        m_temBalao = false;
        m_pega = Cria;
        return;
    }
    if (usa("texto")) {
        if (pegaExistente(p, false)) return refresca();
        if (editava) { m_temBalao = false; return refresca(); }
        m_temBalao = false;
        m_pega = Cria;   // a escrita abre ao soltar o botão, senão a página rouba o foco dela
        return;
    }
    if (usa("regua") && pegaExistente(p, true) && m_pega == Alca) return;
    if (usa("requadro") && tipo("modelos")) {
        if (m_quadros.isEmpty()) return avisa("Escolha uma divisão pronta na coluna ao lado");
        m_temBalao = false;
        if (pegaExistente(p, true) || pegaLado(p)) return refresca();
        m_quadro = AtritoPagina::quadroEm(m_quadros, p);
        return refresca();
    }
    m_pega = Cria;
}

void AtritoFerramenta::continuePrimaryAction(KoPointerEvent *e)
{
    const QPointF p = convertToPixelCoord(e), d = p - m_a;
    m_b = p;
    if (QLineF(m_a, m_b).length() > 4 * escala()) m_arrastou = true;
    switch (m_pega) {
    case Gira: {
        const QPointF q = e->pos();
        if (KisCanvasController *c = dynamic_cast<KisCanvasController *>(static_cast<KisCanvas2 *>(canvas())->canvasController())) c->rotateCanvas((q.x() - m_mouse.x()) * .35);
        m_mouse = q;
        return;
    }
    case MoveBalao:
        m_balao.x = m_antes.x + d.x();
        m_balao.y = m_antes.y + d.y();
        break;
    case Rabicho:
        m_balao.rabicho = true;
        m_balao.rx = p.x() - m_balao.x;
        m_balao.ry = p.y() - m_balao.y;
        break;
    case CantoBalao:
        if (m_balao.solto()) {
            m_balao.corpo = qMax(8.0, m_antes.corpo * QLineF(p, QPointF(m_balao.x, m_balao.y)).length() / qMax(1.0, QLineF(m_a, QPointF(m_balao.x, m_balao.y)).length()));
            AtritoPagina::medeSolto(m_balao);
        } else {
            // o canto oposto fica parado
            const QPointF fixo = cantos(m_antes)[(m_indice + 2) % 4];
            const QRectF r = QRectF(fixo, p).normalized();
            m_balao.w = qMax(30.0, r.width());
            m_balao.h = qMax(24.0, r.height());
            m_balao.x = r.center().x();
            m_balao.y = r.center().y();
        }
        break;
    case Vertice:
        m_quadros[m_quadro][m_indice] = p;
        break;
    case Aresta: {
        // a calha anda inteira: os quadros dos dois lados acompanham e o espaço entre eles fica igual
        const QList<QPolygonF> novos = AtritoPagina::andaLados(m_quadrosAntes, m_lados, m_normal, QPointF::dotProduct(d, m_normal), AtritoPagina::mm(img(), 5));
        if (!novos.isEmpty()) m_quadros = novos;
        break;
    }
    case Alca: {
        const QPointF q = img()->pixelToDocument(p);
        m_alca->setX(q.x());
        m_alca->setY(q.y());
        for (KisPaintingAssistantSP a : static_cast<KisCanvas2 *>(canvas())->paintingAssistantsDecoration()->assistants()) a->uncache();
        break;
    }
    default:
        break;
    }
    refresca();
}

void AtritoFerramenta::endPrimaryAction(KoPointerEvent *e)
{
    terminaGesto(e);
    contaEscolhido();
}

void AtritoFerramenta::terminaGesto(KoPointerEvent *e)
{
    const Pega pega = m_pega;
    m_pega = Nada;
    m_b = convertToPixelCoord(e);
    KisView *v = vista();
    if (!v) return;
    const AtritoEstado *s = estado();
    if (pega == Nada || pega == Gira) return;
    if (pega == Escreve) return edita(m_balao);
    if (pega == MoveBalao || pega == CantoBalao || pega == Rabicho) {
        if (m_arrastou) m_balao = AtritoPagina::poeBalao(v, m_balao, pega == MoveBalao ? T("Mover balão") : pega == Rabicho ? T("Rabicho") : T("Tamanho do balão"));
        else if (pega == MoveBalao && (usa("texto") || usa("balao"))) edita(m_balao);
        return refresca();
    }
    if (pega == Vertice || pega == Aresta) {
        if (m_arrastou) AtritoPagina::setQuadros(v, m_quadros, m_borda, T("Ajustar quadro"));
        return refresca();
    }
    if (pega == Alca) {
        m_alca.clear();
        if (m_arrastou) guardaReguas(T("Mover régua"));
        return refresca();
    }

    if (usa("texto")) {
        Balao b = balaoNovo(s->tipo());
        b.x = m_b.x();
        b.y = m_b.y();
        AtritoPagina::medeSolto(b);
        edita(b);
    } else if (usa("balao")) {
        if (!m_arrastou) return avisa("Arraste para dizer o tamanho do balão");
        const QRectF r = QRectF(m_a, m_b).normalized();
        const double min = AtritoPagina::ppp(img()) / 150;
        Balao b = balaoNovo(s->tipo());
        b.x = r.center().x();
        b.y = r.center().y();
        b.w = qMax(60 * min, r.width());
        b.h = qMax(40 * min, r.height());
        if (b.tipo != QLatin1String("caixa")) {
            b.rabicho = true;
            b.rx = b.w * .16;
            b.ry = b.h * .92;
        }
        edita(AtritoPagina::poeBalao(v, b, T("Novo balão")));
    } else if (usa("requadro")) {
        if (tipo("cortar")) {
            if (m_quadros.isEmpty()) return avisa("Esta página ainda não tem quadros. Use um modelo ou crie um quadro novo.");
            if (!AtritoPagina::corta(v, m_a, m_b, s->inteiro(QStringLiteral("calhah")), s->inteiro(QStringLiteral("calhav")))) avisa("Passe a linha por cima de um quadro");
        } else if (tipo("novo") && m_arrastou) {
            const QRectF r = QRectF(m_a, m_b).normalized();
            AtritoPagina::setQuadros(v, m_quadros << QPolygonF({r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()}), s->inteiro(QStringLiteral("esp")), T("Quadro novo"));
        }
        m_quadros = AtritoPagina::quadros(img(), &m_borda);
    } else if (usa("regua")) {
        criaRegua(m_a, m_b);
    } else if (usa("balde")) {
        AtritoPagina::Encher en;
        en.todas = tipo("todas");
        en.tolerancia = s->inteiro(QStringLiteral("tol"));
        en.vao = s->inteiro(QStringLiteral("vao"));
        en.entra = s->inteiro(QStringLiteral("exp"));
        if (!AtritoPagina::enche(v, m_b.toPoint(), en)) avisa("Escolha uma camada de desenho destravada");
    } else if (usa("reticula")) {
        // no degradê, arrastar diz para onde ele vai; nos outros, vale onde soltou
        const bool puxou = tipo("grad") && m_arrastou;
        const QPointF onde = puxou ? m_a : m_b;
        if (!m_quadros.isEmpty() && AtritoPagina::quadroEm(m_quadros, onde) < 0) avisa("Clique dentro de um quadro: a calha fica branca");
        else if (AtritoPagina::reticula(v, onde.toPoint(), s->tipo(), s->inteiro(QStringLiteral("dens")) / 100.0, s->inteiro(QStringLiteral("lpi")), s->inteiro(QStringLiteral("ang")), s->inteiro(QStringLiteral("vao")), puxou ? QLineF(m_a, m_b) : QLineF(), tipo("grad") && s->ligado(QStringLiteral("inv")))) {
            if (AtritoPagina::camada(img(), T("Retículas"))) avisa("Retícula na camada Retículas");
        } else avisa("Clique numa área fechada, numa camada de desenho destravada");
    } else if (usa("linhas") && m_arrastou) {
        const int q = AtritoPagina::quadroEm(m_quadros, m_a);
        const QPolygonF dentro = q >= 0 ? m_quadros[q] : QPolygonF();
        const QRectF area = q >= 0 ? dentro.boundingRect() : QRectF(img()->bounds());
        const QPainterPath l = AtritoPagina::linhasDeAcao(s->tipo(), m_a, m_b, area, s->inteiro(QStringLiteral("qtd")), s->inteiro(QStringLiteral("tam")), s->inteiro(QStringLiteral("var")) / 100.0, 1 + int(m_a.x() * 7 + m_a.y()));
        if (!AtritoPagina::poeLinhas(v, l, dentro, tipo("explosao"))) avisa("Escolha uma camada de desenho destravada");
    } else if (usa("forma") && m_arrastou) {
        QPainterPath f;
        const QRectF r = QRectF(m_a, m_b).normalized();
        if (tipo("linha")) { f.moveTo(m_a); f.lineTo(m_b); }
        else if (tipo("ret")) f.addRect(r);
        else if (tipo("elipse")) f.addEllipse(r);
        else { f.addPolygon(QPolygonF({QPointF(r.center().x(), r.top()), r.bottomRight(), r.bottomLeft()})); f.closeSubpath(); }
        if (!AtritoPagina::poeForma(v, f, s->inteiro(QStringLiteral("tam")), s->ligado(QStringLiteral("cheia")))) avisa("Escolha uma camada de desenho destravada");
    } else if (usa("degrade") && m_arrastou) {
        if (!AtritoPagina::degrade(v, m_a, m_b, s->tipo(), s->inteiro(QStringLiteral("op")) / 100.0)) avisa("Escolha uma camada de desenho destravada");
    }
    refresca();
}

void AtritoFerramenta::beginPrimaryDoubleClickAction(KoPointerEvent *e)
{
    const QPointF p = convertToPixelCoord(e);
    const int i = balaoEm(p);
    if (i >= 0 && (usa("objeto") || usa("balao") || usa("texto"))) {
        m_balao = AtritoPagina::baloes(img())[i];
        m_temBalao = true;
        m_a = m_b = p;
        m_arrastou = false;
        m_pega = Escreve;   // abre ao soltar
        return;
    }
    beginPrimaryAction(e);
}

void AtritoFerramenta::mouseMoveEvent(KoPointerEvent *e)
{
    KisTool::mouseMoveEvent(e);
    if (!mexeEmQuadros() || !img() || m_pega != Nada) return;
    // o cursor avisa o que dá para puxar
    const QPointF p = convertToPixelCoord(e);
    Qt::CursorShape forma = Qt::ArrowCursor;
    const AtritoPagina::Lado l = AtritoPagina::ladoEm(m_quadros, p, 8 * escala(), AtritoPagina::mm(img(), 21));
    if (l.vale()) {
        const QPointF n = AtritoPagina::normalDoLado(m_quadros, l);
        forma = qAbs(n.y()) > qAbs(n.x()) ? Qt::SplitVCursor : Qt::SplitHCursor;
    }
    if (m_quadro >= 0 && m_quadro < m_quadros.size()) for (const QPointF &c : m_quadros[m_quadro]) if (QLineF(p, c).length() < 11 * escala()) forma = Qt::SizeAllCursor;
    if (cursor().shape() != forma) setCursor(forma);
}

//-------------------------------------------------------------- na tela

static void risco(QPainter &g, const QPainterPath &p, bool tracejado = false)
{
    g.setBrush(Qt::NoBrush);
    QPen claro(QColor(255, 255, 255, 220), 3), escuro(QColor(17, 17, 17), 1.4);
    claro.setCosmetic(true);
    escuro.setCosmetic(true);
    if (tracejado) escuro.setDashPattern({4, 3});
    g.setPen(claro);
    g.drawPath(p);
    g.setPen(escuro);
    g.drawPath(p);
}

static void alca(QPainter &g, const QPointF &p, bool redonda = false)
{
    const QRectF r(p - QPointF(5, 5), QSizeF(10, 10));
    g.setPen(QPen(QColor(17, 17, 17), 2));
    g.setBrush(QColor(0xed, 0xff, 0x00));
    if (redonda) g.drawEllipse(r.adjusted(-1, -1, 1, 1));
    else g.drawRect(r);
}

void AtritoFerramenta::paint(QPainter &g, const KoViewConverter &)
{
    if (!img()) return;
    if (m_pega == Nada && !m_edita) {   // acompanha o desfazer
        if (m_quadro >= 0) m_quadros = AtritoPagina::quadros(img(), &m_borda);
        atualizaBaloes();
        // e os controles acompanham também, fora do desenho da tela
        const AtritoEstado *s = estado();
        const bool velho = !m_temBalao && m_quadro >= 0 && mexeEmQuadros() ? qRound(m_borda) != s->inteiro(QStringLiteral("esp"))
                         : m_temBalao && usa("objeto") && (qRound(m_balao.borda) != s->inteiro(QStringLiteral("esp")) || qRound(m_balao.corpo) != s->inteiro(QStringLiteral("corpo")));
        if ((velho || (!m_temBalao && m_quadro < 0 && !s->escolhido().isEmpty())) && !m_tCalha->isActive()) QTimer::singleShot(0, this, &AtritoFerramenta::contaEscolhido);
    }
    g.save();
    g.setRenderHint(QPainter::Antialiasing);
    auto V = [&](const QPainterPath &p) { return pixelToView(p); };
    if (m_pega == Cria) {
        QPainterPath p;
        const QRectF r = QRectF(m_a, m_b).normalized();
        const QString t = estado()->tipo();
        if (usa("balao")) {
            Balao b = balaoNovo(t);
            b.x = r.center().x(); b.y = r.center().y(); b.w = qMax(1.0, r.width()); b.h = qMax(1.0, r.height());
            p = AtritoPagina::contorno(b);
        } else if (usa("requadro") && t == QLatin1String("novo")) p.addRect(r);
        else if (usa("forma") && t == QLatin1String("ret")) p.addRect(r);
        else if ((usa("forma") || usa("regua")) && t == QLatin1String("elipse")) p.addEllipse(r);
        else if (usa("regua") && t == QLatin1String("figura")) p.addRect(r);
        else if (usa("forma") && t == QLatin1String("tri")) { p.addPolygon(QPolygonF({QPointF(r.center().x(), r.top()), r.bottomRight(), r.bottomLeft()})); p.closeSubpath(); }
        else if ((usa("linhas") && t != QLatin1String("veloc")) || (usa("regua") && t == QLatin1String("concentrica")) || (usa("degrade") && t == QLatin1String("radial"))) p.addEllipse(m_a, QLineF(m_a, m_b).length(), QLineF(m_a, m_b).length());
        else if (!usa("balde") && (!usa("reticula") || t == QLatin1String("grad"))) { p.moveTo(m_a); p.lineTo(m_b); }
        if (m_arrastou) risco(g, V(p), usa("requadro") && t == QLatin1String("cortar"));
    }
    if (m_temBalao && !m_edita && (usa("balao") || usa("texto") || usa("objeto"))) {
        QPainterPath caixa;
        caixa.addPolygon(QPolygonF(cantos(m_balao).toVector()));
        caixa.closeSubpath();
        risco(g, V(caixa), true);
        if (m_pega != Nada && m_arrastou) risco(g, V(AtritoPagina::contorno(m_balao)));
        for (const QPointF &c : cantos(m_balao)) alca(g, pixelToView(c));
        if (m_balao.rabicho) alca(g, pixelToView(QPointF(m_balao.x + m_balao.rx, m_balao.y + m_balao.ry)), true);
    }
    if (m_quadro >= 0 && m_quadro < m_quadros.size() && mexeEmQuadros()) {
        QPainterPath p;
        for (int i = 0; i < m_quadros.size(); i++) {
            bool anda = i == m_quadro;
            if (m_pega == Aresta) for (const AtritoPagina::Lado &l : m_lados) anda |= l.quadro == i;
            if (!anda) continue;
            p.addPolygon(m_quadros[i]);
            p.closeSubpath();
        }
        risco(g, V(p), true);
        for (const QPointF &c : m_quadros[m_quadro]) alca(g, pixelToView(c));
    }
    if ((usa("regua") || usa("objeto")) && estado()->mostraReguas()) {
        for (KisPaintingAssistantSP a : static_cast<KisCanvas2 *>(canvas())->paintingAssistantsDecoration()->assistants()) {
            for (KisPaintingAssistantHandleSP h : a->handles()) alca(g, pixelToView(img()->documentToPixel(QPointF(*h))));
        }
    }
    g.restore();
}
