/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoMotor.h"
#include "AtritoEstado.h"
#include "AtritoSimetria.h"

#include <KisDocument.h>
#include <KisMainWindow.h>
#include <KisPart.h>
#include <KisResourceServerProvider.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <KoCanvasController.h>
#include <KoCanvasResourceProvider.h>
#include <KoCanvasResourcesIds.h>
#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <KoCompositeOpRegistry.h>
#include <KoToolManager.h>
#include <KoZoomMode.h>
#include <brushengine/kis_uniform_paintop_property.h>
#include <kactioncollection.h>
#include <kis_canvas2.h>
#include <kis_canvas_controller.h>
#include <kis_canvas_resource_provider.h>
#include <kis_config.h>
#include <kis_group_layer.h>
#include <kis_layer_utils.h>
#include <KoDocumentInfo.h>
#include <QDir>
#include <kis_guides_config.h>
#include <kis_image.h>
#include <kis_node_manager.h>
#include <kis_paint_device.h>
#include <kis_paint_information.h>
#include <kis_paint_layer.h>
#include <kis_painting_assistant.h>
#include <kis_painting_assistants_decoration.h>
#include <kis_paintop_box.h>
#include <kis_paintop_preset.h>
#include <kis_paintop_settings.h>
#include <kis_shape_layer.h>
#include <kis_smoothing_options.h>
#include <kis_tool_freehand.h>
#include <kis_tool_multihand_helper.h>
#include <strokes/freehand_stroke.h>
#include <strokes/KisFreehandStrokeInfo.h>
#include <KisAsynchronousStrokeUpdateHelper.h>
#include <kis_resources_snapshot.h>
#include <kundo2magicstring.h>

#include <utils/KisRecentDocumentsModelWrapper.h>
#include <QAction>
#include <QFileInfo>
#include <QStandardItemModel>
#include <QUrl>
#include <QJsonObject>
#include <cmath>

AtritoMotor::AtritoMotor(KisMainWindow *janela)
    : QObject(janela), m_janela(janela)
{
    AtritoEstado *e = AtritoEstado::instance();
    connect(e, &AtritoEstado::mudouFerramenta, this, &AtritoMotor::aplicaFerramenta);
    connect(e, &AtritoEstado::mudouValor, this, &AtritoMotor::aplicaValor);
    connect(e, &AtritoEstado::mudouReguas, this, &AtritoMotor::aplicaReguas);
    connect(janela, SIGNAL(activeViewChanged()), SLOT(mudouVista()));
    m_imagem.setSingleShot(true);
    m_imagem.setInterval(350);
    connect(&m_imagem, &QTimer::timeout, this, &AtritoMotor::mudouImagem);
    m_camada.setSingleShot(true);
    m_camada.setInterval(30);
    connect(&m_camada, &QTimer::timeout, this, &AtritoMotor::mudouCamada);
    m_recentes = KisConfig(true).readEntry<QString>("AtritoCoresUsadas", QString()).split(QLatin1Char(','), Qt::SkipEmptyParts);
}

KisViewManager *AtritoMotor::vm() const { return m_janela ? m_janela->viewManager() : nullptr; }
KisView *AtritoMotor::vista() const { return m_janela ? m_janela->activeView() : nullptr; }
KisDocument *AtritoMotor::documento() const { return vista() ? vista()->document() : nullptr; }
KisImageSP AtritoMotor::imagem() const { return vista() ? KisImageSP(vista()->image()) : KisImageSP(); }
KisCanvas2 *AtritoMotor::tela() const { return vista() ? vista()->canvasBase() : nullptr; }

QAction *AtritoMotor::acao(const QString &nome) const
{
    return m_janela ? m_janela->actionCollection()->action(nome) : nullptr;
}

bool AtritoMotor::aciona(const QString &nome)
{
    QAction *a = acao(nome);
    if (!a || !a->isEnabled()) return false;
    a->trigger();
    return true;
}

static KoColor corDoMotor(const QColor &c);

//-------------------------------------------------------------- vista

void AtritoMotor::mudouVista()
{
    m_ligacoes.clear();
    KisCanvasResourceProvider *r = vm() ? vm()->canvasResourceProvider() : nullptr;
    if (r) {
        m_ligacoes.addConnection(r, SIGNAL(sigFGColorChanged(KoColor)), this, SIGNAL(mudouCor()));
        m_ligacoes.addConnection(r, SIGNAL(sigBGColorChanged(KoColor)), this, SIGNAL(mudouCor()));
        m_ligacoes.addConnection(r, SIGNAL(sigFGColorUsed(KoColor)), this, SLOT(corUsada()));
        m_ligacoes.addConnection(r, SIGNAL(sigNodeChanged(KisNodeSP)), &m_camada, SLOT(start()));
        m_ligacoes.addConnection(r->resourceManager(), SIGNAL(canvasResourceChanged(int,QVariant)), this, SLOT(mudouRecurso(int,QVariant)));
    }
    if (KisImageSP img = imagem()) {
        for (const char *s : {SIGNAL(sigImageUpdated(QRect)), SIGNAL(sigSizeChanged(QPointF,QPointF)), SIGNAL(sigLayersChangedAsync()),
                              SIGNAL(sigNodeAddedAsync(KisNodeSP,KisNodeAdditionFlags)), SIGNAL(sigRemoveNodeAsync(KisNodeSP)), SIGNAL(sigNodeChanged(KisNodeSP))}) {
            m_ligacoes.addConnection(img.data(), s, &m_imagem, SLOT(start()));
        }
        for (const char *s : {SIGNAL(sigLayersChangedAsync()), SIGNAL(sigNodeAddedAsync(KisNodeSP,KisNodeAdditionFlags)),
                              SIGNAL(sigRemoveNodeAsync(KisNodeSP)), SIGNAL(sigNodeChanged(KisNodeSP))}) {
            m_ligacoes.addConnection(img.data(), s, &m_camada, SLOT(start()));
        }
        const double ppp = img->xRes() * 72.0;
        AtritoEstado::instance()->setFatorDaPagina(ppp > 100 ? ppp / 150.0 : 1.0);
    }
    if (KisCanvas2 *c = tela()) {
        if (!m_comecou) {
            m_comecou = true;
            if (cor() == QColor(Qt::black)) setCor(QColor(17, 17, 17));
            if (cor2() == QColor(Qt::black)) vm()->canvasResourceProvider()->setBGColor(corDoMotor(Qt::white));
        }
        QObject *o = c->canvasController()->proxyObject;
        m_ligacoes.addConnection(o, SIGNAL(effectiveZoomChanged(qreal)), this, SIGNAL(mudouVistaDaPagina()));
        m_ligacoes.addConnection(o, SIGNAL(documentRotationChanged(qreal)), this, SIGNAL(mudouVistaDaPagina()));
        m_ligacoes.addConnection(o, SIGNAL(documentMirrorStatusChanged(bool,bool)), this, SIGNAL(mudouVistaDaPagina()));
        QTimer::singleShot(0, this, &AtritoMotor::aplicaFerramenta);
        QTimer::singleShot(0, this, &AtritoMotor::aplicaReguas);
    }
    Q_EMIT mudouDocumento();
    Q_EMIT mudouCor();
    Q_EMIT mudouVistaDaPagina();
}

/// Mudar o tamanho direto na página também mexe na nossa coluna de ajustes
void AtritoMotor::mudouRecurso(int k, const QVariant &v)
{
    AtritoEstado *e = AtritoEstado::instance();
    if (m_aplicando || !e->dadosDoTipo().contains(QLatin1String("pincel"))) return;
    m_aplicando = true;
    if (k == KoCanvasResource::Size) e->setValor(QStringLiteral("tam"), qMax(1, qRound(v.toDouble())));
    if (k == KoCanvasResource::Opacity) e->setValor(QStringLiteral("op"), qRound(v.toDouble() * 100));
    m_aplicando = false;
}

double AtritoMotor::zoom() const
{
    if (!tela() || !imagem()) return 1;
    return tela()->canvasController()->zoomState().zoom;
}

double AtritoMotor::rotacao() const { return tela() ? tela()->rotationAngle() : 0; }
bool AtritoMotor::espelhada() const { return tela() && tela()->xAxisMirrored(); }

void AtritoMotor::ajustaNaTela()
{
    if (!tela()) return;
    // a página inteira, com uma folga em volta
    tela()->canvasController()->setZoom(KoZoomMode::ZOOM_PAGE, 1);
    tela()->canvasController()->setZoom(KoZoomMode::ZOOM_CONSTANT, zoom() * .92);
    m_zoomAjustado = zoom();
}
void AtritoMotor::reajusta() { if (tela() && m_zoomAjustado > 0 && qAbs(zoom() - m_zoomAjustado) < m_zoomAjustado * .002) ajustaNaTela(); }
void AtritoMotor::setZoom(double z) { if (tela()) tela()->canvasController()->setZoom(KoZoomMode::ZOOM_CONSTANT, z); }

void AtritoMotor::desvira()
{
    if (!tela()) return;
    if (espelhada()) setEspelhada(false);
    if (KisCanvasController *c = dynamic_cast<KisCanvasController *>(tela()->canvasController())) c->resetCanvasRotation();
}

void AtritoMotor::setEspelhada(bool v)
{
    if (tela() && v != espelhada()) {
        if (KisCanvasController *c = dynamic_cast<KisCanvasController *>(tela()->canvasController())) c->mirrorCanvas(v);
    }
}

QString AtritoMotor::medida() const
{
    KisImageSP img = imagem();
    if (!img) return QString();
    const double ppp = img->xRes() * 72.0;
    const QString px = QStringLiteral("%1 × %2 px").arg(img->width()).arg(img->height());
    if (ppp < 100) return px;
    return QStringLiteral("%1 × %2 mm · %3 ppp").arg(qRound(img->width() / ppp * 25.4)).arg(qRound(img->height() / ppp * 25.4)).arg(qRound(ppp));
}

//-------------------------------------------------------------- cor

QColor AtritoMotor::cor() const { return vm() ? vm()->canvasResourceProvider()->fgColor().toQColor() : QColor(17, 17, 17); }
QColor AtritoMotor::cor2() const { return vm() ? vm()->canvasResourceProvider()->bgColor().toQColor() : QColor(Qt::white); }

static KoColor corDoMotor(const QColor &c)
{
    KoColor k(KoColorSpaceRegistry::instance()->rgb8());
    k.fromQColor(c);
    return k;
}

void AtritoMotor::setCor(const QColor &c)
{
    if (!vm() || c == cor()) return;
    vm()->canvasResourceProvider()->setFGColor(corDoMotor(c));
    Q_EMIT mudouCor();
}

void AtritoMotor::trocaCores()
{
    if (!vm()) return;
    const KoColor a = vm()->canvasResourceProvider()->fgColor(), b = vm()->canvasResourceProvider()->bgColor();
    vm()->canvasResourceProvider()->setFGColor(b);
    vm()->canvasResourceProvider()->setBGColor(a);
    Q_EMIT mudouCor();
}

void AtritoMotor::corUsada()
{
    const QString c = cor().name();
    if (m_recentes.value(0) == c) return;
    m_recentes.removeAll(c);
    m_recentes.prepend(c);
    while (m_recentes.size() > 11) m_recentes.removeLast();
    KisConfig(false).writeEntry<QString>("AtritoCoresUsadas", m_recentes.join(QLatin1Char(',')));
    Q_EMIT mudouCor();
}

QStringList AtritoMotor::paletaDeFabrica()
{
    QStringList l;
    for (const QJsonValue &v : AtritoEstado::dados().value(QLatin1String("paleta")).toArray()) l << v.toString();
    return l;
}

QStringList AtritoMotor::paleta() const
{
    QStringList l = paletaDeFabrica();
    const QStringList minhas = KisConfig(true).readEntry<QString>("AtritoCoresGuardadas", QString()).split(QLatin1Char(','));
    for (int i = 0; i < l.size() && i < minhas.size(); i++) if (QColor(minhas[i]).isValid()) l[i] = minhas[i];
    return l;
}

void AtritoMotor::guardaNaPaleta(int i, const QString &cor)
{
    QStringList l = i < 0 ? paletaDeFabrica() : paleta();
    if (i >= l.size()) return;
    if (i >= 0) l[i] = cor;
    KisConfig(false).writeEntry<QString>("AtritoCoresGuardadas", l.join(QLatin1Char(',')));
    Q_EMIT mudouPaleta();
}

//-------------------------------------------------------------- ferramentas

static KisPaintOpPresetSP pincelDoMotor(const QString &arquivo)
{
    KisPaintOpPresetResourceServer *s = KisResourceServerProvider::instance()->paintOpPresetServer();
    KisPaintOpPresetSP p = s->resource(QString(), arquivo, QString());
    if (!p) p = s->resource(QString(), QString(), QString(arquivo).remove(QStringLiteral(".kpp")).replace(QLatin1Char('_'), QLatin1Char(' ')));
    return p;
}

void AtritoMotor::aplicaFerramenta()
{
    AtritoEstado *e = AtritoEstado::instance();
    const QJsonObject tipo = e->dadosDoTipo();
    if (tipo.isEmpty() || !tela()) return;
    m_aplicando = true;
    const QString motor = tipo.value(QLatin1String("motor")).toString();
    if (KoToolManager::instance()->activeToolId() != motor) KoToolManager::instance()->switchToolRequested(motor);
    if (tipo.contains(QLatin1String("pincel"))) aplicaPincel(tipo);
    m_aplicando = false;
}

void AtritoMotor::aplicaPincel(const QJsonObject &tipo)
{
    KisCanvasResourceProvider *r = vm()->canvasResourceProvider();
    const QString arquivo = tipo.value(QLatin1String("pincel")).toString();
    if (m_pincel != arquivo || !r->currentPreset() || r->currentPreset()->filename() != arquivo) {
        if (KisPaintOpPresetSP p = pincelDoMotor(arquivo)) {
            vm()->paintOpBox()->resourceSelected(p);
            m_pincel = arquivo;
        }
    }
    r->setEraserMode(tipo.value(QLatin1String("apaga")).toBool()
                     && !(r->currentPreset() && r->currentPreset()->settings()->paintOpCompositeOp() == COMPOSITE_ERASE));
    // o lápis azul traz a cor dele e devolve a anterior ao sair
    const QString propria = tipo.value(QLatin1String("cor")).toString();
    if (!propria.isEmpty()) {
        if (!m_corAntes.isValid()) m_corAntes = cor();
        setCor(QColor(propria));
    } else if (m_corAntes.isValid()) {
        setCor(m_corAntes);
        m_corAntes = QColor();
    }
    aplicaTamanho();
    aplicaTraco();
}

void AtritoMotor::aplicaTamanho()
{
    AtritoEstado *e = AtritoEstado::instance();
    KisCanvasResourceProvider *r = vm()->canvasResourceProvider();
    if (e->valor(QStringLiteral("tam")).isValid()) r->setSize(e->inteiro(QStringLiteral("tam")));
    if (e->valor(QStringLiteral("op")).isValid()) r->setOpacity(e->inteiro(QStringLiteral("op")) / 100.0);
    // apesar do nome, no Krita "DisablePressure" ligado quer dizer que a pressão vale
    if (e->valor(QStringLiteral("pres")).isValid()) r->setDisablePressure(e->ligado(QStringLiteral("pres")));
    const QVariant mist = e->valor(QStringLiteral("mist"));
    if (mist.isValid() && r->currentPreset()) {
        for (KisUniformPaintOpPropertySP p : r->currentPreset()->uniformProperties()) {
            if (p->id() == QLatin1String("smudge_color_rate")) p->setValue(double(100 - mist.toInt()));
        }
    }
}

void AtritoMotor::aplicaTraco()
{
    KisToolFreehand *pincel = qobject_cast<KisToolFreehand *>(KoToolManager::instance()->toolById(tela(), QStringLiteral("KritaShape/KisToolBrush")));
    if (!pincel) return;
    AtritoEstado *e = AtritoEstado::instance();
    // a simetria repete o traço pelo mesmo ajudante do pincel múltiplo do Krita
    const AtritoSimetria::Eixo eixo = e->grudar() && e->mostraReguas() ? AtritoSimetria::daPagina(documento()) : AtritoSimetria::Eixo();
    if (pincel->mode() != KisToolFreehand::PAINT_MODE) {
        KisToolMultihandHelper *varios = qobject_cast<KisToolMultihandHelper *>(pincel->m_helper);
        if (bool(eixo.lados) != bool(varios)) {
            const KUndo2MagicString nome = kundo2_i18n("Freehand Brush Stroke");
            KisToolFreehandHelper *novo = nullptr;
            if (eixo.lados) novo = varios = new KisToolMultihandHelper(pincel->paintingInformationBuilder(), tela()->resourceManager(), nome);
            else novo = new KisToolFreehandHelper(pincel->paintingInformationBuilder(), tela()->resourceManager(), nome, new KisSmoothingOptions(true));
            pincel->resetHelper(novo);
            connect(novo, SIGNAL(requestExplicitUpdateOutline()), pincel, SLOT(explicitUpdateOutline()));
        }
        if (eixo.lados) varios->setupTransformations(AtritoSimetria::repeticoes(eixo));
    }
    const int est = e->valor(QStringLiteral("est")).isValid() ? e->inteiro(QStringLiteral("est")) : 0;
    KisSmoothingOptionsSP s = pincel->smoothingOptions();
    if (est <= 0) {
        s->setSmoothingType(KisSmoothingOptions::NO_SMOOTHING);
    } else if (est <= 8) {
        // suave: arredonda sem atrasar a ponta
        s->setSmoothingType(KisSmoothingOptions::WEIGHTED_SMOOTHING);
        s->setSmoothnessDistanceMin(est * 6.0);
        s->setSmoothnessDistanceMax(est * 14.0);
        s->setTailAggressiveness(.15);
        s->setSmoothPressure(false);
    } else {
        // firme: a ponta segue a mão com atraso, como o estabilizador do Clip Studio
        s->setSmoothingType(KisSmoothingOptions::STABILIZER);
        s->setSmoothnessDistanceMin((est - 6) * 9.0);
        s->setSmoothnessDistanceMax((est - 6) * 9.0);
        s->setFinishStabilizedCurve(true);
        s->setStabilizeSensors(true);
        s->setUseDelayDistance(false);
    }
    pincel->setAssistant(e->grudar() && e->mostraReguas());
    pincel->setOnlyOneAssistantSnap(true);
}

void AtritoMotor::aplicaValor(const QString &k)
{
    if (m_aplicando || !tela() || !AtritoEstado::instance()->dadosDoTipo().contains(QLatin1String("pincel"))) return;
    m_aplicando = true;
    if (k == QLatin1String("est")) aplicaTraco();
    else aplicaTamanho();
    m_aplicando = false;
}

void AtritoMotor::aplicaReguas()
{
    if (!tela()) return;
    AtritoEstado *e = AtritoEstado::instance();
    if (KisPaintingAssistantsDecorationSP d = tela()->paintingAssistantsDecoration()) {
        d->setVisible(e->mostraReguas());
        d->setAssistantVisible(e->mostraReguas());
        d->setOutlineVisible(false);
        d->setGlobalAssistantsColor(QColor(122, 61, 240, 190));
    }
    aplicaTraco();
    tela()->updateCanvas();
}

QImage AtritoMotor::amostra(const QString &ferr, const QString &tipoId)
{
    const QString chave = ferr + QLatin1Char('/') + tipoId;
    if (m_amostras.contains(chave)) return m_amostras.value(chave);
    const QJsonObject tipo = AtritoEstado::dadosDoTipo(ferr, tipoId);
    KisPaintOpPresetSP p = pincelDoMotor(tipo.value(QLatin1String("pincel")).toString());
    if (!p || !vm()) return QImage();

    const int W = 420, H = 40;
    const KoColorSpace *cs = KoColorSpaceRegistry::instance()->rgb8();
    KisImageSP img = new KisImage(nullptr, W, H, cs, QStringLiteral("amostra"));
    KisPaintLayerSP camada = new KisPaintLayer(img, QStringLiteral("amostra"), OPACITY_OPAQUE_U8, cs);
    img->addNode(camada);
    QColor tinta = tipo.contains(QLatin1String("cor")) ? QColor(tipo.value(QLatin1String("cor")).toString()) : QColor(17, 17, 17);
    KisPaintOpPresetSP copia = p->clone().dynamicCast<KisPaintOpPreset>();
    KisPaintOpSettingsSP s = copia->settings();
    const bool apaga = tipo.value(QLatin1String("apaga")).toBool() || s->paintOpCompositeOp() == COMPOSITE_ERASE;
    const bool borra = ferr == QLatin1String("misturar");
    if (apaga) camada->paintDevice()->fill(QRect(10, 6, 400, 28), corDoMotor(QColor(17, 17, 17)));
    if (borra) for (int x : {40, 130, 220, 310}) camada->paintDevice()->fill(QRect(x, 4, 46, 32), corDoMotor(QColor(17, 17, 17)));
    const double tam = AtritoEstado::instance()->valor(ferr, tipoId, QStringLiteral("tam")).toDouble();
    s->setPaintOpSize(qBound(3.0, tam * .8, 24.0));

    KisResourcesSnapshotSP res = new KisResourcesSnapshot(img, camada, vm()->canvasResourceProvider()->resourceManager(), nullptr, {}, copia);
    res->setMirroring(false, false);
    res->setOpacity(ferr == QLatin1String("caneta") ? AtritoEstado::instance()->valor(ferr, tipoId, QStringLiteral("op")).toInt() / 100.0 : 1.0);
    res->setFGColorOverride(corDoMotor(tinta));
    res->setCompositeOpId(apaga ? COMPOSITE_ERASE : COMPOSITE_OVER);
    KisStrokeId id = img->startStroke(new FreehandStrokeStrategy(res, new KisFreehandStrokeInfo(), kundo2_noi18n("amostra")));
    KisPaintInformation antes;
    const int N = 48;
    for (int i = 0; i < N; i++) {
        const double u = i / double(N - 1);
        KisPaintInformation pi(QPointF(16 + u * 388, 20 + std::sin(u * 6.2 + .3) * 7), .3 + .65 * std::sin(u * M_PI));
        pi.setCurrentTime(i * 8);
        if (i) img->addJob(id, new FreehandStrokeStrategy::Data(0, antes, pi));
        antes = pi;
    }
    img->addJob(id, new KisAsynchronousStrokeUpdateHelper::UpdateData(true));
    img->endStroke(id);
    img->waitForDone();
    const QImage pronta = camada->paintDevice()->convertToQImage(nullptr, 0, 0, W, H, KoColorConversionTransformation::internalRenderingIntent(), KoColorConversionTransformation::internalConversionFlags());
    m_amostras.insert(chave, pronta);
    return pronta;
}

//-------------------------------------------------------------- arquivo novo

KisNodeSP AtritoMotor::camadasDaAba(KisDocument *doc, KisImageSP img, const QString &aba)
{
    const KoColorSpace *cs = img->colorSpace();
    KisNodeSP raiz = img->root();
    // a primeira camada que o motor cria é o papel
    KisNodeSP papel = raiz->firstChild();
    if (papel) {
        papel->setName(QStringLiteral("Papel"));
        papel->setUserLocked(true);
    }
    KisNodeSP ativa, ultima = papel;
    while (ultima && ultima->nextSibling()) {
        KisNodeSP extra = ultima->nextSibling();
        img->removeNode(extra);
    }
    auto pintura = [&](const QString &nome, const QString &mistura = COMPOSITE_OVER) {
        KisPaintLayerSP c = new KisPaintLayer(img, nome, OPACITY_OPAQUE_U8, cs);
        c->setCompositeOpId(mistura);
        img->addNode(c, raiz, ultima);
        ultima = c;
        return KisNodeSP(c);
    };
    auto vetor = [&](const QString &nome) {
        KisShapeLayerSP c = new KisShapeLayer(doc->shapeController(), img, nome, OPACITY_OPAQUE_U8);
        img->addNode(c, raiz, ultima);
        ultima = c;
    };
    if (aba == QLatin1String("quadrinhos")) {
        pintura(QStringLiteral("Retículas"), COMPOSITE_MULT);
        ativa = pintura(QStringLiteral("Arte-final"));
        pintura(QStringLiteral("Esboço"))->setColorLabelIndex(1);
        vetor(QStringLiteral("Quadros"));
        vetor(QStringLiteral("Balões e texto"));
    } else if (aba == QLatin1String("pintura")) {
        pintura(QStringLiteral("Esboço"))->setColorLabelIndex(1);
        ativa = pintura(QStringLiteral("Tinta"));
    } else {
        pintura(QStringLiteral("Cor"));
        pintura(QStringLiteral("Sombra"), COMPOSITE_MULT);
        ativa = pintura(QStringLiteral("Traço"));
    }
    doc->setPreActivatedNode(ativa);
    img->initialRefreshGraph();
    return ativa;
}

bool AtritoMotor::novoArquivo(const QString &aba, const QJsonObject &t, const QString &nome)
{
    const bool mm = t.value(QLatin1String("un")).toString() == QLatin1String("mm");
    const double ppp = mm ? t.value(QLatin1String("ppp")).toDouble(300) : 72;
    auto px = [&](const char *k) { const double v = t.value(QLatin1String(k)).toDouble(); return qRound(mm ? v / 25.4 * ppp : v); };
    static const QHash<QString, QString> nomes = {{QStringLiteral("ilustracao"), QStringLiteral("Ilustração sem nome")},
        {QStringLiteral("quadrinhos"), QStringLiteral("Quadrinho sem nome")}, {QStringLiteral("pintura"), QStringLiteral("Pintura sem nome")}};
    const KoColorSpace *cs = KoColorSpaceRegistry::instance()->rgb8();
    KisDocument *doc = KisPart::instance()->createDocument();
    KisConfig cfg(true);
    if (!doc->newImage(nome.isEmpty() ? nomes.value(aba) : nome, px("w"), px("h"), cs, KoColor(QColor(Qt::white), cs),
                       KisConfig::RASTER_LAYER, 1, QString(), ppp / 72.0)) {
        delete doc;
        return false;
    }
    KisNodeSP ativa = camadasDaAba(doc, doc->image(), aba);
    doc->setModified(false);
    KisPart::instance()->addDocument(doc);
    m_janela->addViewAndNotifyLoadingCompleted(doc);
    comeca(ativa);
    return true;
}

void AtritoMotor::comeca(KisNodeSP ativa)
{
    QTimer::singleShot(0, this, [this, ativa] { if (vm()) vm()->nodeManager()->slotNonUiActivatedNode(ativa); });
    // o tamanho da página só se acerta depois que a janela termina de se arrumar
    QTimer::singleShot(150, this, &AtritoMotor::ajustaNaTela);
}

/// O nome da página seguinte: "capitulo 1 p03" vira "capitulo 1 p04", pulando os que já existem
static QString nomeSeguinte(KisDocument *modelo)
{
    const bool salvo = !modelo->path().isEmpty();
    QString base = salvo ? QFileInfo(modelo->path()).completeBaseName() : modelo->image()->objectName();
    int fim = base.size();
    while (fim > 0 && base[fim - 1].isDigit()) fim--;
    const QString numero = base.mid(fim);
    if (numero.isEmpty()) base += QLatin1Char(' ');
    else base.truncate(fim);
    QStringList usados;
    for (QPointer<KisDocument> d : KisPart::instance()->documents()) {
        if (d) usados << (d->path().isEmpty() ? (d->image() ? d->image()->objectName() : QString()) : QFileInfo(d->path()).completeBaseName());
    }
    const QDir pasta = QFileInfo(modelo->path()).absoluteDir();
    for (int n = numero.isEmpty() ? 2 : numero.toInt() + 1;; n++) {
        const QString nome = base + QStringLiteral("%1").arg(n, numero.size(), 10, QLatin1Char('0'));
        if (!usados.contains(nome) && !(salvo && pasta.exists(nome + QStringLiteral(".kra")))) return nome;
    }
}

void AtritoMotor::igualA(KisDocument *modelo, bool copia)
{
    if (!modelo) return;
    const QString nome = nomeSeguinte(modelo);
    if (copia) {
        const KisNodeSP atual = vm()->nodeManager()->activeNode();
        KisDocument *doc = modelo->clone(false);
        if (!doc) return;
        doc->setPath(QString());
        doc->image()->setObjectName(nome);
        doc->documentInfo()->setAboutInfo(QStringLiteral("title"), nome);
        KisPart::instance()->addDocument(doc);
        m_janela->addViewAndNotifyLoadingCompleted(doc);
        KisNodeSP ativa = atual ? KisLayerUtils::recursiveFindNode(doc->image()->root(), [atual](KisNodeSP n) { return n->uuid() == atual->uuid(); }) : KisNodeSP();
        if (!ativa && atual) ativa = KisLayerUtils::recursiveFindNode(doc->image()->root(), [atual](KisNodeSP n) { return n->name() == atual->name(); });
        comeca(ativa ? ativa : doc->image()->root()->lastChild());
        doc->setModified(true);   // a cópia ainda não está salva em lugar nenhum
    } else {
        KisImageSP img = modelo->image();
        QJsonObject t;
        const double ppp = img->xRes() * 72.0;
        const bool mm = ppp > 100;
        t.insert(QStringLiteral("un"), mm ? QStringLiteral("mm") : QStringLiteral("px"));
        t.insert(QStringLiteral("ppp"), ppp);
        t.insert(QStringLiteral("w"), mm ? img->width() / ppp * 25.4 : img->width());
        t.insert(QStringLiteral("h"), mm ? img->height() / ppp * 25.4 : img->height());
        novoArquivo(QStringLiteral("quadrinhos"), t, nome);
    }
}

QStringList AtritoMotor::arquivosRecentes() const
{
    QStringList l;
    const QStandardItemModel &m = KisRecentDocumentsModelWrapper::instance()->model();
    for (int i = 0; i < m.rowCount(); i++) {
        const QUrl u = QUrl::fromUserInput(m.item(i)->toolTip().section(QLatin1Char('\n'), 0, 0));
        if (u.isLocalFile() && QFileInfo::exists(u.toLocalFile())) l << u.toLocalFile();
    }
    return l;
}

void AtritoMotor::abre(const QString &arquivo) { if (m_janela) m_janela->openDocument(arquivo, KisMainWindow::None); }

void AtritoMotor::mostra(KisDocument *doc)
{
    for (QPointer<KisView> v : KisPart::instance()->views()) {
        if (v && v->document() == doc && v->mainWindow() == m_janela) {
            QMetaObject::invokeMethod(m_janela, "setActiveSubWindow", Q_ARG(QWidget *, v->parentWidget()));
            return;
        }
    }
}

//-------------------------------------------------------------- réguas da página

QStringList AtritoMotor::reguasDaPagina() const
{
    static const QHash<QString, QString> nomes = {{QStringLiteral("ruler"), QStringLiteral("Reta")}, {QStringLiteral("infinite ruler"), QStringLiteral("Reta sem fim")},
        {QStringLiteral("spline"), QStringLiteral("Curva")}, {QStringLiteral("ellipse"), QStringLiteral("Elipse")}, {QStringLiteral("parallel ruler"), QStringLiteral("Paralelas")},
        {QStringLiteral("vanishing point"), QStringLiteral("Ponto de fuga")}, {QStringLiteral("concentric ellipse"), QStringLiteral("Círculos concêntricos")},
        {QStringLiteral("two point"), QStringLiteral("Perspectiva de 2 pontos")}, {QStringLiteral("perspective"), QStringLiteral("Perspectiva")}};
    QStringList l;
    if (!tela()) return l;
    for (KisPaintingAssistantSP a : tela()->paintingAssistantsDecoration()->assistants()) l << nomes.value(a->id(), a->name());
    if (const int lados = AtritoSimetria::daPagina(documento()).lados) l << QStringLiteral("Simetria de %1 lados").arg(lados);
    const KisGuidesConfig g = documento()->guidesConfig();
    if (const int n = g.horizontalGuideLines().size() + g.verticalGuideLines().size()) l << (n == 1 ? QStringLiteral("Linha-guia") : QStringLiteral("%1 linhas-guia").arg(n));
    return l;
}

void AtritoMotor::apagaRegua(int i)
{
    if (!tela()) return;
    KisPaintingAssistantsDecorationSP d = tela()->paintingAssistantsDecoration();
    const QList<KisPaintingAssistantSP> l = d->assistants();
    if (i >= l.size()) {   // depois das réguas vêm a simetria e as guias, como na lista
        if (i == l.size() && AtritoSimetria::daPagina(documento()).lados) semSimetria();
        else semGuias();
        return;
    }
    if (i < 0) return;
    d->removeAssistant(l[i]);
    documento()->setModified(true);
    tela()->updateCanvas();
}

void AtritoMotor::terminaTransformar(bool aplica)
{
    if (KisImageSP img = imagem()) {
        if (aplica) img->requestStrokeEnd();
        else img->requestStrokeCancellation();
    }
    AtritoEstado::instance()->escolhe(QStringLiteral("objeto"), QStringLiteral("camada"));
}

void AtritoMotor::poeSimetria(const QPointF &a, const QPointF &b, int lados)
{
    AtritoSimetria::Eixo e;
    e.a = a;
    e.b = b;
    e.lados = lados;
    AtritoSimetria::poe(documento(), e);
    AtritoSimetria::mostraNa(vista());
    aplicaTraco();
    if (tela()) tela()->updateCanvas();
}

void AtritoMotor::mudaLados(int lados)
{
    const AtritoSimetria::Eixo e = AtritoSimetria::daPagina(documento());
    if (e.lados && lados) poeSimetria(e.a, e.b, lados);
}

void AtritoMotor::semGuias()
{
    if (!documento()) return;
    KisGuidesConfig g = documento()->guidesConfig();
    g.setHorizontalGuideLines({});
    g.setVerticalGuideLines({});
    documento()->setGuidesConfig(g);
    if (tela()) tela()->updateCanvas();
}

void AtritoMotor::semSimetria()
{
    if (AtritoSimetria::daPagina(documento()).lados) poeSimetria(QPointF(), QPointF(), 0);
    vm()->canvasResourceProvider()->setMirrorHorizontal(false);
    vm()->canvasResourceProvider()->setMirrorVertical(false);
}
