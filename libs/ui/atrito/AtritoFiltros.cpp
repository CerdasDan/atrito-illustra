/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoFiltros.h"
#include "AtritoJanela.h"
#include "AtritoMotor.h"
#include "AtritoPecas.h"

#include <KisDocument.h>
#include <KisGlobalResourcesInterface.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <filter/kis_filter.h>
#include <filter/kis_filter_configuration.h>
#include <filter/kis_filter_registry.h>
#include <kis_filter_manager.h>
#include <kis_image.h>
#include <kis_node_manager.h>
#include <kis_paint_device.h>
#include <kis_paint_layer.h>
#include <kis_painter.h>
#include <kis_transaction.h>
#include <kundo2magicstring.h>

#include <QHBoxLayout>
#include <QTimer>
#include <QVBoxLayout>

using namespace Atrito;

namespace AtritoFiltros
{

static QString T(const char *s) { return QString::fromUtf8(s); }

const QList<Filtro> &lista()
{
    static const QList<Filtro> l = {
        {T("fbc"), T("Brilho e contraste"), T("filtro níveis levels curvas"), {{T("b"), T("Brilho"), -100, 100, 0, QString()}, {T("c"), T("Contraste"), -100, 100, 0, QString()}}},
        {T("fms"), T("Matiz e saturação"), T("filtro cor hue"), {{T("h"), T("Matiz"), -180, 180, 0, T("°")}, {T("s"), T("Saturação"), -100, 100, 0, QString()}, {T("v"), T("Luz"), -100, 100, 0, QString()}}},
        {T("fdes"), T("Desfoque"), T("filtro blur gaussiano desfocar borrar embaçar suavizar"), {{T("r"), T("Força"), 1, 80, 8, T("px")}}},
        {T("flim"), T("Extrair o traço"), T("filtro limiar threshold extract line limpar scan preto puro"), {{T("t"), T("Corte"), 5, 250, 150, QString()}}}};
    return l;
}

static KisFilterConfigurationSP receita(const QString &id, const QHash<QString, int> &v)
{
    const QString motor = id == QLatin1String("fbc") ? T("levels") : id == QLatin1String("fms") ? T("hsvadjustment") : T("gaussian blur");
    KisFilterSP f = KisFilterRegistry::instance()->value(motor);
    if (!f) return nullptr;
    KisFilterConfigurationSP c = f->defaultConfiguration(KisGlobalResourcesInterface::instance());
    if (id == QLatin1String("fms")) {
        c->setProperty("h", v.value(T("h")));
        c->setProperty("s", v.value(T("s")));
        c->setProperty("v", v.value(T("v")));
        c->setProperty("type", 1);
        c->setProperty("colorize", false);
    } else if (id == QLatin1String("fdes")) {
        c->setProperty("horizRadius", v.value(T("r")));
        c->setProperty("vertRadius", v.value(T("r")));
        c->setProperty("lockAspect", true);
    } else {
        // brilho anda com o meio-tom; contraste aperta (ou abre) as pontas
        const double b = v.value(T("b")) / 100.0, k = v.value(T("c")) / 100.0;
        c->setProperty("blackvalue", qBound(0, qRound(k > 0 ? k * 110 : 0.0), 126));
        c->setProperty("whitevalue", qBound(129, qRound(255 - (k > 0 ? k * 110 : 0.0)), 255));
        c->setProperty("gammavalue", qBound(.1, std::pow(3.0, b), 10.0));
        c->setProperty("outblackvalue", qBound(0, qRound(k < 0 ? -k * 110 : 0.0), 126));
        c->setProperty("outwhitevalue", qBound(129, qRound(255 - (k < 0 ? -k * 110 : 0.0)), 255));
    }
    return c;
}

/// Fica só o traço: o papel some e a tinta vira preto puro
static void extrai(KisPaintDeviceSP de, KisPaintDeviceSP para, const QRect &r, int corte)
{
    QImage i = de->convertToQImage(nullptr, r.x(), r.y(), r.width(), r.height(), KoColorConversionTransformation::internalRenderingIntent(), KoColorConversionTransformation::internalConversionFlags())
                   .convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < i.height(); y++) {
        QRgb *l = reinterpret_cast<QRgb *>(i.scanLine(y));
        for (int x = 0; x < i.width(); x++) {
            const double t = qAlpha(l[x]) / 255.0;   // o que é transparente conta como papel branco
            const double luz = (qRed(l[x]) * .3 + qGreen(l[x]) * .59 + qBlue(l[x]) * .11) * t + 255 * (1 - t);
            const double a = qBound(0.0, (corte - luz) / 18 + .5, 1.0);
            l[x] = qRgba(17, 17, 17, qRound(255 * a));
        }
    }
    para->clear(r);
    para->convertFromQImage(i, nullptr, r.x(), r.y());
}

void abre(AtritoJanela *j, const QString &id)
{
    Filtro filtro;
    for (const Filtro &f : lista()) if (f.id == id) filtro = f;
    AtritoMotor *m = j->motor();
    KisViewManager *vm = m->vm();
    KisNodeSP n = vm->nodeManager()->activeNode();
    if (!n || !n->paintDevice() || !n->isEditable()) return j->avisa(T("Escolha uma camada de desenho destravada"));
    if (n->paintDevice()->exactBounds().isEmpty()) return j->avisa(T("A camada está vazia. Escolha uma com desenho."));

    auto valores = QSharedPointer<QHash<QString, int>>::create();
    for (const Controle &c : filtro.controles) valores->insert(c.k, c.v);
    const bool traco = id == QLatin1String("flim");
    KisImageSP img = m->imagem();
    KisPaintDeviceSP original = traco ? KisPaintDeviceSP(new KisPaintDevice(*n->paintDevice())) : KisPaintDeviceSP();
    const QRect area = traco ? (n->paintDevice()->exactBounds() & img->bounds()) : QRect();

    auto mostra = [=]() mutable {
        if (traco) {
            img->waitForDone();
            extrai(original, n->paintDevice(), area, valores->value(T("t")));
            n->setDirty(area);
        } else {
            if (vm->filterManager()->isStrokeRunning()) vm->filterManager()->cancelRunningStroke();
            if (KisFilterConfigurationSP c = receita(id, *valores)) vm->filterManager()->apply(c);
        }
    };
    auto volta = [=]() mutable {
        if (traco) {
            img->waitForDone();
            n->paintDevice()->makeCloneFrom(original, original->extent());
            n->setDirty(area);
        } else if (vm->filterManager()->isStrokeRunning()) {
            vm->filterManager()->cancelRunningStroke();
        }
    };

    QWidget *w = new QWidget;
    QVBoxLayout *l = new QVBoxLayout(w);
    l->setContentsMargins(14, 8, 14, 14);
    QTimer *espera = new QTimer(w);
    espera->setSingleShot(true);
    espera->setInterval(60);
    QObject::connect(espera, &QTimer::timeout, w, mostra);
    for (const Controle &c : filtro.controles) {
        Faixa *f = new Faixa(c.nome, c.min, c.max, c.un, 1, QString(), 392);
        f->setValor(c.v);
        const QString k = c.k;
        QObject::connect(f, &Faixa::mudou, w, [valores, k, espera](int v) { valores->insert(k, v); espera->start(); });
        l->addWidget(f);
    }
    QWidget *pe = new QWidget;
    QHBoxLayout *h = new QHBoxLayout(pe);
    h->setContentsMargins(14, 10, 14, 10);
    h->setSpacing(8);
    h->addStretch(1);
    Botao *nao = new Botao(Botao::Relevo, T("Desistir")), *sim = new Botao(Botao::Forte, T("Aplicar"));
    for (Botao *b : {nao, sim}) { b->setAlturaMinima(36); h->addWidget(b); }
    QWidget *folha = j->abreFolha(filtro.nome + T(" · ") + n->name(), w, 420, pe);
    folha->setProperty("claro", true);   // sem escurecer: o resultado aparece na página
    folha->update();
    j->aoFecharFolha = volta;
    QObject::connect(nao, &Botao::clicked, j, &AtritoJanela::fechaFolha);
    QObject::connect(sim, &Botao::clicked, j, [=]() mutable {
        espera->stop();
        j->aoFecharFolha = {};
        if (traco) {
            volta();
            KisPaintDeviceSP d = n->paintDevice();
            KisTransaction t(kundo2_noi18n(filtro.nome), d);
            extrai(original, d, area, valores->value(T("t")));
            t.commit(img->undoAdapter());
            n->setDirty(area);
        } else {
            mostra();
            vm->filterManager()->finish();
        }
        j->fechaFolha();
    });
    if (traco || id == QLatin1String("fdes")) mostra();
}

} // namespace AtritoFiltros
