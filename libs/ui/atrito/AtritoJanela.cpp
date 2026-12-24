/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoJanela.h"
#include "AtritoEstado.h"
#include "AtritoFiltros.h"
#include "AtritoMotor.h"
#include "AtritoPagina.h"
#include "AtritoPaineis.h"
#include "AtritoPecas.h"

#include <AtritoLook.h>
#include <KisDocument.h>
#include <KisMainWindow.h>
#include <KisPart.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <dialogs/AtritoNewDocumentDialog.h>
#include <dialogs/KisDlgCreateNewDocument.h>
#include <kis_selection_manager.h>
#include <KisImportExportManager.h>
#include <KisImportExportFilter.h>
#include <KisMimeDatabase.h>
#include <KoFileDialog.h>
#include <QStandardPaths>
#include <input/kis_input_profile_manager.h>
#include <QEventLoop>
#include <QMessageBox>
#include <QScopedValueRollback>
#include <QDir>
#include <kis_selection.h>
#include <kactioncollection.h>
#include <kis_canvas2.h>
#include <kis_config.h>
#include <kis_group_layer.h>
#include <kis_guides_config.h>
#include <kis_guides_manager.h>
#include <kis_image.h>
#include <kis_layer.h>
#include <kis_layer_properties_icons.h>
#include <kis_node_manager.h>
#include <kis_painting_assistants_decoration.h>
#include <kis_processing_applicator.h>
#include <kis_psd_layer_style.h>
#include <KisGlobalResourcesInterface.h>
#include <commands/kis_image_layer_add_command.h>
#include <commands/kis_image_layer_move_command.h>
#include <commands_new/kis_set_layer_style_command.h>
#include <kundo2magicstring.h>
#include <thememanager.h>

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMdiArea>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QStackedLayout>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabBar>
#include <QFileInfo>
#include <QGridLayout>
#include <QTimer>
#include <QToolBar>
#include <QtMath>

using namespace Atrito;

static QPointer<AtritoJanela> s_janela;
AtritoJanela *AtritoJanela::instancia() { return s_janela; }

static AtritoEstado *estado() { return AtritoEstado::instance(); }
static QString T(const char *s) { return QString::fromUtf8(s); }

/// Esvazia um widget para montar de novo
static void esvazia(QWidget *w)
{
    delete w->layout();
    for (QWidget *f : w->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
        f->hide();
        f->deleteLater();
        f->setParent(nullptr);
    }
}

AtritoJanela::AtritoJanela(KisMainWindow *janela, QWidget *palco)
    : QWidget(janela), m_mw(janela), m_motor(new AtritoMotor(janela))
{
    s_janela = this;
    setObjectName(QStringLiteral("AtritoJanela"));
    criaComandos();
    criaCorpo(palco);
    criaAtalhos();
    // a página não tem barras de rolagem: quem anda por ela é o Espaço e a roda do mouse
    KisConfig(false).setHideScrollbars(true);
    // quem já usava uma versão antiga passa uma vez para os gestos novos
    if (KisConfig(true).readEntry<int>(QStringLiteral("AtritoAjustes"), 0) < 5) {
        KisConfig cfg(false);
        cfg.setCurrentInputProfile(cfg.currentInputProfile(true));
        cfg.setSelectionActionBar(false);
        cfg.writeEntry<int>(QStringLiteral("AtritoAjustes"), 5);
        KisInputProfileManager *perfis = KisInputProfileManager::instance();
        if (KisInputProfile *p = perfis->profile(cfg.currentInputProfile(true))) perfis->setCurrentProfile(p);
    }

    m_aviso = new QLabel(this);
    m_aviso->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_aviso->setFont(texto(15));
    m_aviso->setStyleSheet(QStringLiteral("background:#111;color:#fff;border:0;padding:10px 17px 10px 14px"));
    m_aviso->hide();
    m_tAviso = new QTimer(this);
    m_tAviso->setSingleShot(true);
    connect(m_tAviso, &QTimer::timeout, m_aviso, &QWidget::hide);

    connect(estado(), &AtritoEstado::mudouAba, this, [this](const QString &) { refazComandos(); refazDireita(); posicionaSoltos(); QTimer::singleShot(60, m_motor, &AtritoMotor::ajustaNaTela); });
    connect(estado(), &AtritoEstado::mudouFerramenta, this, [this] { refazCaixa(); refazAjustes(); posicionaSoltos(); });
    connect(estado(), &AtritoEstado::mudouValor, this, &AtritoJanela::atualizaValor);
    connect(estado(), &AtritoEstado::mudouEscolhido, this, &AtritoJanela::refazAjustes);
    connect(estado(), &AtritoEstado::mudouReguas, this, [this] { refazComandos(); if (estado()->ferr() == QLatin1String("regua")) refazAjustes(); });
    connect(m_motor, &AtritoMotor::mudouDocumento, this, &AtritoJanela::mudouDocumento);
    connect(m_motor, &AtritoMotor::mudouVistaDaPagina, this, &AtritoJanela::mudouVistaDaPagina);
    connect(m_motor->vm()->selectionManager(), &KisSelectionManager::currentSelectionChanged, this, [this] { QTimer::singleShot(0, this, &AtritoJanela::posicionaSoltos); });
    connect(janela, &KisMainWindow::themeChanged, this, [this] {
        update();
        for (QWidget *w : findChildren<QWidget *>()) w->update();
        refazAjustes();
    });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [] { estado()->guarda(); });
    refazCaixa();
    refazAjustes();
    refazComandos();
    refazDireita();
    abreInicio();
}

void AtritoJanela::paintEvent(QPaintEvent *) { QPainter(this).fillRect(rect(), cores().corpo); }

void AtritoJanela::escondeKrita()
{
    if (!m_mw) return;
    m_mw->menuBar()->hide();
    if (m_mw->statusBar()) m_mw->statusBar()->hide();
    for (QToolBar *t : m_mw->findChildren<QToolBar *>()) t->hide();
    for (QDockWidget *d : m_mw->dockWidgets()) if (!d->isFloating()) d->hide();
}

void AtritoJanela::semAbas(QMdiArea *area)
{
    // a barra de abas do Krita fica com altura zero; quem troca de arquivo é o nosso título e a tira de páginas
    if (QTabBar *b = area->findChild<QTabBar *>(QString(), Qt::FindDirectChildrenOnly)) {
        b->setStyleSheet(QStringLiteral("QTabBar,QTabBar::tab{height:0px;max-height:0px;min-height:0px;padding:0;margin:0;border:0}"));
        b->setMaximumHeight(0);
        b->hide();
    }
    // sem a barra sobra a altura dela embaixo da página, até a área se medir de novo
    QTimer::singleShot(0, area, [area] {
        const QSize s = area->size();
        area->resize(s - QSize(0, 1));
        area->resize(s);
    });
}

//-------------------------------------------------------------- comandos

static void prende(AtritoMotor *m)
{
    // Prender: o desenho só aparece onde a camada de baixo tem tinta. No motor isso é um grupo com as duas,
    // com a de cima herdando a transparência
    KisImageSP img = m->imagem();
    KisNodeSP n = m->vm()->nodeManager()->activeNode();
    if (!img || !n) return;
    const bool preso = KisLayerPropertiesIcons::nodeProperty(n, KisLayerPropertiesIcons::inheritAlpha, false).toBool();
    AtritoJanela *j = AtritoJanela::instancia();
    if (preso) return KisLayerPropertiesIcons::setNodePropertyAutoUndo(n, KisLayerPropertiesIcons::inheritAlpha, false, img);
    KisNodeSP base = n->prevSibling();
    if (!base || !n->inherits("KisLayer") || base->isFakeNode()) return j->avisa(T("Não há camada embaixo desta"));
    const QString corte = T("Corte · ");
    KisNodeSP pai = n->parent();
    if (!pai->name().startsWith(corte)) {
        KisProcessingApplicator app(img, KisNodeSP(), KisProcessingApplicator::NONE, KisImageSignalVector(), kundo2_noi18n(T("Prender camada")));
        const bool jaTem = base->inherits("KisGroupLayer") && base->name().startsWith(corte);
        KisNodeSP grupo = base;
        if (!jaTem) {
            grupo = new KisGroupLayer(img, corte + base->name(), OPACITY_OPAQUE_U8);
            app.applyCommand(new KisImageLayerAddCommand(img, grupo, pai, n, false, false), KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
            app.applyCommand(new KisImageLayerMoveCommand(img, base, grupo, KisNodeSP(), false), KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
        }
        app.applyCommand(new KisImageLayerMoveCommand(img, n, grupo, jaTem ? grupo->lastChild() : base, true), KisStrokeJobData::SEQUENTIAL, KisStrokeJobData::EXCLUSIVE);
        app.end();
        img->waitForDone();
    }
    KisLayerPropertiesIcons::setNodePropertyAutoUndo(n, KisLayerPropertiesIcons::inheritAlpha, true, img);
    m->vm()->nodeManager()->slotNonUiActivatedNode(n);
}

static void estilo(AtritoMotor *m, const QString &qual, bool liga, int borda)
{
    KisLayerSP c = qobject_cast<KisLayer *>(m->vm()->nodeManager()->activeNode().data());
    if (!c) return;
    KisPSDLayerStyleSP antes = c->layerStyle();
    KisPSDLayerStyleSP novo = antes ? antes->clone().dynamicCast<KisPSDLayerStyle>() : toQShared(new KisPSDLayerStyle(QString(), KisGlobalResourcesInterface::instance()));
    novo->setEnabled(true);
    const KoColor atual(m->cor(), KoColorSpaceRegistry::instance()->rgb8());
    if (qual == QLatin1String("borda")) {
        novo->stroke()->setEffectEnabled(liga);
        novo->stroke()->setSize(borda);
        novo->stroke()->setPosition(psd_stroke_outside);
        novo->stroke()->setFillType(psd_fill_solid_color);
        novo->stroke()->setBlendMode(COMPOSITE_OVER);
        novo->stroke()->setOpacity(100);
        novo->stroke()->setColor(KoColor(Qt::white, atual.colorSpace()));
        if (m->cor().lightness() > 200) novo->stroke()->setColor(KoColor(QColor(17, 17, 17), atual.colorSpace()));
    } else {
        novo->colorOverlay()->setEffectEnabled(liga);
        novo->colorOverlay()->setBlendMode(COMPOSITE_OVER);
        novo->colorOverlay()->setOpacity(100);
        novo->colorOverlay()->setColor(atual);
    }
    KUndo2Command *cmd = new KisSetLayerStyleCommand(c, antes, novo);
    KisProcessingApplicator::runSingleCommandStroke(m->imagem(), cmd);
}

/// Exportar é escolher o nome e pronto. Sai de uma cópia, sem os rascunhos e sem a janela de opções do Krita
static void exporta(AtritoMotor *m)
{
    AtritoJanela *j = AtritoJanela::instancia();
    KisDocument *doc = m->documento();
    QString nome = j->nomeDoArquivo(doc);
    if (nome.endsWith(QLatin1String(" *"))) nome.chop(2);
    const QString chave = QStringLiteral("AtritoPastaDeExportar");
    QString pasta = KisConfig(true).readEntry<QString>(chave, QString());
    if (pasta.isEmpty() || !QDir(pasta).exists()) pasta = doc->path().isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : QFileInfo(doc->path()).absolutePath();

    KoFileDialog d(j->window(), KoFileDialog::SaveFile, QStringLiteral("AtritoExportar"));
    d.setCaption(T("Exportar esta página"));
    d.setDefaultDir(pasta + QLatin1Char('/') + nome + QStringLiteral(".png"), true);
    d.setMimeTypeFilters({QStringLiteral("image/png"), QStringLiteral("image/jpeg"), QStringLiteral("image/tiff"), QStringLiteral("image/vnd.adobe.photoshop")}, QStringLiteral("image/png"));
    QString onde = d.filename();
    if (onde.isEmpty()) return;
    if (QFileInfo(onde).suffix().isEmpty()) onde += QStringLiteral(".png");
    KisConfig(false).writeEntry<QString>(chave, QFileInfo(onde).absolutePath());
    const QString tipo = KisMimeDatabase::mimeTypeForFile(onde, false);

    QApplication::setOverrideCursor(Qt::WaitCursor);
    m->imagem()->waitForDone();
    QScopedPointer<KisDocument> copia(doc->clone());
    std::function<void(KisNodeSP)> semRascunho = [&](KisNodeSP p) {
        for (KisNodeSP n = p->firstChild(); n; n = n->nextSibling()) {
            if (n->colorLabelIndex() == 1) { n->setVisible(false); n->setDirty(); }
            semRascunho(n);
        }
    };
    semRascunho(copia->image()->root());
    copia->image()->initialRefreshGraph();
    copia->setFileBatchMode(true);
    KisPropertiesConfigurationSP opcoes;
    if (tipo == QLatin1String("image/jpeg") || tipo == QLatin1String("image/tiff")) {
        QScopedPointer<KisImportExportFilter> f(KisImportExportManager::filterForMimeType(tipo, KisImportExportManager::Export));
        if (f) opcoes = f->defaultConfiguration(KisDocument::nativeFormatMimeType(), tipo.toLatin1());
        if (opcoes && tipo == QLatin1String("image/jpeg")) {
            opcoes->setProperty("quality", 95);
        } else if (opcoes) {   // o TIFF que a gráfica espera: uma camada só, sem transparência, compressão LZW
            opcoes->setProperty("flatten", true);
            opcoes->setProperty("alpha", false);
            opcoes->setProperty("compressiontype", 3);
            opcoes->setProperty("predictor", 0);
            opcoes->setProperty("saveAsPhotoshop", false);
            opcoes->setProperty("saveProfile", true);
        }
    }
    const bool deu = copia->exportDocumentSync(onde, tipo.toLatin1(), opcoes);
    QApplication::restoreOverrideCursor();
    j->avisa(deu ? T("Exportado: ") + QFileInfo(onde).fileName() : T("Não deu para exportar neste formato ou nesta pasta"));
}

void AtritoJanela::criaComandos()
{
    auto krita = [this](const char *id, const char *nome, const char *tecla, const char *icone, const char *acao, const char *busca = "") {
        AtritoComando c;
        c.id = QLatin1String(id);
        c.nome = T(nome);
        c.tecla = QLatin1String(tecla);
        c.icone = QLatin1String(icone);
        c.busca = T(busca);
        c.motor = QLatin1String(acao);
        const QString a = c.motor;
        c.faz = [this, a] { if (!m_motor->aciona(a)) avisa(m_motor->documento() ? T("Isso não funciona nesta camada ou sem uma seleção") : T("Abra ou crie um desenho antes")); };
        m_cmd.insert(c.id, c);
    };
    auto nosso = [this](const char *id, const char *nome, const char *tecla, const char *icone, std::function<void()> f, std::function<bool()> ligado = {}, const char *busca = "", bool precisaDoc = true) {
        AtritoComando c;
        c.id = QLatin1String(id);
        c.nome = T(nome);
        c.tecla = QLatin1String(tecla);
        c.icone = QLatin1String(icone);
        c.busca = T(busca);
        c.ligado = ligado;
        c.faz = precisaDoc ? std::function<void()>([this, f] { if (m_motor->documento()) f(); else abreInicio(); }) : f;
        m_cmd.insert(c.id, c);
    };
    auto nm = [this] { return m_motor->vm()->nodeManager(); };
    auto tem = [this, nm](const KoID &k) { KisNodeSP n = m_motor->documento() ? nm()->activeNode() : KisNodeSP(); return n && KisLayerPropertiesIcons::nodeProperty(n, k, false).toBool(); };

    // arquivo
    nosso("novo", "Novo…", "Ctrl+N", "novo", [this] { abreInicio(); }, {}, "criar documento página tamanho", false);
    nosso("novolivre", "Novo com outro tamanho…", "", "", [this] {
        AtritoNewDocumentDialog d(m_mw);
        const bool criou = d.exec() == QDialog::Accepted;
        if (d.wantsAdvanced()) {   // perfis de cor e o resto que só a tela do Krita tem
            KisDlgCreateNewDocument avancado(m_mw);
            avancado.exec();
            return;
        }
        if (!criou) return;
        fechaInicio();
        estado()->setAba(d.aba());
    }, {}, "medida livre resolução sangria dpi", false);
    krita("abrir", "Abrir…", "Ctrl+O", "abrir", "file_open");
    nosso("inicio", "Tela inicial", "", "inicio", [this] { abreInicio(); }, {}, "", false);
    krita("salvar", "Salvar", "Ctrl+S", "salvar", "file_save");
    krita("salvarcomo", "Salvar como…", "Ctrl+Shift+S", "", "file_save_as");
    nosso("png", "Exportar esta página…", "Ctrl+E", "exportar", [this] {
        exporta(m_motor);
    }, {}, "salvar imagem baixar png jpg tiff psd");
    krita("fechar", "Fechar este arquivo", "Ctrl+W", "fechar", "file_close");
    krita("sair", "Sair", "Ctrl+Q", "", "file_quit");
    // editar
    krita("desfazer", "Desfazer", "Ctrl+Z", "desfazer", "edit_undo", "undo");
    krita("refazer", "Refazer", "Ctrl+Y", "refazer", "edit_redo", "redo");
    krita("recortar", "Recortar", "Ctrl+X", "", "edit_cut");
    krita("copiar", "Copiar", "Ctrl+C", "", "edit_copy");
    krita("colar", "Colar", "Ctrl+V", "", "edit_paste");
    nosso("apagar", "Apagar o conteúdo", "Del", "lixeira", [this] {
        if (estado()->aoApagar && estado()->aoApagar()) return;
        m_motor->aciona(QStringLiteral("clear"));
    }, {}, "limpar deletar");
    krita("encher", "Encher com a cor atual", "Alt+Del", "balde", "fill_selection_foreground_color");
    nosso("transformar", "Aumentar e girar", "Ctrl+T", "", [] { estado()->escolhe(QStringLiteral("objeto"), QStringLiteral("transf")); }, {}, "transformar escala redimensionar");
    krita("virarh", "Virar o desenho de lado", "", "", "mirrorNodeX", "espelhar horizontal flip");
    krita("virarv", "Virar o desenho de cabeça para baixo", "", "", "mirrorNodeY", "flip vertical");
    // página
    nosso("pnova", "Nova página", "", "mais", [this] { m_motor->igualA(m_motor->documento(), false); }, {}, "adicionar página");
    nosso("pdup", "Duplicar página", "", "duplicar", [this] { m_motor->igualA(m_motor->documento(), true); });
    krita("papaga", "Fechar página", "", "", "file_close");
    nosso("modelos", "Modelos de página…", "", "requadro", [] { estado()->escolhe(QStringLiteral("requadro"), QStringLiteral("modelos")); }, {}, "layout requadro template");
    nosso("roteiro", "Falas da história…", "", "roteiro", [this] { abreFalas(); }, {}, "editor de história story editor texto roteiro");
    krita("tamanho", "Mudar o tamanho da imagem…", "Ctrl+Alt+I", "", "imagesize", "redimensionar resolução");
    krita("tela", "Mudar o tamanho da folha…", "Ctrl+Alt+C", "", "canvassize", "canvas margem");
    krita("girarpg", "Girar a imagem 90°", "", "", "rotateImageCW90");
    // camada
    krita("cnova", "Nova camada", "Ctrl+Shift+N", "novo", "add_new_paint_layer");
    krita("cvetor", "Nova camada vetorial", "", "", "add_new_shape_layer", "vector");
    krita("pasta", "Nova pasta", "", "", "add_new_group_layer", "grupo");
    krita("correcao", "Camada de correção…", "", "", "add_new_adjustment_layer", "filtro ajuste adjustment");
    nosso("crenome", "Mudar o nome da camada", "F2", "", [this] { if (AtritoListaDeCamadas *l = m_direita->findChild<AtritoListaDeCamadas *>()) l->renomeiaAtiva(); }, {}, "renomear");
    krita("cdup", "Duplicar camada", "Ctrl+J", "duplicar", "duplicatelayer");
    krita("capaga", "Apagar camada", "", "lixeira", "remove_layer");
    krita("cmescla", "Juntar com a de baixo", "Ctrl+M", "mesclar", "merge_layer", "mesclar merge achatar");
    nosso("crec", "Prender na camada de baixo", "Ctrl+Alt+G", "recortar", [this] { prende(m_motor); }, [tem] { return tem(KisLayerPropertiesIcons::inheritAlpha); }, "recortar clipping mask clip máscara de corte");
    nosso("calfa", "Pintar só onde já tem tinta", "/", "alfa", [nm] { nm()->toggleAlphaLock(); }, [tem] { return tem(KisLayerPropertiesIcons::alphaLocked); }, "travar transparência alpha lock pixels transparentes");
    nosso("ctrava", "Travar camada", "", "cadeado", [nm] { nm()->toggleLock(); }, [tem] { return tem(KisLayerPropertiesIcons::locked); });
    nosso("crasc", "É rascunho (não sai na exportação)", "", "lapis", [this, nm] {
        if (KisNodeSP n = nm()->activeNode()) { n->setColorLabelIndex(n->colorLabelIndex() == 1 ? 0 : 1); m_motor->documento()->setModified(true); Q_EMIT m_motor->mudouCamada(); }
    }, [this, nm] { KisNodeSP n = m_motor->documento() ? nm()->activeNode() : KisNodeSP(); return n && n->colorLabelIndex() == 1; }, "draft layer esboço");
    krita("mascara", "Máscara a partir da seleção", "", "", "add_new_transparency_mask", "mask esconder");
    auto st = [this, nm]() -> KisPSDLayerStyleSP { KisLayer *c = m_motor->documento() ? qobject_cast<KisLayer *>(nm()->activeNode().data()) : nullptr; return c ? c->layerStyle() : KisPSDLayerStyleSP(); };
    auto largura = [this] { Faixa *f = findChild<Faixa *>(QStringLiteral("atritoBordaDaCamada")); return f && f->valor() > 1 ? f->valor() : 12; };
    nosso("efborda", "Efeito: borda em volta", "", "", [this, st, largura] { const bool on = st() && st()->stroke()->effectEnabled(); estilo(m_motor, QStringLiteral("borda"), !on, largura()); },
          [st] { return st() && st()->stroke()->effectEnabled(); }, "contorno stroke border effect");
    nosso("efborda+", "Largura da borda", "", "", [this, largura] { estilo(m_motor, QStringLiteral("borda"), true, largura()); });
    nosso("efcor", "Efeito: uma cor só", "", "", [this, st] { const bool on = st() && st()->colorOverlay()->effectEnabled(); estilo(m_motor, QStringLiteral("cor"), !on, 0); },
          [st] { return st() && st()->colorOverlay()->effectEnabled(); }, "layer color cor da camada");
    // seleção
    krita("studo", "Selecionar tudo", "Ctrl+A", "", "select_all");
    krita("snada", "Tirar a seleção", "Ctrl+D", "", "deselect", "desmarcar deselect");
    krita("sinv", "Inverter a seleção", "Ctrl+Shift+I", "", "invert_selection");
    krita("recnova", "Separar em outra camada", "", "", "cut_selection_to_new_layer", "recortar para nova camada");
    krita("smais", "Aumentar a seleção…", "", "", "growselection");
    krita("smenos", "Diminuir a seleção…", "", "", "shrinkselection");
    krita("ssuave", "Suavizar a borda da seleção…", "", "", "featherselection");
    krita("scam", "Selecionar o desenho da camada", "", "", "selectopaque", "opacos");
    // régua
    nosso("paginas", "Ver todas as páginas", "", "", [this] { abrePaginas(); }, {}, "lado a lado aberto gibi pares ordem organizar miniaturas gerenciador story");
    nosso("grudar", "Grudar o traço nas réguas", "Ctrl+1", "ima", [this] { estado()->setGrudar(!estado()->grudar()); avisa(estado()->grudar() ? T("O traço gruda nas réguas") : T("O traço não gruda mais nas réguas")); },
          [] { return estado()->grudar(); }, "snap encaixar imã", false);
    nosso("vreguas", "Mostrar réguas", "", "regua", [] { estado()->setMostraReguas(!estado()->mostraReguas()); }, [] { return estado()->mostraReguas(); }, "", false);
    nosso("rlimpa", "Apagar as réguas da página", "", "lixeira", [this] {
        m_motor->tela()->paintingAssistantsDecoration()->removeAll();
        m_motor->semSimetria();
        m_motor->semGuias();
        m_motor->documento()->setModified(true);
        m_motor->tela()->updateCanvas();
        refazAjustes();
    });
    for (const QJsonValue &v : AtritoEstado::ferramenta(QStringLiteral("regua")).value(QLatin1String("tipos")).toArray()) {
        const QString id = v.toObject().value(QLatin1String("id")).toString(), nome = v.toObject().value(QLatin1String("nome")).toString();
        nosso(qPrintable(QLatin1Char('r') + id), qPrintable(nome), "", "regua", [id] { estado()->escolhe(QStringLiteral("regua"), id); });
        m_cmd[QLatin1Char('r') + id].nome = nome;
    }
    // filtro
    for (const auto &f : AtritoFiltros::lista()) {
        const QString id = f.id;
        nosso(qPrintable(id), "", "", "", [this, id] { AtritoFiltros::abre(this, id); });
        m_cmd[id].nome = f.nome + QStringLiteral("…");
        m_cmd[id].busca = f.busca;
    }
    krita("finv", "Inverter as cores", "Ctrl+I", "", "krita_filter_invert", "negativo");
    nosso("fmais", "Todos os filtros…", "", "", [this] { abreBusca(); if (QLineEdit *q = m_folha ? m_folha->findChild<QLineEdit *>() : nullptr) q->setText(T("filtro ")); }, {}, "filtro efeitos");
    // ver
    krita("mais", "Aproximar", "Ctrl++", "", "view_zoom_in");
    krita("menos", "Afastar", "Ctrl+-", "", "view_zoom_out");
    nosso("ajustar", "Ver a página inteira", "Ctrl+0", "ajustar", [this] { m_motor->ajustaNaTela(); });
    nosso("real", "Tamanho real", "", "", [this] { m_motor->setZoom(1); });
    nosso("espelhar", "Espelhar a vista", "F", "espelhar", [this] { m_motor->setEspelhada(!m_motor->espelhada()); refazComandos(); }, [this] { return m_motor->espelhada(); }, "flip conferir erros");
    nosso("reto", "Desvirar a página", "", "", [this] { m_motor->desvira(); refazComandos(); });
    krita("guias", "Mostrar as guias", "", "", "view_show_guides", "sangria área segura");
    krita("grade", "Grade", "Ctrl+G", "", "view_grid", "grid");
    m_cmd[QStringLiteral("guias")].ligado = [this] { QAction *a = m_motor->acao(QStringLiteral("view_show_guides")); return a && a->isChecked(); };
    m_cmd[QStringLiteral("grade")].ligado = [this] { QAction *a = m_motor->acao(QStringLiteral("view_grid")); return a && a->isChecked(); };
    nosso("cheia", "Esconder os painéis", "Tab", "", [this] { setSoTela(!m_soTela); }, [this] { return m_soTela; });
    nosso("telacheia", "Tela cheia", "F11", "", [this] { m_mw->setWindowState(m_mw->windowState() ^ Qt::WindowFullScreen); }, [this] { return m_mw->isFullScreen(); }, "fullscreen", false);
    // janela
    for (const char *p : {"cor|Cor", "ret|Retículas prontas", "ref|Referência", "mix|Misturador", "camadas|Camadas"}) {
        const QString id = T(p).section(QLatin1Char('|'), 0, 0), nome = T(p).section(QLatin1Char('|'), 1);
        const QString chave = QStringLiteral("AtritoPainel-") + id;
        nosso(qPrintable(QStringLiteral("j") + id), "", "", "", [this, chave] {
            KisConfig(false).writeEntry<bool>(chave, !KisConfig(true).readEntry<bool>(chave, true));
            refazDireita();
        }, [chave] { return KisConfig(true).readEntry<bool>(chave, true); }, "painel mostrar esconder", false);
        m_cmd[QStringLiteral("j") + id].nome = nome;
    }
    auto tema = [this](const QString &t) { if (auto *g = m_mw->findChild<Digikam::ThemeManager *>()) g->setCurrentTheme(t); };
    nosso("tcinza", "Tema Cinza", "", "", [tema] { tema(QStringLiteral("Atrito Cinza")); }, [] { return !AtritoLook::graphite(); }, "claro", false);
    nosso("tgrafite", "Tema Grafite", "", "", [tema] { tema(QStringLiteral("Atrito Grafite")); }, [] { return AtritoLook::graphite(); }, "escuro dark", false);
    krita("preferencias", "Configurações…", "", "", "options_configure", "preferências mesa digitalizadora tablet");
    // ajuda
    nosso("buscar", "Buscar um comando…", "Ctrl+K", "buscar", [this] { abreBusca(); }, {}, "", false);
    nosso("atalhos", "Atalhos e gestos", "F1", "", [this] { abreAtalhos(); }, {}, "teclado teclas ctrl control alt shift espaço mouse", false);
    krita("sobre", "Sobre o Atrito Illustra", "", "", "help_about_app", "krita licença créditos");

    auto M = [this](const char *nome, const QStringList &ids) { m_menus << qMakePair(T(nome), ids); };
    auto L = [](const char *s) { return QString::fromUtf8(s).split(QLatin1Char(' ')); };
    auto G = [](const char *s) { return QStringList{QLatin1Char('#') + QString::fromUtf8(s)}; };
    M("Arquivo", G("Começar") + L("novo abrir inicio") + G("Guardar") + L("salvar salvarcomo png") + G("Encerrar") + L("fechar sair"));
    M("Editar", L("desfazer refazer") + G("Área selecionada") + L("recortar copiar colar apagar encher") + G("Mudar o desenho") + L("transformar virarh virarv"));
    M("Página", G("Páginas") + L("paginas pnova pdup papaga") + G("Quadrinho") + L("modelos roteiro") + G("Tamanho") + L("tamanho tela girarpg"));
    M("Camada", G("Criar") + L("cnova cvetor pasta correcao") + G("Organizar") + L("cdup crenome cmescla capaga") + G("Como a camada se comporta") + L("crec calfa ctrava crasc mascara") + G("Efeitos que não estragam o desenho") + L("efborda efcor"));
    M("Seleção", L("studo snada sinv") + G("Usar") + L("recnova") + G("Ajustar") + L("smais smenos ssuave scam"));
    M("Régua", L("grudar vreguas") + G("Desenhar na beirada") + L("rreta rcurva relipse rfigura") + G("Desenhar numa direção") + L("rparalela rradial rconcentrica") + G("Perspectiva") + L("rpersp1 rpersp2 rpersp3") + G("Espelho e guias") + L("rsimetria rguia") + G("Limpar") + L("rlimpa"));
    M("Filtro", G("Cor") + L("fbc fms finv") + G("Traço") + L("flim") + G("Suavizar") + L("fdes") + G("Outros") + L("fmais"));
    M("Ver", G("Aproximação") + L("mais menos ajustar real") + G("Girar a folha") + L("espelhar reto") + G("Guias na tela") + L("guias grade") + G("Tela") + L("cheia telacheia"));
    M("Janela", G("Painéis") + L("jcor jcamadas jref jret jmix") + G("Tema") + L("tcinza tgrafite") + G("App") + L("preferencias"));
    M("Ajuda", L("buscar atalhos sobre"));
}

void AtritoJanela::criaAtalhos()
{
    // As teclas do protótipo mandam. Um comando do Krita que usava a mesma tecla perde a dele
    QHash<QString, AtritoComando> porTecla;
    for (const AtritoComando &c : m_cmd) if (!c.tecla.isEmpty()) porTecla.insert(QKeySequence(c.tecla).toString(), c);
    for (const QJsonValue &v : AtritoEstado::dados().value(QLatin1String("ferramentas")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString f = o.value(QLatin1String("id")).toString();
        AtritoComando c;
        c.id = QStringLiteral("ferramenta-") + f;
        c.nome = o.value(QLatin1String("nome")).toString();
        c.tecla = o.value(QLatin1String("tecla")).toString();
        c.faz = [this, f] { if (!noInicio()) estado()->escolhe(f); };
        porTecla.insert(QKeySequence(c.tecla).toString(), c);
    }
    AtritoComando x;
    x.id = QStringLiteral("trocacores");
    x.nome = T("Trocar as duas cores");
    x.tecla = QStringLiteral("X");
    x.faz = [this] { m_motor->trocaCores(); };
    porTecla.insert(QStringLiteral("X"), x);
    AtritoComando volta = m_cmd.value(QStringLiteral("apagar"));   // as duas teclas de apagar fazem a mesma coisa
    volta.tecla = QStringLiteral("Backspace");
    porTecla.insert(volta.tecla, volta);

    for (const char *t : {"[", "]"}) {
        const bool mais = *t == ']';
        AtritoComando c;
        c.id = mais ? T("pincelmaior") : T("pincelmenor");
        c.tecla = T(t);
        c.faz = [this, mais] {
            const double passo = m_repete ? 1.06 : 1.15;   // segurando a tecla, os passos são menores e seguidos
            const QVariant v = estado()->valor(T("tam"));
            if (!v.isValid()) return;
            const int n = v.toInt();
            estado()->setValor(T("tam"), qBound(1, mais ? qMax(n + 1, qRound(n * passo)) : qMin(n - 1, qRound(n / passo)), 300));
        };
        porTecla.insert(c.tecla, c);
    }

    KisKActionCollection *col = m_mw->actionCollection();
    // Teclas do Krita que trocariam a ferramenta ou o pincel por fora da nossa tela, ou abririam painéis dele
    static const QSet<QString> semTecla = {T("next_favorite_preset"), T("previous_favorite_preset"), T("previous_preset"), T("show_tool_options"), T("show_brush_editor"),
        T("show_brush_presets"), T("command_bar_open"), T("toggle_assistant"), T("show_snap_options_popup"), T("tablet_debugger"), T("level_of_detail_mode"), T("wrap_around_mode"),
        T("gamutCheck"), T("mirror_canvas_around_cursor"), T("RenameCurrentLayer"), T("layer_properties"), T("fill_selection_background_color")};
    for (QAction *a : col->actions()) {
        const QString quem = a->objectName();
        if (semTecla.contains(quem) || quem.startsWith(QLatin1String("KisTool")) || quem.startsWith(QLatin1String("KritaShape/")) || quem.startsWith(QLatin1String("KritaFill/")) || quem.startsWith(QLatin1String("KritaTransform/")) || quem.startsWith(QLatin1String("KritaSelected/"))) {
            a->setShortcuts(QList<QKeySequence>());
            continue;
        }
        QList<QKeySequence> ficam;
        bool mudou = false;
        for (const QKeySequence &s : a->shortcuts()) {
            const auto it = porTecla.constFind(s.toString());
            if (it != porTecla.constEnd() && it->motor != a->objectName()) mudou = true;
            else ficam << s;
        }
        if (mudou) a->setShortcuts(ficam);
    }
    for (const AtritoComando &c : porTecla) {
        m_teclas.insert(QKeySequence(c.tecla).toString(), c.faz);
        // a busca e as dicas do Krita mostram a mesma tecla
        QAction *a = c.motor.isEmpty() ? nullptr : col->action(c.motor);
        if (a && !a->shortcuts().contains(QKeySequence(c.tecla))) a->setShortcuts(QList<QKeySequence>{QKeySequence(c.tecla)} + a->shortcuts());
    }
    qApp->installEventFilter(this);
}

/// As nossas teclas valem antes das do Krita, em qualquer lugar da janela, menos quando se está escrevendo
bool AtritoJanela::tecla(QObject *o, QKeyEvent *e)
{
    QWidget *w = qobject_cast<QWidget *>(o);
    if (!w || w->window() != m_mw || m_folha || qApp->activePopupWidget() || qApp->activeModalWidget()) return false;
    QWidget *foco = qApp->focusWidget();
    if (foco && (foco->inherits("QLineEdit") || foco->inherits("QPlainTextEdit") || foco->inherits("QTextEdit") || foco->inherits("QAbstractSpinBox"))) return false;
    const int mods = int(e->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier));
    auto it = m_teclas.constFind(QKeySequence(e->key() | mods).toString());
    if (it == m_teclas.constEnd() && (mods & Qt::ShiftModifier)) it = m_teclas.constFind(QKeySequence(e->key() | (mods & ~int(Qt::ShiftModifier))).toString());   // Ctrl++ e / pedem Shift em alguns teclados
    if (it == m_teclas.constEnd()) return false;
    if (m_mistura && m_mistura->isVisible() && m_mistura->underMouse() && it.key() == QKeySequence(Qt::CTRL | Qt::Key_Z).toString() && m_mistura->desfaz()) return true;   // com o mouse no misturador, o desfazer é o dele
    m_repete = e->isAutoRepeat();
    if (m_repete && !(mods & Qt::ControlModifier) && e->key() != Qt::Key_BracketLeft && e->key() != Qt::Key_BracketRight) return true;
    QTimer::singleShot(0, this, *it);
    return true;
}

void AtritoJanela::roda(const QString &id)
{
    if (m_todas) m_todas->close();
    const auto it = m_cmd.constFind(id);
    if (it != m_cmd.constEnd() && it->faz) it->faz();
}

//-------------------------------------------------------------- montagem

/// A faixa com o nome do desenho, com as listras dos lados
class AtritoTituloDoDesenho : public QWidget
{
public:
    explicit AtritoTituloDoDesenho(AtritoMotor *m) : m_motor(m) { setFixedHeight(27); setCursor(Qt::PointingHandCursor); }
    void setNome(const QString &n) { m_nome = n; update(); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), cores().titulo);
        p.fillRect(QRect(0, height() - 1, width(), 1), cores().linha);
        for (int y = 7; y < 20; y += 3) p.fillRect(QRect(9, y, width() - 18, 1), Qt::white);
        const QFont f = boldonse(10.5);
        const QFontMetricsF fm(f);
        const QString t = fm.elidedText(m_nome, Qt::ElideMiddle, width() * .8);
        const double w = fm.horizontalAdvance(t) + 22;
        p.fillRect(QRectF((width() - w) / 2, 0, w, height() - 1), cores().titulo);
        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(QPointF((width() - w) / 2 + 11, (height() - 1) / 2.0 + fm.capHeight() / 2), t);
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        // com mais de um arquivo aberto, o título troca entre eles
        QList<ItemDeMenu> itens;
        for (KisDocument *d : AtritoTira::paginas(m_motor)) {
            ItemDeMenu i;
            i.nome = AtritoJanela::instancia()->nomeDoArquivo(d);
            KisDocument *atual = m_motor->documento();
            i.ligado = [d, atual] { return d == atual; };
            QPointer<KisDocument> doc(d);
            i.faz = [this, doc] { if (doc) m_motor->mostra(doc); };
            itens << i;
        }
        if (itens.size() > 1) (new Lista(itens, this))->abre(mapToGlobal(QPoint(qMax(0, e->pos().x() - 130), height())));
    }
private:
    AtritoMotor *m_motor;
    QString m_nome;
};

class AtritoCaixaFlutuante : public QWidget
{
public:
    explicit AtritoCaixaFlutuante(QWidget *p) : QWidget(p) { setAttribute(Qt::WA_TranslucentBackground); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRect r = rect().adjusted(0, 0, -3, -3);
        p.fillRect(r.translated(3, 3), Qt::black);
        p.fillRect(r, cores().linha);
        p.fillRect(r.adjusted(1, 1, -1, -1), cores().corpo);
    }
};

void AtritoJanela::criaCorpo(QWidget *palco)
{
    QVBoxLayout *tudo = new QVBoxLayout(this);
    tudo->setContentsMargins(0, 0, 0, 0);
    tudo->setSpacing(0);

    // menus
    Barra *menus = new Barra(Barra::Embaixo);
    menus->setFixedHeight(34);
    QHBoxLayout *m = new QHBoxLayout(menus);
    m->setContentsMargins(8, 0, 8, 1);
    m->setSpacing(2);
    Botao *marca = new Botao(Botao::Forte, QStringLiteral("ILLUSTRA"));
    marca->setFonte(boldonse(10.5));
    marca->setAlturaMinima(27);
    marca->setToolTip(T("Tela inicial"));
    connect(marca, &Botao::clicked, this, &AtritoJanela::abreInicio);
    m->addWidget(marca);
    m->addSpacing(6);
    for (int i = 0; i < m_menus.size(); i++) {
        Botao *b = new Botao(Botao::Menu, m_menus[i].first);
        connect(b, &Botao::pressed, this, [this, i] { abreMenu(i); });
        m->addWidget(b);
        m_botoesDeMenu << b;
    }
    m->addStretch(1);
    /// o campo de busca é um botão: a busca abre por cima de tudo
    class CampoDeBusca : public QAbstractButton {
    public:
        CampoDeBusca() { setFixedSize(250, 28); setCursor(Qt::PointingHandCursor); setFocusPolicy(Qt::NoFocus); }
    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter p(this);
            p.fillRect(rect(), cores().sombra);
            p.fillRect(rect().adjusted(1, 1, -1, -1), cores().linha);
            p.fillRect(rect().adjusted(2, 2, -1, -1), cores().poco);
            pintaIcone(p, QStringLiteral("buscar"), QRectF(11, 6, 16, 16), cores().tinta, cores().ifundo);
            p.setPen(cores().fraca);
            pintaTexto(p, texto(14), QRect(35, 5, 160, 18), QString::fromUtf8("Buscar um comando"));
            pintaTexto(p, texto(12), QRect(180, 6, 60, 18), QStringLiteral("Ctrl K"), Qt::AlignRight);
        }
    };
    CampoDeBusca *busca = new CampoDeBusca;
    connect(busca, &QAbstractButton::clicked, this, [this] { roda(QStringLiteral("buscar")); });
    m->addWidget(busca);
    tudo->addWidget(menus);

    QWidget *pilha = new QWidget;
    m_pilha = new QStackedLayout(pilha);
    tudo->addWidget(pilha, 1);
    m_trabalho = new QWidget;
    m_pilha->addWidget(m_trabalho);
    QVBoxLayout *t = new QVBoxLayout(m_trabalho);
    t->setContentsMargins(0, 0, 0, 0);
    t->setSpacing(0);

    // abas e comandos
    Barra *barra = new Barra(Barra::Embaixo);
    barra->setFixedHeight(56);
    QHBoxLayout *b = new QHBoxLayout(barra);
    b->setContentsMargins(8, 0, 8, 1);
    b->setSpacing(4);
    for (const QJsonValue &v : AtritoEstado::dados().value(QLatin1String("abas")).toArray()) {
        const QJsonObject a = v.toObject();
        const QString id = a.value(QLatin1String("id")).toString();
        Botao *x = new Botao(Botao::Aba, a.value(QLatin1String("nome")).toString(), a.value(QLatin1String("icone")).toString());
        x->setSub(a.value(QLatin1String("sobre")).toString());
        x->setObjectName(QStringLiteral("aba-") + id);
        connect(x, &Botao::clicked, this, [id] { estado()->setAba(id); });
        b->addWidget(x);
        m_abas << x;
    }
    b->addStretch(1);
    m_comandos = new QWidget;
    b->addWidget(m_comandos);
    t->addWidget(barra);

    // a mesa
    Mesa *mesa = new Mesa;
    QHBoxLayout *h = new QHBoxLayout(mesa);
    h->setContentsMargins(6, 6, 6, 6);
    h->setSpacing(6);
    m_caixa = new Painel;
    m_caixa->setFixedWidth(138);
    Rolagem *rc = new Rolagem;
    rc->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_caixaDentro = new QWidget;
    rc->setConteudo(m_caixaDentro);
    m_caixa->miolo()->addWidget(rc);
    h->addWidget(m_caixa);

    m_ajustes = new Painel;
    m_ajustes->setFixedWidth(252);
    m_ajTopo = new QWidget;
    m_ajRotuloTipo = new Rotulo(T("Tipo"), texto(13.5, true), 230);
    m_ajRotuloProps = new Rotulo(T("Ajustes"), texto(13.5, true), 230);
    m_tipos = new Rolagem(true);
    m_props = new Rolagem;
    for (QWidget *w : {m_ajTopo, m_ajRotuloTipo, static_cast<QWidget *>(m_tipos), m_ajRotuloProps, static_cast<QWidget *>(m_props)}) w->setParent(m_ajustes);
    m_ajustes->installEventFilter(this);
    h->addWidget(m_ajustes);

    Painel *centro = new Painel;
    m_centro = centro;
    AtritoTituloDoDesenho *titulo = new AtritoTituloDoDesenho(m_motor);
    m_titulo = titulo;
    centro->miolo()->addWidget(titulo);
    m_palco = new QWidget;
    QVBoxLayout *lp = new QVBoxLayout(m_palco);
    lp->setContentsMargins(0, 0, 0, 0);
    lp->addWidget(palco);
    m_palco->installEventFilter(this);
    centro->miolo()->addWidget(m_palco, 1);
    m_tira = new AtritoTira(m_motor);
    centro->miolo()->addWidget(m_tira);
    h->addWidget(centro, 1);

    m_direita = new Rolagem;
    m_direita->setFixedWidth(268);
    m_direita->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    h->addWidget(m_direita);
    t->addWidget(mesa, 1);

    // rodapé
    Barra *rodape = new Barra(Barra::EmCima);
    rodape->setFixedHeight(26);
    QHBoxLayout *r = new QHBoxLayout(rodape);
    r->setContentsMargins(10, 1, 10, 0);
    r->setSpacing(20);
    m_dica = new Rotulo(QString(), texto(13));
    m_info = new Rotulo(QString(), texto(13), 0, Rotulo::Fraca);
    r->addWidget(m_dica, 1);
    m_info->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    r->addWidget(m_info);
    t->addWidget(rodape);

    // soltos por cima da página
    m_vista = new QWidget(m_palco);
    m_flutua = new AtritoCaixaFlutuante(m_palco);
    m_flutua->hide();
    QHBoxLayout *f = new QHBoxLayout(m_flutua);
    f->setContentsMargins(9, 7, 12, 10);
    f->setSpacing(6);
    f->addWidget(new Rotulo(T("Puxe os cantos ou gire pela bolinha"), texto(14), 236));
    Botao *sim = new Botao(Botao::Forte, T("Aplicar")), *nao = new Botao(Botao::Relevo, T("Desistir"));
    connect(sim, &Botao::clicked, this, [this] { m_motor->terminaTransformar(true); });
    connect(nao, &Botao::clicked, this, [this] { m_motor->terminaTransformar(false); });
    f->addWidget(sim);
    f->addWidget(nao);

    // com uma parte escolhida, o que dá para fazer com ela fica escrito em cima da página
    m_selecao = new AtritoCaixaFlutuante(m_palco);
    m_selecao->hide();
    QHBoxLayout *s = new QHBoxLayout(m_selecao);
    s->setContentsMargins(9, 7, 12, 10);
    s->setSpacing(4);
    for (const char *q : {"encher|Encher com a cor", "apagar|Apagar", "transformar|Mover e girar", "recnova|Separar em outra camada", "sinv|Inverter", "snada|Tirar a seleção"}) {
        const QString id = T(q).section(QLatin1Char('|'), 0, 0);
        Botao *x = new Botao(Botao::Relevo, T(q).section(QLatin1Char('|'), 1));
        connect(x, &Botao::clicked, this, [this, id] { roda(id); });
        s->addWidget(x);
    }

    m_inicio = new AtritoInicio(m_motor);
    connect(m_inicio, &AtritoInicio::criou, this, [this](const QString &aba) {
        fechaInicio();
        estado()->setAba(aba);
        estado()->escolhe(AtritoEstado::aba(aba).value(QLatin1String("inicial")).toString(), aba == QLatin1String("quadrinhos") ? QStringLiteral("modelos") : QString());
    });
    connect(m_inicio, &AtritoInicio::pediu, this, &AtritoJanela::roda);
    connect(m_inicio, &AtritoInicio::voltou, this, &AtritoJanela::fechaInicio);
    m_pilha->addWidget(m_inicio);
}

QString AtritoJanela::nomeDoArquivo(KisDocument *d) const
{
    if (!d) return QString();
    QString n = d->path().isEmpty() ? (d->image() ? d->image()->objectName() : QString()) : QFileInfo(d->path()).completeBaseName();
    if (n.isEmpty()) n = T("Sem nome");
    return d->isModified() ? n + QStringLiteral(" *") : n;
}

void AtritoJanela::abreMenu(int i)
{
    if (m_lista) { m_lista->close(); if (m_menuAberto == i) { m_menuAberto = -1; return; } }
    QList<ItemDeMenu> itens;
    for (const QString &id : m_menus[i].second) {
        ItemDeMenu it;
        if (id.startsWith(QLatin1Char('#'))) {
            it.titulo = true;
            it.nome = id.mid(1);
        } else {
            const AtritoComando c = m_cmd.value(id);
            it.nome = c.nome;
            it.tecla = c.tecla;
            it.icone = c.icone;
            it.ligado = c.ligado;
            it.faz = [this, id] { roda(id); };
            if (!c.motor.isEmpty()) { QAction *a = m_motor->acao(c.motor); it.vale = a && a->isEnabled(); }
        }
        itens << it;
    }
    m_menuAberto = i;
    m_botoesDeMenu[i]->setLigado(true);
    m_lista = new Lista(itens, this);
    connect(m_lista.data(), &Lista::fechou, this, [this, i] {
        m_botoesDeMenu[i]->solta();
        if (m_menuAberto == i) QTimer::singleShot(0, this, [this, i] { if (!m_lista && m_menuAberto == i) m_menuAberto = -1; });
    });
    m_lista->aoPassarFora = [this, i](const QPoint &g) {
        for (int k = 0; k < m_botoesDeMenu.size(); k++) {
            Botao *b = m_botoesDeMenu[k];
            if (k != i && b->rect().contains(b->mapFromGlobal(g))) {
                QTimer::singleShot(0, this, [this, k] { abreMenu(k); });
                return true;
            }
        }
        return false;
    };
    m_lista->abre(m_botoesDeMenu[i]->mapToGlobal(QPoint(0, m_botoesDeMenu[i]->height() + 3)));
}

Botao *AtritoJanela::botaoDaFerramenta(const QString &id, int largura)
{
    const QJsonObject f = AtritoEstado::ferramenta(id);
    const QString nome = f.value(QLatin1String("nome")).toString();
    Botao *b = new Botao(Botao::Ferramenta, nome, id);
    b->setLargura(largura);
    b->setLigado(estado()->ferr() == id);
    b->setObjectName(QStringLiteral("ferramenta-") + id);
    b->setDica(nome, f.value(QLatin1String("tecla")).toString(), f.value(QLatin1String("sobre")).toString());
    connect(b, &Botao::clicked, this, [this, id] {
        if (m_todas) m_todas->close();
        estado()->escolhe(id);
    });
    return b;
}

void AtritoJanela::refazCaixa()
{
    esvazia(m_caixaDentro);
    QVBoxLayout *l = new QVBoxLayout(m_caixaDentro);
    l->setContentsMargins(5, 4, 5, 6);
    l->setSpacing(0);
    bool tem = false;
    auto grupo = [&](const QString &nome, const QStringList &itens) {
        l->addSpacing(7);
        l->addWidget(new Rotulo(nome, texto(13, true), 126, Rotulo::Tinta, true));
        l->addSpacing(3);
        QGridLayout *g = new QGridLayout;
        g->setContentsMargins(0, 0, 0, 0);
        g->setSpacing(2);
        for (int i = 0; i < itens.size(); i++) {
            g->addWidget(botaoDaFerramenta(itens[i], 62), i / 2, i % 2, Qt::AlignTop | Qt::AlignLeft);
            if (itens[i] == estado()->ferr()) tem = true;
        }
        g->setColumnStretch(2, 1);
        l->addLayout(g);
    };
    for (const QJsonValue &v : AtritoEstado::aba(estado()->abaAtual()).value(QLatin1String("grupos")).toArray()) {
        QStringList itens;
        for (const QJsonValue &i : v.toObject().value(QLatin1String("itens")).toArray()) itens << i.toString();
        grupo(v.toObject().value(QLatin1String("nome")).toString(), itens);
    }
    if (!tem) grupo(T("Em uso"), {estado()->ferr()});
    Botao *todas = new Botao(Botao::Relevo, T("Todas"), QStringLiteral("todas"));
    todas->setTamanhoDoTexto(13);
    todas->setLargura(126);
    connect(todas, &Botao::clicked, this, &AtritoJanela::abreTodas);
    l->addSpacing(8);
    l->addWidget(todas);
    l->addStretch(1);
}

void AtritoJanela::abreTodas()
{
    if (m_todas) { m_todas->close(); return; }
    AtritoCaixaFlutuante *c = new AtritoCaixaFlutuante(this);
    c->setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    c->setAttribute(Qt::WA_DeleteOnClose);
    m_todas = c;
    QVBoxLayout *l = new QVBoxLayout(c);
    l->setContentsMargins(11, 11, 14, 14);
    l->addWidget(new Rotulo(T("Todas as ferramentas, em qualquer aba"), texto(14), 440));
    QGridLayout *g = new QGridLayout;
    g->setSpacing(3);
    int i = 0;
    for (const QJsonValue &v : AtritoEstado::dados().value(QLatin1String("ferramentas")).toArray()) {
        g->addWidget(botaoDaFerramenta(v.toObject().value(QLatin1String("id")).toString(), 62), i / 7, i % 7, Qt::AlignTop);
        i++;
    }
    l->addLayout(g);
    c->adjustSize();
    c->move(m_caixa->mapToGlobal(QPoint(m_caixa->width() + 6, 0)));
    c->show();
}

void AtritoJanela::abreRapido(const QPoint &g)
{
    AtritoCaixaFlutuante *c = new AtritoCaixaFlutuante(this);
    c->setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    c->setAttribute(Qt::WA_DeleteOnClose);
    QVBoxLayout *l = new QVBoxLayout(c);
    l->setContentsMargins(11, 9, 14, 14);
    l->setSpacing(6);
    const QJsonObject F = AtritoEstado::ferramenta(estado()->ferr());
    l->addWidget(new Rotulo(F.value(QLatin1String("nome")).toString(), boldonse(11), 250));
    QWidget *q = new QWidget;
    Fluxo *f = new Fluxo(q, 4, true);
    for (const QJsonValue &v : F.value(QLatin1String("tipos")).toArray()) {
        const QString id = v.toObject().value(QLatin1String("id")).toString(), ferr = estado()->ferr();
        Botao *b = new Botao(Botao::Relevo, v.toObject().value(QLatin1String("nome")).toString());
        b->setTamanhoDoTexto(13);
        b->setAlturaMinima(28);
        b->setLigado(id == estado()->tipo());
        connect(b, &Botao::clicked, c, [c, ferr, id] { estado()->escolhe(ferr, id); c->close(); });
        f->addWidget(b);
    }
    q->setFixedSize(250, f->heightForWidth(250));
    l->addWidget(q);
    for (const QJsonValue &v : estado()->dadosDoTipo().value(QLatin1String("ajustes")).toArray()) {
        const QJsonObject p = v.toObject();
        const QString k = p.value(QLatin1String("k")).toString();
        if (k != QLatin1String("tam") && k != QLatin1String("op")) continue;
        Faixa *x = new Faixa(p.value(QLatin1String("nome")).toString(), p.value(QLatin1String("min")).toInt(), p.value(QLatin1String("max")).toInt(),
                             p.value(QLatin1String("un")).toString(), p.value(QLatin1String("curva")).toDouble(1), QString(), 250);
        x->setValor(estado()->inteiro(k));
        connect(x, &Faixa::mudou, this, [k](int n) { estado()->setValor(k, n); });
        l->addWidget(x);
    }
    AtritoAmostras *cores = new AtritoAmostras(11, 250);
    QStringList lista;
    lista = m_motor->paleta();
    for (const QString &r : m_motor->recentes()) if (!lista.contains(r)) lista << r;
    cores->setCores(lista.mid(0, 33), m_motor->cor().name());
    connect(cores, &AtritoAmostras::escolheu, c, [this, c](const QColor &x) { m_motor->setCor(x); c->close(); });
    l->addWidget(cores);
    c->adjustSize();
    QPoint o = g - QPoint(c->width() / 2, 24);
    const QRect a = geometry().translated(mapToGlobal(QPoint(0, 0)) - pos());
    o.setX(qBound(a.left(), o.x(), qMax(a.left(), a.right() - c->width())));
    o.setY(qBound(a.top(), o.y(), qMax(a.top(), a.bottom() - c->height())));
    c->move(o);
    c->show();
}

/// Uma divisão de página, em miniatura
class AtritoMiniModelo : public QAbstractButton
{
public:
    explicit AtritoMiniModelo(int i) : m_i(i) { setFixedSize(53, 74); setCursor(Qt::PointingHandCursor); setAttribute(Qt::WA_Hover); setFocusPolicy(Qt::NoFocus); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), cores().linha);
        p.fillRect(rect().adjusted(1, 1, -1, -1), underMouse() ? preto() : cores().poco);
        p.setPen(QPen(underMouse() ? QColor(Qt::white) : cores().tinta, 1.6));
        p.setRenderHint(QPainter::Antialiasing);
        for (const QPolygonF &q : AtritoPagina::modelo(m_i, QRectF(7, 7, width() - 14, height() - 14), 4, 3)) p.drawPolygon(q);
    }
private:
    int m_i;
};

void AtritoJanela::refazAjustes()
{
    m_controles.clear();
    const QJsonObject F = AtritoEstado::ferramenta(estado()->ferr()), tipo = estado()->dadosDoTipo();
    const QString ferr = estado()->ferr();
    const bool pincel = tipo.contains(QLatin1String("pincel"));

    // topo
    esvazia(m_ajTopo);
    class Icone : public QWidget {
    public:
        explicit Icone(const QString &n) : m_n(n) { setFixedSize(30, 30); }
    protected:
        void paintEvent(QPaintEvent *) override { QPainter p(this); pintaIcone(p, m_n, QRectF(1, 1, 28, 28), cores().tinta, cores().ifundo); }
    private:
        QString m_n;
    };
    QGridLayout *g = new QGridLayout(m_ajTopo);
    g->setContentsMargins(10, 9, 10, 9);
    g->setHorizontalSpacing(9);
    g->setVerticalSpacing(3);
    g->addWidget(new Icone(ferr), 0, 0);
    g->addWidget(new Rotulo(F.value(QLatin1String("nome")).toString(), boldonse(12.5)), 0, 1, Qt::AlignVCenter);
    g->addWidget(new Rotulo(F.value(QLatin1String("sobre")).toString(), texto(13), 230, Rotulo::Fraca), 1, 0, 1, 2);
    g->setColumnStretch(1, 1);
    m_ajTopo->setProperty("alto", 9 + 30 + 3 + alturaDoTexto(texto(13), 230, F.value(QLatin1String("sobre")).toString()) + 9);

    // tipos
    const QJsonArray tipos = F.value(QLatin1String("tipos")).toArray();
    const int rola = m_tipos->verticalScrollBar()->value();
    QWidget *t = new QWidget;
    QVBoxLayout *lt = new QVBoxLayout(t);
    lt->setContentsMargins(0, 0, 0, 0);
    lt->setSpacing(0);
    Botao *escolhido = nullptr;
    for (const QJsonValue &v : tipos) {
        const QJsonObject o = v.toObject();
        const QString id = o.value(QLatin1String("id")).toString();
        Botao *b = new Botao(Botao::Tipo, o.value(QLatin1String("nome")).toString());
        b->setSub(o.value(QLatin1String("sobre")).toString());
        if (o.contains(QLatin1String("pincel"))) b->setAmostra(m_motor->amostra(ferr, id), o.contains(QLatin1String("cor")));
        b->setLigado(id == estado()->tipo());
        b->setLargura(232);
        b->setObjectName(QStringLiteral("tipo-") + id);
        if (b->ligado()) escolhido = b;
        connect(b, &Botao::clicked, this, [ferr, id] { estado()->escolhe(ferr, id); });
        lt->addWidget(b);
    }
    lt->addStretch(1);
    m_tipos->setConteudo(t);
    m_tipos->setVisible(tipos.size() > 1);
    m_ajRotuloTipo->setVisible(tipos.size() > 1);
    m_tipos->setProperty("natural", lt->sizeHint().height() + 2);

    // ajustes
    QWidget *w = new QWidget;
    QVBoxLayout *l = new QVBoxLayout(w);
    l->setContentsMargins(10, 0, 10, 10);
    l->setSpacing(0);
    bool temAjuste = false;
    for (const QJsonValue &v : tipo.value(QLatin1String("ajustes")).toArray()) {
        const QJsonObject p = v.toObject();
        const QString k = p.value(QLatin1String("k")).toString(), jeito = p.value(QLatin1String("tipo")).toString(), nome = p.value(QLatin1String("nome")).toString();
        if (p.contains(QLatin1String("aba")) && p.value(QLatin1String("aba")).toString() != estado()->abaAtual()) continue;
        temAjuste = true;
        if (jeito == QLatin1String("faixa")) {
            Faixa *f = new Faixa(nome, p.value(QLatin1String("min")).toInt(), p.value(QLatin1String("max")).toInt(), p.value(QLatin1String("un")).toString(),
                                 p.value(QLatin1String("curva")).toDouble(1), p.value(QLatin1String("dica")).toString(), 230);
            f->setValor(estado()->inteiro(k));
            f->setObjectName(QStringLiteral("ajuste-") + k);
            connect(f, &Faixa::mudou, this, [k](int x) { estado()->setValor(k, x); });
            m_controles.insert(k, f);
            l->addWidget(f);
            if (k == QLatin1String("tam") && pincel) {
                const int fator = qMax(1, estado()->inteiro(k) > 34 || p.value(QLatin1String("v")).toInt() > 34 ? 10 : 1);
                const QList<int> ts = fator > 1 ? QList<int>{20, 40, 60, 90, 140, 220} : QList<int>{2, 4, 8, 14, 24, 40};
                QHBoxLayout *ht = new QHBoxLayout;
                ht->setContentsMargins(0, 9, 0, 0);
                ht->setSpacing(3);
                for (int x : ts) {
                    Botao *b = new Botao(Botao::Tamanho, QString::number(x));
                    b->setPonto(qBound(2.0, std::sqrt(double(x)) * 1.9, 19.0));
                    b->setLargura(35);
                    b->setLigado(estado()->inteiro(k) == x);
                    b->setObjectName(QStringLiteral("tam-%1").arg(x));
                    connect(b, &Botao::clicked, this, [k, x] { estado()->setValor(k, x); });
                    m_controles.insert(QStringLiteral("tam-%1").arg(x), b);
                    ht->addWidget(b);
                }
                l->addLayout(ht);
            }
        } else if (jeito == QLatin1String("liga")) {
            Liga *b = new Liga(nome, p.value(QLatin1String("dica")).toString(), 230);
            b->setLigado(estado()->ligado(k));
            connect(b, &Liga::clicked, this, [k] { estado()->setValor(k, !estado()->ligado(k)); });
            m_controles.insert(k, b);
            l->addSpacing(4);
            l->addWidget(b);
        } else if (jeito == QLatin1String("escolha")) {
            l->addSpacing(8);
            l->addWidget(new Rotulo(nome, texto(13.5), 230));
            l->addSpacing(4);
            QWidget *q = new QWidget;
            Fluxo *f = new Fluxo(q, 4, true);
            for (const QJsonValue &o : p.value(QLatin1String("op")).toArray()) {
                const QVariant val = o.toVariant();
                Botao *b = new Botao(Botao::Relevo, val.toString());
                b->setAlturaMinima(28);
                if (k == QLatin1String("fonte")) {
                    QFont lf = texto(val.toString() == QLatin1String("Boldonse") ? 10.5 : 14);
                    lf.setFamily(val.toString());
                    lf.setBold(val.toString() == QLatin1String("Comic Neue"));
                    b->setFonte(lf);
                }
                b->setLigado(estado()->valor(k) == val);
                connect(b, &Botao::clicked, this, [this, k, val] { estado()->setValor(k, val); refazAjustes(); });
                f->addWidget(b);
            }
            q->setFixedSize(230, f->heightForWidth(230));
            l->addWidget(q);
        } else if (jeito == QLatin1String("modelos")) {
            l->addSpacing(4);
            QGridLayout *gm = new QGridLayout;
            gm->setContentsMargins(0, 0, 0, 0);
            gm->setSpacing(5);
            const int n = AtritoEstado::dados().value(QLatin1String("modelos")).toArray().size();
            for (int i = 0; i < n; i++) {
                AtritoMiniModelo *b = new AtritoMiniModelo(i);
                b->setObjectName(QStringLiteral("modelo-%1").arg(i));
                connect(b, &QAbstractButton::clicked, this, [this, i] {
                    if (!m_motor->vista()) return;
                    AtritoPagina::aplicaModelo(m_motor->vista(), i, estado()->inteiro(QStringLiteral("calhah")), estado()->inteiro(QStringLiteral("calhav")), estado()->inteiro(QStringLiteral("esp")));
                    avisa(T("Modelo aplicado. Puxe a calha ou os cantos para ajustar."));
                });
                gm->addWidget(b, i / 4, i % 4);
            }
            l->addLayout(gm);
        }
    }
    if (ferr == QLatin1String("regua") && m_motor->tela()) {
        Liga *b = new Liga(T("Grudar o traço nas réguas"), QString(), 230);
        b->setLigado(estado()->grudar());
        connect(b, &Liga::clicked, this, [this] { roda(QStringLiteral("grudar")); });
        l->addWidget(b);
        temAjuste = true;
        const QStringList nomes = m_motor->reguasDaPagina();
        l->addSpacing(8);
        if (nomes.isEmpty()) l->addWidget(new Rotulo(T("Nenhuma régua nesta página ainda."), texto(12.5), 230, Rotulo::Fraca));
        else l->addWidget(new Rotulo(T("Réguas nesta página"), texto(13.5, true), 230));
        for (int i = 0; i < nomes.size(); i++) {
            QHBoxLayout *hr = new QHBoxLayout;
            hr->setContentsMargins(0, 4, 0, 0);
            hr->addWidget(new Rotulo(nomes[i], texto(13.5)), 1, Qt::AlignVCenter);
            Botao *x = new Botao(Botao::Relevo, T("Apagar"));
            x->setTamanhoDoTexto(13);
            x->setAlturaMinima(26);
            connect(x, &Botao::clicked, this, [this, i] { m_motor->apagaRegua(i); refazAjustes(); });
            hr->addWidget(x);
            l->addLayout(hr);
        }
    }
    l->addStretch(1);
    m_props->setConteudo(w);
    m_ajRotuloProps->setVisible(temAjuste);
    m_props->setVisible(temAjuste);
    arrumaAjustes();
    if (escolhido) {
        m_tipos->verticalScrollBar()->setValue(rola);
        QPointer<Botao> e(escolhido);
        QTimer::singleShot(0, this, [this, e] { if (e) m_tipos->ensureWidgetVisible(e, 0, 20); });
    }

    const QString sobre = tipo.value(QLatin1String("sobre")).toString();
    m_dica->setTexto(F.value(QLatin1String("nome")).toString() + QStringLiteral(": ")
                     + (pincel ? T("arraste para desenhar · Shift muda o tamanho · Alt pega a cor · Espaço move a página") : sobre.isEmpty() ? F.value(QLatin1String("sobre")).toString() : sobre));
}

void AtritoJanela::arrumaAjustes()
{
    // a lista de tipos usa o espaço de que precisa e os ajustes ficam com o resto
    const int W = m_ajustes->width() - 2, H = m_ajustes->height() - 1;
    const int topo = m_ajTopo->property("alto").toInt();
    m_ajTopo->setGeometry(1, 1, W, topo);
    int y = 1 + topo + 1;
    const bool comTipos = m_ajRotuloTipo->isVisibleTo(m_ajustes), comProps = m_ajRotuloProps->isVisibleTo(m_ajustes);
    if (comTipos) {
        m_ajRotuloTipo->move(11, y + 8);
        y += 8 + m_ajRotuloTipo->height() + 4;
        const int natural = m_tipos->property("natural").toInt(), sobra = H - y - (comProps ? 30 + 130 : 8);
        const int h = qMin(natural, qMax(92, sobra));
        m_tipos->setGeometry(9, y, W - 16, h);
        y += h;
    }
    if (comProps) {
        m_ajRotuloProps->move(11, y + 8);
        y += 8 + m_ajRotuloProps->height() + 4;
        m_props->setGeometry(1, y, W, H - y);
    }
}

void AtritoJanela::atualizaValor(const QString &k)
{
    QWidget *w = m_controles.value(k);
    if (Faixa *f = qobject_cast<Faixa *>(w)) f->setValor(estado()->inteiro(k));
    if (Liga *l = qobject_cast<Liga *>(w)) l->setLigado(estado()->ligado(k));
    if (k == QLatin1String("tam")) {
        for (auto it = m_controles.begin(); it != m_controles.end(); ++it) {
            if (it.key().startsWith(QLatin1String("tam-"))) static_cast<Botao *>(it.value())->setLigado(it.key().mid(4).toInt() == estado()->inteiro(k));
        }
    }
}

void AtritoJanela::refazComandos()
{
    esvazia(m_comandos);
    QHBoxLayout *l = new QHBoxLayout(m_comandos);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(4);
    const bool hq = estado()->abaAtual() == QLatin1String("quadrinhos");
    const QStringList ids = hq ? QStringList{T("desfazer"), T("refazer"), T("|"), T("espelhar"), T("ajustar"), T("|"), T("grudar"), T("roteiro"), T("png")}
                               : QStringList{T("desfazer"), T("refazer"), T("|"), T("espelhar"), T("ajustar"), T("|"), T("grudar"), T("png")};
    static const QHash<QString, QString> curto = {{T("espelhar"), T("Espelhar")}, {T("ajustar"), T("Ver tudo")}, {T("grudar"), T("Grudar na régua")}, {T("roteiro"), T("Falas")}, {T("png"), T("Exportar")}};
    for (const QString &id : ids) {
        if (id == QLatin1String("|")) {
            class Sep : public QWidget { public: Sep() { setFixedSize(9, 34); } protected: void paintEvent(QPaintEvent *) override { QPainter(this).fillRect(QRect(4, 0, 1, 34), cores().fio); } };
            l->addWidget(new Sep);
            continue;
        }
        const AtritoComando c = m_cmd.value(id);
        Botao *b = new Botao(Botao::Comando, curto.value(id, c.nome), c.icone);
        b->setLigado(c.ligado && c.ligado());
        b->setDica(QString(c.nome).remove(QChar(0x2026)), c.tecla, QString());
        connect(b, &Botao::clicked, this, [this, id] { roda(id); });
        l->addWidget(b);
    }
    for (Botao *a : m_abas) a->setLigado(a->objectName() == QStringLiteral("aba-") + estado()->abaAtual());
}

void AtritoJanela::refazDireita()
{
    const QString aba = estado()->abaAtual();
    auto mostra = [](const char *k) { return KisConfig(true).readEntry<bool>(QStringLiteral("AtritoPainel-") + QLatin1String(k), true); };
    class Fundo : public QWidget { protected: void paintEvent(QPaintEvent *) override {} };
    QWidget *w = new Fundo;
    QVBoxLayout *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);
    auto painel = [&](const QString &id, const QString &nome, QWidget *miolo, bool estica, bool fechadoDeFabrica = false) {
        Painel *p = new Painel(nome);
        p->miolo()->addWidget(miolo);
        const QString chave = QStringLiteral("AtritoFechado-") + id;
        p->setSizePolicy(QSizePolicy::Preferred, estica ? QSizePolicy::Expanding : QSizePolicy::Fixed);
        p->setFechado(KisConfig(true).readEntry<bool>(chave, fechadoDeFabrica));
        connect(p, &Painel::mudou, this, [chave](bool f) { KisConfig(false).writeEntry<bool>(chave, f); });
        if (estica) connect(p, &Painel::mudou, p, [p](bool f) { p->setSizePolicy(QSizePolicy::Preferred, f ? QSizePolicy::Fixed : QSizePolicy::Expanding); });
        l->addWidget(p, estica ? 1 : 0);
    };
    if (aba == QLatin1String("quadrinhos")) {
        if (mostra("cor")) painel(T("tons"), T("Tons"), new AtritoPainelCor(m_motor, true), false);
        if (mostra("ret")) painel(T("ret"), T("Retículas prontas"), new AtritoReticulas, false);
    } else {
        if (mostra("cor")) painel(T("cor"), T("Cor"), new AtritoPainelCor(m_motor, false), false);
        if (aba == QLatin1String("pintura") && mostra("mix")) {
            QWidget *q = new QWidget;
            QVBoxLayout *lq = new QVBoxLayout(q);
            lq->setContentsMargins(8, 8, 8, 8);
            lq->setSpacing(5);
            AtritoMisturador *mix = new AtritoMisturador(m_motor);
            m_mistura = mix;
            lq->addWidget(mix);
            QHBoxLayout *hf = new QHBoxLayout;
            hf->setSpacing(10);
            Faixa *fo = new Faixa(T("Opacidade"), 5, 100, T("%"), 1, QString(), 120), *ff = new Faixa(T("Mistura"), 0, 100, T("%"), 1, QString(), 120);
            fo->setToolTip(T("Quanta tinta cada passada deixa"));
            ff->setToolTip(T("Força da mistura: quanto a tinta puxa a cor que já está embaixo"));
            fo->setValor(AtritoMisturador::opacidade());
            ff->setValor(AtritoMisturador::forca());
            connect(fo, &Faixa::mudou, mix, [](int v) { AtritoMisturador::setOpacidade(v); });
            connect(ff, &Faixa::mudou, mix, [](int v) { AtritoMisturador::setForca(v); });
            hf->addWidget(fo);
            hf->addWidget(ff);
            lq->addLayout(hf);
            QHBoxLayout *hb = new QHBoxLayout;
            hb->setSpacing(4);
            Botao *a = new Botao(Botao::Relevo, T("Misturar")), *b = new Botao(Botao::Relevo, T("Pegar cor")), *c = new Botao(Botao::Relevo, T("Limpar")), *z = new Botao(Botao::Relevo, T("Desfazer"));
            hb->setSpacing(3);
            for (Botao *x : {a, b, z, c}) { x->setTamanhoDoTexto(12); x->setLargura(x == a ? 67 : x == b ? 63 : x == z ? 60 : 51); hb->addWidget(x); }
            a->setLampada(false);
            z->setEnabled(AtritoMisturador::temVolta());
            connect(z, &Botao::clicked, mix, &AtritoMisturador::desfaz);
            connect(mix, &AtritoMisturador::mudouVolta, z, [z] { z->setEnabled(AtritoMisturador::temVolta()); });
            a->setLigado(true);
            connect(a, &Botao::clicked, mix, [=] { mix->setPega(false); a->setLigado(true); b->setLigado(false); });
            connect(b, &Botao::clicked, mix, [=] { mix->setPega(true); a->setLigado(false); b->setLigado(true); });
            connect(c, &Botao::clicked, mix, &AtritoMisturador::limpa);
            lq->addLayout(hb);
            painel(T("mix"), T("Misturador"), q, false);
        }
        if (aba == QLatin1String("ilustracao") && mostra("ref")) painel(T("ref"), T("Referência"), new AtritoReferencia, false, height() < 820);
    }
    if (mostra("camadas")) painel(T("camadas"), T("Camadas"), new AtritoPainelCamadas(m_motor), true);
    l->addStretch(0);
    m_direita->setConteudo(w);
    m_tira->setVisible(aba == QLatin1String("quadrinhos"));
}

void AtritoJanela::mudouDocumento()
{
    KisDocument *d = m_motor->documento();
    static_cast<AtritoTituloDoDesenho *>(m_titulo)->setNome(nomeDoArquivo(d));
    m_info->setTexto(d ? m_motor->medida() : QString());
    if (d) {
        connect(d, SIGNAL(modified(bool)), this, SLOT(mudouNome()), Qt::UniqueConnection);
        connect(d, SIGNAL(sigPathChanged(QString)), this, SLOT(mudouNome()), Qt::UniqueConnection);
        // uma página de quadrinho aberta do disco já cai na aba certa
        if (!d->property("atritoVisto").toBool()) {
            d->setProperty("atritoVisto", true);
            QTimer::singleShot(250, m_motor, &AtritoMotor::ajustaNaTela);
            if (!d->path().isEmpty() && estado()->abaAtual() != QLatin1String("quadrinhos") && !AtritoPagina::quadros(d->image()).isEmpty()) {
                QTimer::singleShot(0, this, [] { estado()->setAba(QStringLiteral("quadrinhos")); });
            }
        }
        fechaInicio();
    } else {
        abreInicio();
    }
    posicionaSoltos();
}

void AtritoJanela::mudouNome() { static_cast<AtritoTituloDoDesenho *>(m_titulo)->setNome(nomeDoArquivo(m_motor->documento())); }

void AtritoJanela::mudouVistaDaPagina()
{
    if (!m_zoom) {
        QHBoxLayout *l = new QHBoxLayout(m_vista);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(3);
        auto b = [&](const QString &t, const QString &cmd, int largura) {
            Botao *x = new Botao(Botao::Relevo, t);
            x->setTamanhoDoTexto(13);
            x->setAlturaMinima(28);
            if (largura) x->setLargura(largura);
            connect(x, &Botao::clicked, this, [this, cmd] { roda(cmd); });
            l->addWidget(x);
            return x;
        };
        b(QString(QChar(0x2212)), T("menos"), 28);
        m_zoom = b(QStringLiteral("100%"), T("ajustar"), 62);
        b(QStringLiteral("+"), T("mais"), 28);
        m_giro = b(T("desvirar"), T("reto"), 0);
    }
    m_zoom->mudaTexto(QStringLiteral("%1%").arg(qRound(m_motor->zoom() * 100)));
    const int giro = qRound(m_motor->rotacao());
    m_giro->mudaTexto((m_motor->espelhada() ? T("Espelhada") : QStringLiteral("%1°").arg(giro)) + T(" · desvirar"));
    m_giro->setVisible(giro || m_motor->espelhada());
    posicionaSoltos();
}

void AtritoJanela::posicionaSoltos()
{
    const bool doc = m_motor->documento();
    m_vista->setVisible(doc);
    m_vista->adjustSize();
    m_vista->move(8, m_palco->height() - m_vista->height() - 8);
    m_vista->raise();
    const bool transf = doc && estado()->ferr() == QLatin1String("objeto") && estado()->tipo() == QLatin1String("transf");
    m_flutua->setVisible(transf);
    if (transf) {
        m_flutua->adjustSize();
        m_flutua->move((m_palco->width() - m_flutua->width()) / 2, 10);
        m_flutua->raise();
    }
    const bool sel = doc && !transf && m_motor->vm()->selection() && !m_motor->vm()->selection()->selectedExactRect().isEmpty();
    m_selecao->setVisible(sel);
    if (sel) {
        m_selecao->adjustSize();
        m_selecao->move((m_palco->width() - m_selecao->width()) / 2, 10);
        m_selecao->raise();
    }
    if (m_aviso) m_aviso->raise();
}

bool AtritoJanela::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::ShortcutOverride && tecla(o, static_cast<QKeyEvent *>(e))) {
        e->accept();
        m_engole = static_cast<QKeyEvent *>(e)->key();
        return true;
    }
    if (e->type() == QEvent::KeyPress && m_engole && static_cast<QKeyEvent *>(e)->key() == m_engole) {
        m_engole = 0;
        return true;
    }
    if (o == m_ajustes && e->type() == QEvent::Resize) arrumaAjustes();
    if (o == m_palco && e->type() == QEvent::Resize) {
        posicionaSoltos();
        QTimer::singleShot(60, m_motor, &AtritoMotor::reajusta);
    }
    if (o == m_folha && e->type() == QEvent::MouseButtonPress) { fechaFolha(); return true; }
    if (m_folha && e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) { fechaFolha(); return true; }
    return QWidget::eventFilter(o, e);
}

void AtritoJanela::resizeEvent(QResizeEvent *)
{
    if (m_folha) m_folha->setGeometry(rect());
    if (m_aviso && m_aviso->isVisible()) m_aviso->move((width() - m_aviso->width()) / 2, height() - m_aviso->height() - 44);
}

void AtritoJanela::avisa(const QString &t)
{
    m_aviso->setText(QStringLiteral("<span style=\"color:#EDFF00;font-size:12px\">&#9632;</span>&nbsp;&nbsp;%1").arg(t.toHtmlEscaped()));
    m_aviso->adjustSize();
    m_aviso->move((width() - m_aviso->width()) / 2, height() - m_aviso->height() - 44);
    m_aviso->raise();
    m_aviso->show();
    m_tAviso->start(2600 + t.size() * 25);
}

bool AtritoJanela::noInicio() const { return m_pilha->currentWidget() == m_inicio; }

void AtritoJanela::abreInicio()
{
    if (m_motor->documento()) m_inicio->setAba(estado()->abaAtual());
    m_inicio->refaz();
    m_pilha->setCurrentWidget(m_inicio);
}

void AtritoJanela::fechaInicio()
{
    if (!noInicio() || !m_motor->documento()) return;
    m_pilha->setCurrentWidget(m_trabalho);
    m_tira->refaz();
    QTimer::singleShot(30, this, &AtritoJanela::posicionaSoltos);
}

void AtritoJanela::setSoTela(bool v)
{
    m_soTela = v;
    m_ajustes->setVisible(!v);
    m_direita->setVisible(!v);
}

//-------------------------------------------------------------- folhas (janelas por cima)

QWidget *AtritoJanela::abreFolha(const QString &titulo, QWidget *conteudo, int largura, QWidget *rodape)
{
    fechaFolha();
    class Fundo : public QWidget {
    public:
        explicit Fundo(QWidget *p) : QWidget(p) {}
    protected:
        void paintEvent(QPaintEvent *) override { QPainter(this).fillRect(rect(), QColor(0, 0, 0, property("claro").toBool() ? 0 : 115)); }
    };
    Fundo *fundo = new Fundo(this);
    fundo->setGeometry(rect());
    fundo->installEventFilter(this);
    QVBoxLayout *l = new QVBoxLayout(fundo);
    l->setContentsMargins(16, qMin(80, height() * 9 / 100), 16, 16);
    AtritoCaixaFlutuante *cartao = new AtritoCaixaFlutuante(fundo);
    cartao->setFixedWidth(qMin(largura, width() - 32) + 5);
    QVBoxLayout *c = new QVBoxLayout(cartao);
    c->setContentsMargins(1, 1, 4, 4);
    c->setSpacing(0);
    /// barra de título: clicar no x (ou em qualquer lugar dela) fecha
    class Barrinha : public QAbstractButton {
    public:
        explicit Barrinha(const QString &t) { setText(t); setFixedHeight(33); setCursor(Qt::PointingHandCursor); setFocusPolicy(Qt::NoFocus); }
    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter p(this);
            p.fillRect(rect(), cores().titulo);
            p.fillRect(QRect(0, height() - 1, width(), 1), cores().linha);
            p.setPen(Qt::white);
            const QFont f = boldonse(11.5);
            p.setFont(f);
            p.drawText(QPointF(11, 16 + QFontMetricsF(f).capHeight() / 2), text());
            pintaIcone(p, QStringLiteral("fechar"), QRectF(width() - 26, 9, 14, 14), Qt::white, Qt::white);
        }
    };
    Barrinha *barra = new Barrinha(titulo);
    connect(barra, &QAbstractButton::clicked, this, &AtritoJanela::fechaFolha);
    c->addWidget(barra);
    c->addWidget(conteudo);
    if (rodape) c->addWidget(rodape);
    l->addWidget(cartao, 0, Qt::AlignHCenter | Qt::AlignTop);
    l->addStretch(1);
    m_folha = fundo;
    fundo->show();
    fundo->raise();
    // clicar dentro do cartão não fecha
    cartao->setAttribute(Qt::WA_NoMousePropagation);
    fundo->setFocus();
    return fundo;
}

int AtritoJanela::perguntaSalvar(KisDocument *doc)
{
    static bool perguntando = false;
    if (perguntando) return QMessageBox::Cancel;
    QScopedValueRollback<bool> guarda(perguntando, true);
    if (doc != m_motor->documento()) m_motor->mostra(doc);
    QString nome = nomeDoArquivo(doc);
    if (nome.endsWith(QLatin1String(" *"))) nome.chop(2);

    int resposta = QMessageBox::Cancel;
    QEventLoop espera;
    QWidget *w = new QWidget;
    QVBoxLayout *l = new QVBoxLayout(w);
    l->setContentsMargins(16, 16, 16, 16);
    l->setSpacing(16);
    l->addWidget(new Rotulo(QStringLiteral("\"%1\" tem mudanças que ainda não foram salvas.").arg(nome), texto(15), 428));
    QHBoxLayout *h = new QHBoxLayout;
    h->setSpacing(6);
    h->addStretch(1);
    auto botao = [&](const QString &t, bool forte, int r) {
        Botao *b = new Botao(forte ? Botao::Forte : Botao::Relevo, t);
        connect(b, &Botao::clicked, &espera, [this, r, &resposta] { resposta = r; fechaFolha(); });
        h->addWidget(b);
    };
    botao(T("Voltar ao desenho"), false, QMessageBox::Cancel);
    botao(T("Fechar sem salvar"), false, QMessageBox::No);
    botao(T("Salvar"), true, QMessageBox::Yes);
    l->addLayout(h);
    QWidget *f = abreFolha(T("Salvar antes de fechar?"), w, 460);
    aoFecharFolha = [&espera] { espera.quit(); };
    connect(f, &QObject::destroyed, &espera, &QEventLoop::quit);
    espera.exec();
    return resposta;
}

void AtritoJanela::fechaFolha()
{
    if (!m_folha) return;
    QWidget *f = m_folha;
    m_folha = nullptr;
    f->hide();
    f->deleteLater();
    const auto fim = aoFecharFolha;
    aoFecharFolha = {};
    if (fim) fim();
    if (KisCanvas2 *c = m_motor->tela()) c->canvasWidget()->setFocus();
}

static QString limpo(const QString &s)
{
    QString r;
    for (const QChar c : s.toLower().normalized(QString::NormalizationForm_D)) if (c.category() != QChar::Mark_NonSpacing) r += c;
    return r;
}

/// O que o mouse, a caneta e as teclas seguradas fazem em cima da página
struct Gesto { const char *nome, *como, *busca; };
static const Gesto GESTOS[] = {
    {"Mover a página", "Espaço + arrastar", "pan navegar"},
    {"Aproximar e afastar", "Rolar o mouse", "zoom roda ctrl control"},
    {"Aproximar e afastar", "Ctrl + rolar", "zoom roda mouse"},
    {"Girar a página", "Shift + Espaço + arrastar", "rotacionar"},
    {"Pegar uma cor da página", "Alt + clicar", "conta-gotas contagotas"},
    {"Mover o desenho da camada", "Ctrl + arrastar", "conta-gotas contagotas"},
    {"Mudar o tamanho do pincel", "Shift + arrastar", "espessura"},
    {"Menu rápido do pincel", "Botão direito", "tamanho opacidade cor"},
};

struct Achado { QString nome, onde, icone, tecla, busca; std::function<void()> faz; int nota {0}; };

/// A lista de resultados da busca
class AtritoResultados : public QWidget
{
public:
    QList<Achado> itens;
    int sel {0};
    std::function<void(int)> usa;
    void setItens(const QList<Achado> &l) { itens = l; sel = 0; setFixedHeight(qMax(1, int(l.size())) * 46); update(); }
    AtritoResultados() { setMouseTracking(true); setCursor(Qt::PointingHandCursor); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const Cores &c = cores();
        if (itens.isEmpty()) {
            p.setPen(c.tinta);
            return pintaTexto(p, texto(15), QRect(14, 13, width() - 28, 30), QString::fromUtf8("Nada com esse nome. Tente outra palavra."));
        }
        for (int i = 0; i < itens.size(); i++) {
            const QRect r(0, i * 46, width(), 46);
            const bool on = i == sel;
            if (on) p.fillRect(r, preto());
            const QColor tinta = on ? QColor(Qt::white) : c.tinta;
            if (!itens[i].icone.isEmpty()) pintaIcone(p, itens[i].icone, QRectF(12, r.y() + 13, 20, 20), tinta, on ? preto() : c.ifundo);
            p.setPen(tinta);
            pintaTexto(p, texto(15), QRect(48, r.y() + 5, width() - 150, 19), itens[i].nome);
            p.setOpacity(.78);
            pintaTexto(p, texto(13), QRect(48, r.y() + 24, width() - 150, 17), itens[i].onde);
            pintaTexto(p, texto(13), QRect(width() - 112, r.y() + 14, 100, 17), itens[i].tecla, Qt::AlignRight);
            p.setOpacity(1);
            p.fillRect(QRect(0, r.bottom(), width(), 1), c.fio);
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override { const int i = e->pos().y() / 46; if (i != sel && i < itens.size()) { sel = i; update(); } }
    void mouseReleaseEvent(QMouseEvent *e) override { const int i = e->pos().y() / 46; if (i >= 0 && i < itens.size() && usa) usa(i); }
};

void AtritoJanela::abreBusca()
{
    QList<Achado> tudo;
    QSet<QString> doMotor;
    for (const auto &m : m_menus) for (const QString &id : m.second) {
        if (id.startsWith(QLatin1Char('#'))) continue;
        const AtritoComando c = m_cmd.value(id);
        if (!c.motor.isEmpty()) doMotor << c.motor;
        if (m.first == T("Régua") && id != QLatin1String("grudar") && id != QLatin1String("vreguas") && id != QLatin1String("rlimpa")) continue;
        tudo << Achado{c.nome, T("Menu ") + m.first, c.icone, c.tecla, c.busca, [this, id] { roda(id); }};
    }
    const QJsonObject sin = AtritoEstado::dados().value(QLatin1String("busca")).toObject();
    for (const QJsonValue &v : AtritoEstado::dados().value(QLatin1String("ferramentas")).toArray()) {
        const QJsonObject f = v.toObject();
        const QString id = f.value(QLatin1String("id")).toString();
        for (const QJsonValue &t : f.value(QLatin1String("tipos")).toArray()) {
            const QJsonObject o = t.toObject();
            const QString tid = o.value(QLatin1String("id")).toString();
            tudo << Achado{o.value(QLatin1String("nome")).toString(), T("Ferramenta ") + f.value(QLatin1String("nome")).toString(), id, f.value(QLatin1String("tecla")).toString(),
                           sin.value(id).toString() + QLatin1Char(' ') + o.value(QLatin1String("sobre")).toString(), [id, tid] { estado()->escolhe(id, tid); }};
        }
    }
    for (const Gesto &g : GESTOS) tudo << Achado{T(g.nome), T("Gesto na página"), QString(), T(g.como), T(g.busca) + T(" segurar tecla atalho"), [this] { abreAtalhos(); }, 2};
    // o resto do motor continua ao alcance por aqui, sem ocupar a tela
    for (QAction *a : m_mw->actionCollection()->actions()) {
        const QString nome = QString(a->text()).remove(QLatin1Char('&'));
        const QString id = a->objectName();
        if (nome.isEmpty() || doMotor.contains(id) || a->menu() || id.contains(QLatin1String("frame")) || id.contains(QLatin1String("anim")) || id.contains(QLatin1String("column"))) continue;
        const bool filtro = id.startsWith(QLatin1String("krita_filter_"));
        tudo << Achado{nome, filtro ? T("Filtro") : T("Mais comandos"), QString(), a->shortcut().toString(), filtro ? T("filtro efeito") : QString(), [a] { a->trigger(); }};
    }
    for (QDockWidget *d : m_mw->dockWidgets()) {
        const QString nome = d->windowTitle();
        if (nome.isEmpty() || nome.contains(QLatin1String("nima"))) continue;
        tudo << Achado{nome, T("Painel avançado, em janela solta"), QString(), QString(), T("painel docker"), [d] { d->setFloating(true); d->show(); d->raise(); }};
    }

    QWidget *w = new QWidget;
    QVBoxLayout *l = new QVBoxLayout(w);
    l->setContentsMargins(14, 14, 14, 14);
    l->setSpacing(11);
    QLineEdit *q = new QLineEdit;
    q->setFont(texto(16));
    q->setMinimumHeight(40);
    q->setPlaceholderText(T("Escreva o que você quer fazer: perspectiva, balão, travar…"));
    l->addWidget(q);
    Rolagem *r = new Rolagem(true);
    r->setFixedHeight(qBound(180, height() * 48 / 100, 480));
    AtritoResultados *res = new AtritoResultados;
    r->setConteudo(res);
    l->addWidget(r);
    auto procura = [tudo, res, r](const QString &t) {
        const QStringList pal = limpo(t).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        QList<Achado> o;
        // sem nada com a palavra exata, vale o começo dela: "desfocar" acha "Desfoque"
        for (int curto : {0, 5, 4}) {
        if (!o.isEmpty()) break;
        for (Achado a : tudo) {
            const QString n = limpo(a.nome), resto = limpo(a.onde + QLatin1Char(' ') + a.busca + QLatin1Char(' ') + a.tecla + (a.tecla.contains(QLatin1String("Ctrl")) ? T(" control") : QString()));
            bool ok = true;
            for (const QString &inteira : pal) {
                const QString p = curto ? inteira.left(curto) : inteira;
                if (n.startsWith(p)) a.nota += 5;
                else if (n.contains(p)) a.nota += 3;
                else if (resto.contains(p)) a.nota += 1;
                else { ok = false; break; }
            }
            if (!ok) continue;
            if (a.onde == T("Mais comandos") || a.onde.startsWith(T("Painel av"))) a.nota -= 2;
            o << a;
        }
        }
        std::stable_sort(o.begin(), o.end(), [](const Achado &a, const Achado &b) { return a.nota > b.nota; });
        res->setItens(o.mid(0, 60));
        r->verticalScrollBar()->setValue(0);
    };
    res->usa = [this, res](int i) { const auto f = res->itens.value(i).faz; fechaFolha(); if (f) QTimer::singleShot(0, this, f); };
    connect(q, &QLineEdit::textChanged, res, procura);
    connect(q, &QLineEdit::returnPressed, res, [res] { if (!res->itens.isEmpty()) res->usa(res->sel); });
    /// setas andam pela lista sem sair do campo
    class Setas : public QObject {
    public:
        AtritoResultados *res; Rolagem *r;
        Setas(QObject *p, AtritoResultados *a, Rolagem *b) : QObject(p), res(a), r(b) {}
        bool eventFilter(QObject *, QEvent *e) override
        {
            if (e->type() != QEvent::KeyPress) return false;
            const int k = static_cast<QKeyEvent *>(e)->key();
            if (k != Qt::Key_Down && k != Qt::Key_Up) return false;
            res->sel = qBound(0, res->sel + (k == Qt::Key_Down ? 1 : -1), int(res->itens.size()) - 1);
            res->update();
            r->ensureVisible(10, res->sel * 46 + 23, 0, 30);
            return true;
        }
    };
    q->installEventFilter(new Setas(q, res, r));
    q->installEventFilter(this);
    procura(QString());
    abreFolha(T("Buscar um comando ou ferramenta"), w, 620);
    q->setFocus();
}

void AtritoJanela::abreAtalhos()
{
    class Tecla : public QWidget {
    public:
        explicit Tecla(const QString &t) : m_t(t) { setFixedSize(qMax(32, qCeil(QFontMetricsF(texto(14)).horizontalAdvance(t)) + 16), 20); }
    protected:
        void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), cores().linha); p.fillRect(rect().adjusted(1, 1, -1, -1), cores().poco); p.setPen(cores().tinta); pintaTexto(p, texto(14), rect().adjusted(0, 1, 0, 0), m_t, Qt::AlignHCenter); }
    private:
        QString m_t;
    };
    auto tabela = [](QGridLayout *g, const QString &titulo, const QList<QPair<QString, QString>> &linhas) {
        int r = g->rowCount();
        g->addWidget(new Rotulo(titulo, texto(15, true)), r++, 0, 1, 2);
        for (const auto &x : linhas) {
            g->addWidget(new Rotulo(x.first, texto(15)), r, 0);
            g->addWidget(new Tecla(x.second), r++, 1, Qt::AlignRight);
        }
    };
    QWidget *w = new QWidget;
    QHBoxLayout *l = new QHBoxLayout(w);
    l->setContentsMargins(14, 14, 14, 16);
    l->setSpacing(34);
    QGridLayout *a = new QGridLayout, *b = new QGridLayout;
    for (QGridLayout *g : {a, b}) { g->setVerticalSpacing(5); g->setColumnStretch(0, 1); l->addLayout(g, 1); l->setAlignment(g, Qt::AlignTop); }
    QList<QPair<QString, QString>> f, c;
    for (const QJsonValue &v : AtritoEstado::dados().value(QLatin1String("ferramentas")).toArray()) f << qMakePair(v.toObject().value(QLatin1String("nome")).toString(), v.toObject().value(QLatin1String("tecla")).toString());
    tabela(a, T("Ferramentas"), f);
    QList<QPair<QString, QString>> gestos;
    for (const Gesto &x : GESTOS) gestos << qMakePair(T(x.nome), T(x.como));
    gestos << qMakePair(T("Pincel menor ou maior"), T("[  ]")) << qMakePair(T("Trocar as duas cores"), T("X"));
    tabela(b, T("Em cima da página"), gestos);
    for (const char *i : {"desfazer", "refazer", "buscar", "novo", "cnova", "crec", "transformar", "snada", "ajustar", "espelhar", "cheia"}) c << qMakePair(m_cmd.value(T(i)).nome, m_cmd.value(T(i)).tecla);
    tabela(b, T("Comandos"), c);
    abreFolha(T("Atalhos e gestos"), w, 880);
}

void AtritoJanela::abrePaginas()
{
    KisConfig cfg(true);
    const int largura = qMin(width() - 48, 1700);
    AtritoMesa *mesa = new AtritoMesa(m_motor);
    QWidget *w = new QWidget;
    QVBoxLayout *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    QHBoxLayout *h = new QHBoxLayout;
    h->setContentsMargins(14, 10, 14, 10);
    h->setSpacing(6);
    h->addWidget(new Rotulo(T("Clique para abrir a página. Arraste para mudar a ordem."), texto(14)), 1, Qt::AlignVCenter);
    Liga *capa = new Liga(T("Página 1 sozinha, como capa"), QString(), 230);
    capa->setLigado(cfg.readEntry<bool>(QStringLiteral("AtritoMesaCapa"), true));
    h->addWidget(capa);
    Rolagem *r = new Rolagem(true);
    const int altura = qMax(240, height() * 74 / 100);
    r->setFixedHeight(altura);
    auto tamanho = [mesa, h, altura, this](const QString &t, double k) {
        Botao *b = new Botao(Botao::Relevo, t);
        b->setLargura(32);
        connect(b, &Botao::clicked, mesa, [mesa, k] { mesa->setAlturaDaPagina(qRound(mesa->alturaDaPagina() * k)); KisConfig(false).writeEntry<int>(QStringLiteral("AtritoMesaAltura"), mesa->alturaDaPagina()); });
        h->addWidget(b);
    };
    tamanho(QString(QChar(0x2212)), 1 / 1.25);
    tamanho(QStringLiteral("+"), 1.25);
    l->addLayout(h);
    r->setConteudo(mesa);
    l->addWidget(r);
    mesa->setCapa(capa->ligado());
    mesa->setAlturaDaPagina(cfg.readEntry<int>(QStringLiteral("AtritoMesaAltura"), qMin(440, altura - 70)));
    connect(capa, &Liga::clicked, mesa, [mesa, capa] { capa->setLigado(!capa->ligado()); mesa->setCapa(capa->ligado()); KisConfig(false).writeEntry<bool>(QStringLiteral("AtritoMesaCapa"), capa->ligado()); });
    connect(mesa, &AtritoMesa::mudouOrdem, m_tira, &AtritoTira::refaz);
    connect(mesa, &AtritoMesa::escolheu, this, [this](int i) {
        KisDocument *d = AtritoTira::paginas(m_motor).value(i);
        fechaFolha();
        if (d) m_motor->mostra(d);
    }, Qt::QueuedConnection);
    abreFolha(T("Todas as páginas"), w, largura);
}

void AtritoJanela::abreFalas()
{
    struct Fala { QPointer<KisView> v; AtritoPagina::Balao b; QPlainTextEdit *e; };
    auto falas = QSharedPointer<QList<Fala>>::create();
    QWidget *w = new QWidget;
    QVBoxLayout *l = new QVBoxLayout(w);
    l->setContentsMargins(14, 14, 14, 14);
    l->setSpacing(10);
    l->addWidget(new Rotulo(T("Todas as falas num lugar só. O que você muda aqui muda no balão."), texto(14), 800));
    QWidget *dentro = new QWidget;
    QGridLayout *g = new QGridLayout(dentro);
    g->setContentsMargins(0, 0, 8, 0);
    g->setSpacing(10);
    static const QHash<QString, QString> nomes = {{T("oval"), T("Fala")}, {T("pensa"), T("Pensamento")}, {T("grito"), T("Grito")}, {T("sussurro"), T("Sussurro")}, {T("ret"), T("Rádio")},
                                                  {T("caixa"), T("Narração")}, {T("livre"), T("Texto")}, {T("ono"), T("Onomatopeia")}};
    int pagina = 0, linha = 0;
    for (KisDocument *d : AtritoTira::paginas(m_motor)) {
        pagina++;
        KisView *v = nullptr;
        for (QPointer<KisView> x : KisPart::instance()->views()) if (x && x->document() == d && x->mainWindow() == m_mw) v = x;
        QList<AtritoPagina::Balao> bs = AtritoPagina::baloes(d->image());
        // na ordem de leitura: de cima para baixo, da esquerda para a direita
        std::sort(bs.begin(), bs.end(), [](const AtritoPagina::Balao &a, const AtritoPagina::Balao &b) { return qAbs(a.y - b.y) > (a.h + b.h) / 4 ? a.y < b.y : a.x < b.x; });
        for (const AtritoPagina::Balao &b : bs) {
            QPlainTextEdit *e = new QPlainTextEdit(b.texto);
            e->setFont(texto(16));
            e->setFixedHeight(56);
            e->setTabChangesFocus(true);
            g->addWidget(new Rotulo(T("Página %1\n%2").arg(pagina).arg(nomes.value(b.tipo)), texto(14), 96), linha, 0, Qt::AlignTop);
            g->addWidget(e, linha++, 1);
            falas->append(Fala{v, b, e});
        }
    }
    if (falas->isEmpty()) g->addWidget(new Rotulo(T("Ainda não há balões. Escolha a ferramenta Balão e arraste na página."), texto(15), 780), 0, 0, 1, 2);
    g->setRowStretch(linha + 1, 1);
    Rolagem *r = new Rolagem;
    r->setConteudo(dentro);
    r->setFixedHeight(qBound(60, dentro->sizeHint().height() + 6, height() * 55 / 100));
    l->addWidget(r);
    QWidget *pe = new QWidget;
    QHBoxLayout *lp = new QHBoxLayout(pe);
    lp->setContentsMargins(14, 10, 14, 10);
    lp->addStretch(1);
    Botao *ok = new Botao(Botao::Forte, T("Pronto"));
    ok->setAlturaMinima(36);
    connect(ok, &Botao::clicked, this, &AtritoJanela::fechaFolha);
    lp->addWidget(ok);
    // os textos são lidos antes de a folha sumir
    auto textos = QSharedPointer<QStringList>::create();
    for (const Fala &f : *falas) {
        textos->append(f.b.texto);
        const int i = textos->size() - 1;
        QPlainTextEdit *e = f.e;
        connect(e, &QPlainTextEdit::textChanged, this, [textos, i, e] { (*textos)[i] = e->toPlainText(); });
    }
    abreFolha(T("Falas da história"), w, 840, pe);
    aoFecharFolha = [falas, textos] {
        for (int i = 0; i < falas->size(); i++) {
            AtritoPagina::Balao b = falas->at(i).b;
            if (!falas->at(i).v || textos->at(i) == b.texto) continue;
            b.texto = textos->at(i);
            if (b.solto()) AtritoPagina::medeSolto(b);
            AtritoPagina::poeBalao(falas->at(i).v, b, T("Falas"));
        }
    };
}
