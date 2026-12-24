/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoPecas.h"
#include "AtritoEstado.h"

#include <AtritoLook.h>

#include <QEvent>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHash>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollBar>
#include <QSvgRenderer>
#include <QTextLayout>
#include <QVBoxLayout>
#include <QtMath>
#include <cmath>

namespace Atrito
{

const Cores &cores()
{
    static const Cores cinza = {"#cfcfcf", "#dadada", "#111111", "#454545", "#f7f7f7", "#8a8a8a", "#ffffff", "#111111",
                                "#a9a9a9", "#4d4d4d", "#a6a6a6", "#8f8f8f", "#848484", "#1a1a1a", "#ffffff"};
    static const Cores grafite = {"#353535", "#3f3f3f", "#f2f2f2", "#bdbdbd", "#5c5c5c", "#191919", "#1f1f1f", "#0b0b0b",
                                  "#505050", "#5a5a5a", "#262626", "#1d1d1d", "#232323", "#0a0a0a", "#5a5a5a"};
    return AtritoLook::graphite() ? grafite : cinza;
}

static void carregaFontes()
{
    static const bool ok = [] {
        for (const char *f : {"Aleo-Bold", "ComicNeue-Bold", "Bangers-Regular"}) {
            QFontDatabase::addApplicationFont(QStringLiteral(":/atrito/fonts/%1.ttf").arg(QLatin1String(f)));
        }
        return true;
    }();
    Q_UNUSED(ok);
}

static double pontos(double px)
{
    const QScreen *tela = QGuiApplication::primaryScreen();
    return px * 72.0 / (tela ? tela->logicalDotsPerInchY() : 96.0);
}

QFont texto(double px, bool negrito)
{
    carregaFontes();
    QFont f(QStringLiteral("Aleo"));
    f.setPointSizeF(pontos(px));
    f.setBold(negrito);
    return f;
}

QFont boldonse(double px)
{
    QFont f(QStringLiteral("Boldonse"));
    f.setPointSizeF(pontos(px));
    return f;
}

void pintaIcone(QPainter &p, const QString &nome, const QRectF &r, const QColor &tinta, const QColor &corpo)
{
    static QHash<QString, QPixmap> prontos;
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    const QString chave = nome + tinta.name() + corpo.name() + QString::number(r.width() * dpr);
    if (!prontos.contains(chave)) {
        QString svg = AtritoEstado::dados().value(QLatin1String("icones")).toObject().value(nome).toString();
        static const QRegularExpression classe(QStringLiteral("class=\"([a-z ]+)\""));
        int de = 0;
        QString pronto;
        auto it = classe.globalMatch(svg);
        while (it.hasNext()) {
            const auto m = it.next();
            const QStringList c = m.captured(1).split(QLatin1Char(' '));
            const bool traco = c.contains(QLatin1String("i")), grosso = c.contains(QLatin1String("g"));
            const QString enche = c.contains(QLatin1String("k")) ? tinta.name()
                : c.contains(QLatin1String("f")) ? corpo.name()
                : (grosso || c.contains(QLatin1String("n"))) ? QStringLiteral("none") : tinta.name();
            QString at = QStringLiteral("fill=\"%1\"").arg(enche);
            if (traco) at += QStringLiteral(" stroke=\"%1\" stroke-width=\"%2\" stroke-linejoin=\"round\"").arg(tinta.name(), grosso ? QStringLiteral("3.2") : QStringLiteral("1.6"));
            pronto += svg.mid(de, m.capturedStart() - de) + at;
            de = m.capturedEnd();
        }
        pronto += svg.mid(de);
        QSvgRenderer desenho(QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\">%1</svg>").arg(pronto).toUtf8());
        QPixmap px(qRound(r.width() * dpr), qRound(r.height() * dpr));
        px.fill(Qt::transparent);
        QPainter q(&px);
        q.setRenderHint(QPainter::Antialiasing);
        desenho.render(&q);
        q.end();
        px.setDevicePixelRatio(dpr);
        prontos.insert(chave, px);
    }
    p.drawPixmap(r.topLeft(), prontos.value(chave));
}

void relevo(QPainter &p, const QRect &r, const QColor &fundo)
{
    const Cores &c = cores();
    p.fillRect(r, c.linha);
    const QRect d = r.adjusted(1, 1, -1, -1);
    p.fillRect(d, fundo);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    QPainterPath claro, escuro;
    const QRectF f(d);
    const qreal e = 1.5;
    claro.addRect(QRectF(f.left(), f.top(), f.width(), e));
    claro.addRect(QRectF(f.left(), f.top() + e, e, f.height() - e));
    escuro.addRect(QRectF(f.left() + e, f.bottom() - e, f.width() - e, e));
    escuro.addRect(QRectF(f.right() - e, f.top() + e, e, f.height() - 2 * e));
    p.fillPath(claro, c.luz);
    p.fillPath(escuro, c.sombra);
    p.restore();
}

static QList<QPair<QString, double>> quebra(const QFont &f, int largura, const QString &s)
{
    QList<QPair<QString, double>> linhas;
    for (const QString &par : s.split(QLatin1Char('\n'))) {
        QTextLayout l(par, f);
        QTextOption op;
        op.setWrapMode(QTextOption::WordWrap);
        l.setTextOption(op);
        l.beginLayout();
        for (;;) {
            QTextLine li = l.createLine();
            if (!li.isValid()) break;
            li.setLineWidth(qMax(1, largura));
            linhas << qMakePair(par.mid(li.textStart(), li.textLength()).trimmed(), li.naturalTextWidth());
        }
        l.endLayout();
    }
    return linhas;
}

static double corpoDe(const QFont &f)
{
    const QScreen *tela = QGuiApplication::primaryScreen();
    return f.pointSizeF() * (tela ? tela->logicalDotsPerInchY() : 96.0) / 72.0;
}

int alturaDoTexto(const QFont &f, int largura, const QString &s, double entrelinha)
{
    if (s.isEmpty()) return 0;
    return qCeil(quebra(f, largura, s).size() * corpoDe(f) * entrelinha);
}

void pintaTexto(QPainter &p, const QFont &f, const QRect &r, const QString &s, Qt::Alignment al, double entrelinha)
{
    p.setFont(f);
    const QFontMetricsF fm(f);
    const double passo = corpoDe(f) * entrelinha;
    double y = r.top();
    for (const auto &l : quebra(f, r.width(), s)) {
        const double w = fm.horizontalAdvance(l.first);
        double x = r.left();
        if (al & Qt::AlignHCenter) x += (r.width() - w) / 2;
        else if (al & Qt::AlignRight) x += r.width() - w;
        p.drawText(QPointF(x, y + (passo - fm.ascent() - fm.descent()) / 2 + fm.ascent()), l.first);
        y += passo;
    }
}

/// Uma linha só, centrada na altura, com reticências
static void linha(QPainter &p, const QFont &f, const QRectF &r, const QString &s, Qt::Alignment al = Qt::AlignLeft)
{
    p.setFont(f);
    const QFontMetricsF fm(f);
    const QString t = fm.elidedText(s, Qt::ElideRight, r.width() + 1);
    double x = r.left();
    const double w = fm.horizontalAdvance(t);
    if (al & Qt::AlignHCenter) x += (r.width() - w) / 2;
    else if (al & Qt::AlignRight) x += r.width() - w;
    // centra pela altura das maiúsculas: as fontes têm folgas diferentes em cima e embaixo
    p.drawText(QPointF(x, r.center().y() + fm.capHeight() / 2), t);
}

//-----------------------------------------------------------------------------

Botao::Botao(Papel papel, const QString &texto, const QString &icone, QWidget *pai)
    : QAbstractButton(pai), m_papel(papel), m_icone(icone)
{
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    if (papel == Tamanho) { m_px = 12; m_hMin = 36; }
    if (papel == Coluna) { m_px = 12; m_hMin = 42; }
    if (papel == Ferramenta) m_px = 12.5;
    if (papel == Comando) m_px = 12;
    if (papel == Menu) m_px = 14.5;
    if (papel == Tipo) m_hMin = 32;
    setText(texto);
    ajeita();
}

QFont Botao::fonte() const
{
    if (m_temFonte) return m_fonte;
    if (m_papel == Aba) return boldonse(11);
    if (m_papel == Titulo) return boldonse(10.5);
    return Atrito::texto(m_px);
}

void Botao::ajeita()
{
    setSizePolicy(m_largura ? QSizePolicy::Fixed : QSizePolicy::Minimum, QSizePolicy::Fixed);
    if (m_largura) setFixedSize(sizeHint());
    updateGeometry();
    update();
}

void Botao::setLargura(int w) { m_largura = w; ajeita(); }
void Botao::setSub(const QString &s) { m_sub = s; ajeita(); }

void Botao::setLigado(bool v)
{
    if (m_ligado == v) return;
    m_ligado = v;
    ajeita();
}

void Botao::setAmostra(const QImage &img, bool colorida)
{
    m_amostra = img;
    m_colorida = colorida;
    ajeita();
}

void Botao::setDica(const QString &nome, const QString &tecla, const QString &sobre)
{
    QString t = QStringLiteral("<div style=\"width:230px\">");
    if (!nome.isEmpty()) t += QStringLiteral("<b>%1</b>").arg(nome.toHtmlEscaped());
    if (!tecla.isEmpty()) t += QStringLiteral(" &nbsp;<span style=\"color:#EDFF00\">%1</span>").arg(tecla.toHtmlEscaped());
    if (!sobre.isEmpty()) t += QStringLiteral("<br>%1").arg(sobre.toHtmlEscaped());
    setToolTip(t + QStringLiteral("</div>"));
}

QSize Botao::sizeHint() const
{
    const QFontMetricsF fm(fonte());
    const double tw = text().isEmpty() ? 0 : fm.horizontalAdvance(text());
    int w = 0, h = m_hMin;
    switch (m_papel) {
    case Relevo:
    case Forte:
        w = qCeil(tw) + (m_icone.isEmpty() ? 0 : (text().isEmpty() ? 18 : 25)) + (m_papel == Forte ? 15 : 0) + 22;
        break;
    case Ferramenta:
        w = m_largura ? m_largura : 62;
        h = qMax(51, 6 + 24 + 3 + alturaDoTexto(fonte(), w - 4, text(), 1.05) + 5);
        break;
    case Comando:
        w = qMax(48, qCeil(tw) + 16);
        h = 43;
        break;
    case Aba:
        w = qCeil(qMax(tw, QFontMetricsF(Atrito::texto(12.5)).horizontalAdvance(m_sub))) + 26 + 10 + 11 + 22;
        h = 46;
        break;
    case Tipo: {
        w = m_largura ? m_largura : 200;
        h = 5 + 18 + 7 + (m_amostra.isNull() ? 0 : 21);
        if (m_ligado && !m_sub.isEmpty()) h += alturaDoTexto(Atrito::texto(12.5), w - 32, m_sub, 1.22) + 1;
        h = qMax(h, m_hMin);
        break;
    }
    case Tamanho:
    case Coluna:
        w = m_largura ? m_largura : 40;
        if (m_papel == Coluna) h = qMax(m_hMin, 4 + 18 + 2 + alturaDoTexto(fonte(), w - 6, text(), 1.2) + 4);
        break;
    case Menu:
        w = qCeil(tw) + 18;
        h = 27;
        break;
    case Titulo:
        w = qCeil(tw) + 40;
        h = 27;
        break;
    case Nu:
        w = qCeil(tw) + 8;
        break;
    }
    return QSize(m_largura ? m_largura : w, h);
}

bool Botao::event(QEvent *e)
{
    if (e->type() == QEvent::HoverEnter || e->type() == QEvent::HoverLeave) {
        m_sobre = e->type() == QEvent::HoverEnter;
        update();
    }
    return QAbstractButton::event(e);
}

void Botao::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Cores &c = cores();
    const bool on = m_ligado || (isDown() && m_papel != Titulo) || m_papel == Forte;
    const QRect r = rect();
    const QFont f = fonte();
    if (!isEnabled()) p.setOpacity(.4);
    const QColor tinta = on ? QColor(Qt::white) : c.tinta;
    const QColor corpo = on ? c.ativo : c.ifundo;
    p.setPen(tinta);

    switch (m_papel) {
    case Relevo:
    case Forte: {
        if (on) { p.fillRect(r, c.linha); p.fillRect(r.adjusted(1, 1, -1, -1), m_papel == Forte ? preto() : c.ativo); }
        else relevo(p, r, m_sobre ? c.corpo2 : c.corpo);
        const double tw = text().isEmpty() ? 0 : QFontMetricsF(f).horizontalAdvance(text());
        const double ic = m_icone.isEmpty() ? 0 : 18, lamp = (m_papel == Forte || m_ligado) && m_lampada ? (m_papel == Forte ? 8 : 6) : 0;
        double w = tw + (ic ? ic + (tw ? 7 : 0) : 0) + (lamp ? lamp + 7 : 0);
        double x = r.center().x() + .5 - w / 2;
        if (lamp) { p.fillRect(QRectF(qRound(x), qRound(r.center().y() + .5 - lamp / 2), lamp, lamp), lampada()); x += lamp + 7; }
        if (ic) { pintaIcone(p, m_icone, QRectF(x, r.center().y() + .5 - 9, 18, 18), tinta, corpo); x += ic + 7; }
        linha(p, f, QRectF(x, 0, qMin(tw + 2, r.right() - x + 1), r.height()), text());
        break;
    }
    case Ferramenta:
    case Comando: {
        if (on) p.fillRect(r, c.ativo);
        else if (m_sobre) { p.fillRect(r, c.linha); p.fillRect(r.adjusted(1, 1, -1, -1), c.corpo2); }
        const int ic = m_papel == Comando ? 22 : 24;
        pintaIcone(p, m_icone, QRectF((r.width() - ic) / 2.0, m_papel == Comando ? 4 : 7, ic, ic), tinta, corpo);
        if (m_papel == Comando) linha(p, f, QRectF(0, 26, r.width(), 15), text(), Qt::AlignHCenter);
        else pintaTexto(p, f, QRect(2, 33, r.width() - 4, r.height() - 33), text(), Qt::AlignHCenter, 1.05);
        if (m_ligado) p.fillRect(QRect(r.right() - (m_papel == Comando ? 8 : 10), m_papel == Comando ? 4 : 5, m_papel == Comando ? 5 : 6, m_papel == Comando ? 5 : 6), lampada());
        break;
    }
    case Aba: {
        if (on) p.fillRect(r, c.ativo);
        else relevo(p, r, m_sobre ? c.corpo2 : c.corpo);
        pintaIcone(p, m_icone, QRectF(12, 10, 26, 26), tinta, corpo);
        linha(p, f, QRectF(48, 7, r.width() - 50, 16), text());
        p.setPen(on ? QColor(0xd6, 0xd6, 0xd6) : c.fraca);
        linha(p, Atrito::texto(12.5), QRectF(48, 24, r.width() - 50, 15), m_sub);
        if (m_ligado) p.fillRect(QRect(r.right() - 13, 6, 7, 7), lampada());
        break;
    }
    case Tipo: {
        if (on) p.fillRect(r, preto());
        else if (m_sobre) p.fillRect(r, c.corpo2);
        const int x = m_ligado ? 23 : 9;
        if (m_ligado) p.fillRect(QRect(9, 12, 7, 7), lampada());
        linha(p, f, QRectF(x, 6, r.width() - x - 6, 18), text());
        int y = 25;
        if (!m_amostra.isNull()) {
            QImage a = m_amostra;
            if (!m_colorida && (on || AtritoLook::graphite())) a.invertPixels(QImage::InvertRgb);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(QRectF(x, y, r.width() - x - 9, 20), a);
            y += 20;
        }
        if (m_ligado && !m_sub.isEmpty()) {
            p.setPen(QColor(255, 255, 255, 215));
            pintaTexto(p, Atrito::texto(12.5), QRect(x, y, r.width() - x - 9, r.height() - y), m_sub, Qt::AlignLeft, 1.22);
        }
        p.fillRect(QRect(0, r.bottom(), r.width(), 1), c.fio);
        break;
    }
    case Tamanho:
    case Coluna: {
        if (on) { p.fillRect(r, c.linha); p.fillRect(r.adjusted(1, 1, -1, -1), c.ativo); }
        else relevo(p, r, m_sobre ? c.corpo2 : c.corpo);
        if (m_papel == Tamanho) {
            p.setRenderHint(QPainter::Antialiasing);
            p.setBrush(tinta);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(r.width() / 2.0, 12), m_ponto / 2, m_ponto / 2);
            p.setPen(tinta);
            linha(p, f, QRectF(0, 21, r.width(), 13), text(), Qt::AlignHCenter);
        } else {
            pintaIcone(p, m_icone, QRectF((r.width() - 18) / 2.0, 5, 18, 18), tinta, corpo);
            pintaTexto(p, f, QRect(3, 25, r.width() - 6, r.height() - 25), text(), Qt::AlignHCenter, 1.2);
        }
        break;
    }
    case Menu:
        if (on || m_sobre) { p.fillRect(r, c.ativo); p.setPen(Qt::white); }
        linha(p, f, r, text(), Qt::AlignHCenter);
        break;
    case Titulo: {
        p.fillRect(r, c.titulo);
        p.fillRect(QRect(0, r.bottom(), r.width(), 1), c.linha);
        p.setPen(Qt::white);
        linha(p, f, QRectF(9, 0, r.width() - 34, r.height() - 1), text());
        p.setRenderHint(QPainter::Antialiasing);
        const QPointF o(r.width() - 15, 13);
        QPolygonF seta;
        if (m_fechado) seta << o + QPointF(-3.5, -5.5) << o + QPointF(3.5, 0) << o + QPointF(-3.5, 5.5);
        else seta << o + QPointF(-5.5, -3.5) << o + QPointF(5.5, -3.5) << o + QPointF(0, 3.5);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawPolygon(seta);
        break;
    }
    case Nu:
        linha(p, f, r, text());
        break;
    }
}

//-----------------------------------------------------------------------------

Faixa::Faixa(const QString &nome, int min, int max, const QString &un, double curva, const QString &dica, int largura, QWidget *pai)
    : QWidget(pai), m_nome(nome), m_un(un), m_dica(dica), m_min(min), m_max(max), m_curva(curva > 0 ? curva : 1)
{
    setFixedSize(largura, 7 + 18 + 22 + (dica.isEmpty() ? 0 : alturaDoTexto(Atrito::texto(12.5), largura, dica) + 1));
    setFocusPolicy(Qt::ClickFocus);
}

void Faixa::setValor(int v)
{
    v = qBound(m_min, v, m_max);
    if (v == m_v) return;
    m_v = v;
    update();
}

double Faixa::pos() const
{
    return m_max == m_min ? 0 : std::pow(double(m_v - m_min) / (m_max - m_min), 1.0 / m_curva);
}

void Faixa::dePos(double x)
{
    const double q = qBound(0.0, (x - 6) / (width() - 12), 1.0);
    const int v = qRound(m_min + (m_max - m_min) * std::pow(q, m_curva));
    if (v == m_v) return;
    m_v = v;
    update();
    Q_EMIT mudou(v);
}

void Faixa::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Cores &c = cores();
    p.setPen(c.tinta);
    linha(p, Atrito::texto(13), QRectF(0, 7, width(), 18), QStringLiteral("%1 %2").arg(m_v).arg(m_un).trimmed(), Qt::AlignRight);
    const QFont forte = Atrito::texto(13, true);
    p.fillRect(QRect(width() - 70, 7, 70, 18), palette().color(QPalette::Window).alpha() ? c.corpo : c.corpo);
    const QString valor = QStringLiteral("%1 %2").arg(m_v).arg(m_un).trimmed();
    linha(p, forte, QRectF(0, 7, width(), 18), valor, Qt::AlignRight);
    linha(p, Atrito::texto(13.5), QRectF(0, 7, width() - qMin(60.0, QFontMetricsF(forte).horizontalAdvance(valor) + 5), 18), m_nome);
    const QRect trilho(0, 32, width(), 8);
    p.fillRect(trilho, c.linha);
    p.fillRect(trilho.adjusted(1, 1, -1, -1), c.poco);
    const double x = 6 + pos() * (width() - 12);
    p.fillRect(QRectF(1, 33, x - 1, 6), c.tinta);
    relevo(p, QRect(qRound(x) - 6, 26, 12, 20), c.corpo);
    if (!m_dica.isEmpty()) {
        p.setPen(c.fraca);
        pintaTexto(p, Atrito::texto(12.5), QRect(0, 47, width(), height() - 47), m_dica);
    }
}

void Faixa::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || e->pos().y() < 22 || e->pos().y() > 48) return;
    m_arrasta = true;
    dePos(e->pos().x());
}

void Faixa::mouseMoveEvent(QMouseEvent *e) { if (m_arrasta) dePos(e->pos().x()); }

void Faixa::mouseReleaseEvent(QMouseEvent *)
{
    if (!m_arrasta) return;
    m_arrasta = false;
    Q_EMIT soltou(m_v);
}

void Faixa::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->pos().y() > 25) return;
    // dois cliques no número: escrever o valor
    if (!m_edita) {
        m_edita = new QLineEdit(this);
        m_edita->setFont(Atrito::texto(13, true));
        connect(m_edita, &QLineEdit::editingFinished, this, [this] {
            if (!m_edita->isVisible()) return;
            m_edita->hide();
            bool ok = false;
            const int v = m_edita->text().remove(QRegularExpression(QStringLiteral("[^0-9-]"))).toInt(&ok);
            if (!ok) return;
            setValor(v);
            Q_EMIT mudou(m_v);
            Q_EMIT soltou(m_v);
        });
    }
    m_edita->setGeometry(width() - 64, 3, 64, 23);
    m_edita->setText(QString::number(m_v));
    m_edita->show();
    m_edita->selectAll();
    m_edita->setFocus();
}

void Faixa::keyPressEvent(QKeyEvent *e)
{
    const int d = e->key() == Qt::Key_Right || e->key() == Qt::Key_Up ? 1 : e->key() == Qt::Key_Left || e->key() == Qt::Key_Down ? -1 : 0;
    if (!d) return QWidget::keyPressEvent(e);
    setValor(m_v + d);
    Q_EMIT mudou(m_v);
    Q_EMIT soltou(m_v);
}

//-----------------------------------------------------------------------------

Liga::Liga(const QString &nome, const QString &dica, int largura, QWidget *pai)
    : QAbstractButton(pai), m_dica(dica)
{
    setText(nome);
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::PointingHandCursor);
    const int w = largura - 26;
    setFixedSize(largura, 5 + qMax(17, alturaDoTexto(Atrito::texto(13.5), w, nome) + alturaDoTexto(Atrito::texto(12.5), w, dica)) + 4);
}

void Liga::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Cores &c = cores();
    if (!isEnabled()) p.setOpacity(.45);
    p.fillRect(QRect(0, 5, 17, 17), c.linha);
    p.fillRect(QRect(1, 6, 15, 15), c.poco);
    if (m_ligado) p.fillRect(QRect(4, 9, 9, 9), c.tinta);
    p.setPen(c.tinta);
    const int w = width() - 26, h = alturaDoTexto(Atrito::texto(13.5), w, text());
    pintaTexto(p, Atrito::texto(13.5), QRect(26, 5, w, h), text());
    p.setPen(c.fraca);
    if (!m_dica.isEmpty()) pintaTexto(p, Atrito::texto(12.5), QRect(26, 5 + h, w, height()), m_dica);
}

//-----------------------------------------------------------------------------

Rotulo::Rotulo(const QString &t, const QFont &f, int largura, Cor cor, bool comLinha, QWidget *pai)
    : QWidget(pai), m_t(t), m_f(f), m_largura(largura), m_cor(cor), m_linha(comLinha)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    if (m_largura) setFixedSize(sizeHint());
    else setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
}

void Rotulo::setTexto(const QString &t)
{
    if (t == m_t) return;
    m_t = t;
    if (m_largura) setFixedSize(sizeHint());
    updateGeometry();
    update();
}

QSize Rotulo::sizeHint() const
{
    if (m_largura) return QSize(m_largura, alturaDoTexto(m_f, m_largura, m_t));
    return QSize(qCeil(QFontMetricsF(m_f).horizontalAdvance(m_t)) + 2, qCeil(corpoDe(m_f) * (m_f.family() == QLatin1String("Boldonse") ? 1.7 : 1.3)));
}

QSize Rotulo::minimumSizeHint() const { return m_largura ? sizeHint() : QSize(0, sizeHint().height()); }

void Rotulo::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setPen(m_cor == Fraca ? cores().fraca : cores().tinta);
    if (m_largura && !m_linha) return pintaTexto(p, m_f, rect(), m_t);
    linha(p, m_f, rect(), m_t);
    if (m_linha) {
        const int x = qCeil(QFontMetricsF(m_f).horizontalAdvance(m_t)) + 6;
        p.fillRect(QRect(x, height() / 2, width() - x, 1), cores().fio);
    }
}

//-----------------------------------------------------------------------------

Painel::Painel(const QString &titulo, QWidget *pai)
    : QWidget(pai), m_corpo(new QWidget(this)), m_miolo(new QVBoxLayout(m_corpo))
{
    QVBoxLayout *l = new QVBoxLayout(this);
    l->setContentsMargins(1, 1, 1, 1);
    l->setSpacing(0);
    if (!titulo.isEmpty()) {
        m_titulo = new Botao(Botao::Titulo, titulo);
        m_titulo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        connect(m_titulo, &Botao::clicked, this, [this] { setFechado(!m_fechado); Q_EMIT mudou(m_fechado); });
        l->addWidget(m_titulo);
    }
    m_miolo->setContentsMargins(0, 0, 0, 0);
    m_miolo->setSpacing(0);
    l->addWidget(m_corpo, 1);
}

void Painel::setFechado(bool v)
{
    m_fechado = v;
    m_corpo->setVisible(!v);
    if (m_titulo) m_titulo->setFechado(v);
    updateGeometry();
}

void Painel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), cores().linha);
    p.fillRect(rect().adjusted(1, 1, -1, -1), cores().corpo);
}

void Mesa::paintEvent(QPaintEvent *)
{
    static QHash<QRgb, QPixmap> tijolos;
    const Cores &c = cores();
    if (!tijolos.contains(c.mesa1.rgb())) {
        QPixmap t(4, 4);
        t.fill(c.mesa1);
        QPainter q(&t);
        q.fillRect(0, 0, 2, 2, c.mesa2);
        q.fillRect(2, 2, 2, 2, c.mesa2);
        q.end();
        tijolos.insert(c.mesa1.rgb(), t);
    }
    QPainter p(this);
    p.drawTiledPixmap(rect(), tijolos.value(c.mesa1.rgb()));
}

void Barra::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), m_l == Poco ? cores().poco : cores().corpo);
    if (m_l == Embaixo) p.fillRect(0, height() - 1, width(), 1, cores().linha);
    if (m_l == EmCima) p.fillRect(0, 0, width(), 1, cores().linha);
}

//-----------------------------------------------------------------------------

Rolagem::Rolagem(bool poco, QWidget *pai)
    : QScrollArea(pai), m_poco(poco)
{
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setWidgetResizable(true);
    setObjectName(QStringLiteral("atritoRolagem"));
    // barra fina, para não roubar espaço das colunas
    setStyleSheet(QStringLiteral(
        "#atritoRolagem{background:transparent;border:0}"
        "#atritoRolagem QScrollBar:vertical{width:8px;background:transparent;border:0;margin:0}"
        "#atritoRolagem QScrollBar::handle:vertical{background:#8a8a8a;border:0;min-height:26px;margin:0 1px}"
        "#atritoRolagem QScrollBar::add-line,#atritoRolagem QScrollBar::sub-line{height:0;border:0}"
        "#atritoRolagem QScrollBar::add-page,#atritoRolagem QScrollBar::sub-page{background:transparent}"));
    viewport()->setAutoFillBackground(false);
    if (poco) setViewportMargins(1, 1, 1, 1);
}

void Rolagem::setConteudo(QWidget *w)
{
    w->setAutoFillBackground(false);
    setWidget(w);
    w->setAutoFillBackground(false);
}

void Rolagem::paintEvent(QPaintEvent *e)
{
    if (m_poco) {
        QPainter p(viewport());
        p.fillRect(viewport()->rect(), cores().poco);
    }
    QScrollArea::paintEvent(e);
}

void Rolagem::resizeEvent(QResizeEvent *e) { QScrollArea::resizeEvent(e); }

//-----------------------------------------------------------------------------

Fluxo::Fluxo(QWidget *pai, int espaco, bool estica)
    : QLayout(pai), m_espaco(espaco), m_estica(estica)
{
    setContentsMargins(0, 0, 0, 0);
}

Fluxo::~Fluxo() { qDeleteAll(m_itens); }

QSize Fluxo::minimumSize() const
{
    QSize s;
    for (QLayoutItem *i : m_itens) s = s.expandedTo(i->minimumSize());
    return s;
}

int Fluxo::arruma(const QRect &r, bool soMede) const
{
    int y = r.y();
    for (int i = 0; i < m_itens.size();) {
        int w = 0, h = 0, n = i;
        while (n < m_itens.size()) {
            const QSize s = m_itens[n]->sizeHint();
            if (n > i && w + m_espaco + s.width() > r.width()) break;
            w += (n > i ? m_espaco : 0) + s.width();
            h = qMax(h, s.height());
            n++;
        }
        if (!soMede) {
            double x = r.x();
            const double sobra = m_estica ? double(r.width() - w) / (n - i) : 0;
            for (int k = i; k < n; k++) {
                const double lw = m_itens[k]->sizeHint().width() + sobra;
                m_itens[k]->setGeometry(QRect(qRound(x), y, qRound(x + lw) - qRound(x), h));
                x += lw + m_espaco;
            }
        }
        y += h + m_espaco;
        i = n;
    }
    return m_itens.isEmpty() ? 0 : y - m_espaco - r.y();
}

//-----------------------------------------------------------------------------

Lista::Lista(const QList<ItemDeMenu> &itens, QWidget *pai)
    : QWidget(pai, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint), m_itens(itens)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    const QFontMetricsF fm(Atrito::texto(14)), ft(Atrito::texto(12));
    double w = 270;
    int y = 7;
    for (const ItemDeMenu &i : m_itens) {
        const int h = i.titulo ? (y == 7 ? 21 : 27) : 28;
        m_linhas << QRect(1, y, 0, h);
        y += h;
        w = qMax(w, fm.horizontalAdvance(i.nome) + ft.horizontalAdvance(i.tecla) + 75);
    }
    for (QRect &r : m_linhas) r.setWidth(qCeil(w) - 2);
    // 3 px a mais para a sombra dura
    setFixedSize(qCeil(w) + 3, y + 9 + 3);
}

void Lista::abre(const QPoint &g)
{
    QPoint o = g;
    if (const QScreen *t = QGuiApplication::screenAt(g)) {
        const QRect a = t->availableGeometry();
        o.setX(qBound(a.left(), o.x(), qMax(a.left(), a.right() - width())));
        o.setY(qBound(a.top(), o.y(), qMax(a.top(), a.bottom() - height())));
    }
    move(o);
    show();
    setFocus();
}

void Lista::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Cores &c = cores();
    const QRect r = rect().adjusted(0, 0, -3, -3);
    p.fillRect(r.translated(3, 3), Qt::black);
    p.fillRect(r, c.linha);
    p.fillRect(r.adjusted(1, 1, -1, -1), c.corpo);
    for (int i = 0; i < m_itens.size(); i++) {
        const ItemDeMenu &it = m_itens[i];
        const QRect l = m_linhas[i];
        if (it.titulo) {
            p.setPen(c.fraca);
            linha(p, Atrito::texto(12.5, true), QRectF(l.left() + 14, l.bottom() - 18, l.width() - 28, 16), it.nome);
            continue;
        }
        const bool on = i == m_sel && it.vale;
        if (on) p.fillRect(l, c.ativo);
        const QColor tinta = on ? QColor(Qt::white) : c.tinta;
        p.setOpacity(it.vale ? 1 : .5);
        if (it.ligado && it.ligado()) {
            p.fillRect(QRect(l.left() + 12, l.center().y() - 5, 12, 12), preto());
            p.fillRect(QRect(l.left() + 14, l.center().y() - 3, 8, 8), lampada());
        } else if (!it.icone.isEmpty()) {
            pintaIcone(p, it.icone, QRectF(l.left() + 10, l.center().y() - 7, 16, 16), tinta, on ? c.ativo : c.ifundo);
        }
        p.setPen(tinta);
        linha(p, Atrito::texto(14), QRectF(l.left() + 36, l.top(), l.width() - 50, l.height()), it.nome);
        p.setOpacity(it.vale ? .75 : .4);
        linha(p, Atrito::texto(12), QRectF(l.left(), l.top(), l.width() - 14, l.height()), it.tecla, Qt::AlignRight);
        p.setOpacity(1);
    }
}

int Lista::linhaEm(const QPoint &p) const
{
    for (int i = 0; i < m_linhas.size(); i++) {
        if (!m_itens[i].titulo && m_linhas[i].contains(p)) return i;
    }
    return -1;
}

void Lista::mouseMoveEvent(QMouseEvent *e)
{
    m_mexeu = true;
    const int s = linhaEm(e->pos());
    if (s != m_sel) { m_sel = s; update(); }
    if (!rect().contains(e->pos()) && aoPassarFora) {
        const QPoint g = mapToGlobal(e->pos());
        const auto f = aoPassarFora;
        if (f(g)) close();
    }
}

void Lista::mouseReleaseEvent(QMouseEvent *e)
{
    const int s = linhaEm(e->pos());
    if (s < 0) {
        if (!rect().contains(e->pos()) && m_mexeu) return;
        return;
    }
    if (!m_itens[s].vale) return;
    const auto f = m_itens[s].faz;
    close();
    if (f) f();
}

void Lista::keyPressEvent(QKeyEvent *e)
{
    const int d = e->key() == Qt::Key_Down ? 1 : e->key() == Qt::Key_Up ? -1 : 0;
    if (d) {
        int s = m_sel;
        for (int n = 0; n < m_itens.size(); n++) {
            s = (s + d + m_itens.size()) % m_itens.size();
            if (!m_itens[s].titulo && m_itens[s].vale) break;
        }
        m_sel = s;
        update();
    } else if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && m_sel >= 0) {
        const auto f = m_itens[m_sel].faz;
        close();
        if (f) f();
    } else {
        QWidget::keyPressEvent(e);   // Esc fecha
        if (e->key() == Qt::Key_Escape) close();
    }
}

void Lista::hideEvent(QHideEvent *e)
{
    QWidget::hideEvent(e);
    Q_EMIT fechou();
}

} // namespace Atrito
