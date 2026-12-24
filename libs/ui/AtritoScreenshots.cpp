/*
 * Atrito Illustra: prints automáticos para conferir o visual no build.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoScreenshots.h"

#include "KisMainWindow.h"
#include "KisView.h"
#include "atrito/AtritoEstado.h"
#include "atrito/AtritoJanela.h"
#include "atrito/AtritoMotor.h"
#include "atrito/AtritoPagina.h"
#include "kis_image.h"

#include <KLocalizedString>
#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFontInfo>
#include <QPixmap>
#include <QScreen>
#include <QTextStream>
#include <QTimer>

void AtritoScreenshots::startIfRequested(KisMainWindow *mainWindow)
{
    static bool started = false;
    const QString folder = qEnvironmentVariable("ATRITO_ILLUSTRA_SHOTS");
    if (started || folder.isEmpty() || !mainWindow) return;
    started = true;
    QDir().mkpath(folder);
    new AtritoScreenshots(mainWindow, folder);
}

AtritoScreenshots::AtritoScreenshots(KisMainWindow *mainWindow, const QString &folder)
    : QObject(mainWindow)
    , m_mainWindow(mainWindow)
    , m_folder(folder)
{
    auto add = [this](int delayMs, std::function<void()> step) { m_steps.append({delayMs, step}); };
    auto janela = [] { return AtritoJanela::instancia(); };
    auto novo = [janela](const char *aba, int tamanho) {
        const QString id = QLatin1String(aba);
        const QJsonObject t = AtritoEstado::dados().value(QLatin1String("tamanhos")).toObject().value(id).toArray().at(tamanho).toObject();
        if (janela()->motor()->novoArquivo(id, t)) {
            janela()->fechaInicio();
            AtritoEstado::instance()->setAba(id);
        }
    };

    add(20000, [this] {
        // a tela do servidor é pequena (1024 × 768); a janela fica num tamanho de monitor comum
        m_mainWindow->showNormal();
        m_mainWindow->resize(1440, 860);
    });
    add(2500, [this] {
        note(QStringLiteral("idiomas: %1").arg(KLocalizedString::languages().join(QLatin1Char(','))));
        note(QStringLiteral("fonte: %1").arg(QFontInfo(qApp->font()).family()));
        if (QWidget *modal = qApp->activeModalWidget()) shoot(QStringLiteral("00-janela-aberta"), modal);
        shoot(QStringLiteral("01-inicio"));
    });
    add(1000, [novo] { novo("quadrinhos", 0); });
    add(5000, [this, janela] {
        // uma página montada com as nossas ferramentas
        KisView *v = janela()->motor()->vista();
        if (!v) return note(QStringLiteral("quadrinhos: a página não abriu"));
        KisImageSP img = v->image();
        AtritoPagina::aplicaModelo(v, 4, 7, 4, 10);
        const QPointF m(img->width() / 2.0, img->height() * .25);
        AtritoPagina::corta(v, m - QPointF(img->width() * .45, img->height() * .02), m + QPointF(img->width() * .45, img->height() * .02), 7, 4);
        AtritoPagina::Balao b;
        b.tipo = QStringLiteral("oval");
        b.x = img->width() * .3; b.y = img->height() * .15; b.w = img->width() * .28; b.h = img->height() * .08;
        b.corpo = img->width() * .03; b.borda = 8; b.rabicho = true; b.rx = b.w * .3; b.ry = b.h * .95;
        b.texto = QStringLiteral("Você ouviu isso?");
        AtritoPagina::poeBalao(v, b, QStringLiteral("Balão"));
        note(QStringLiteral("quadros: %1, balões: %2").arg(AtritoPagina::quadros(img).size()).arg(AtritoPagina::baloes(img).size()));
    });
    add(4000, [this] { shoot(QStringLiteral("02-quadrinhos")); });
    add(500, [] { AtritoEstado::instance()->escolhe(QStringLiteral("caneta"), QStringLiteral("gpen")); });
    add(2500, [this] { shoot(QStringLiteral("03-caneta")); });
    add(500, [this, janela] {
        KisView *v = janela()->motor()->vista();
        if (!v) return;
        const QSize t = v->image()->size();
        const QPointF p(t.width() * .3, t.height() * .8);
        const bool ok = AtritoPagina::reticula(v, p.toPoint(), QStringLiteral("grad"), .5, 45, 45, 6, QLineF(p, p + QPointF(t.width() * .3, -t.height() * .1)), false);
        note(QStringLiteral("retícula em degradê: %1").arg(ok ? QStringLiteral("ok") : QStringLiteral("falhou")));
    });
    add(1500, [novo] { novo("quadrinhos", 0); });
    add(4000, [novo] { novo("quadrinhos", 0); });
    add(4000, [janela] { janela()->roda(QStringLiteral("paginas")); });
    add(2000, [this, janela] { shoot(QStringLiteral("08-paginas")); janela()->fechaFolha(); janela()->roda(QStringLiteral("atalhos")); });
    add(1500, [this, janela] { shoot(QStringLiteral("09-atalhos")); janela()->fechaFolha(); });
    add(500, [novo] { novo("ilustracao", 0); });
    add(6000, [this] { shoot(QStringLiteral("04-ilustracao")); });
    add(500, [janela] { janela()->roda(QStringLiteral("buscar")); });
    add(1500, [this, janela] { shoot(QStringLiteral("05-busca")); janela()->fechaFolha(); });
    add(500, [novo] { novo("pintura", 1); });
    add(6000, [this] { shoot(QStringLiteral("06-pintura")); });
    add(500, [janela] { janela()->roda(QStringLiteral("tgrafite")); });
    add(4000, [this] { shoot(QStringLiteral("07-grafite")); });
    add(500, [this] {
        QFile done(m_folder + QStringLiteral("/pronto.txt"));
        if (done.open(QIODevice::WriteOnly)) done.write("ok\n");
    });

    runNext();
}

void AtritoScreenshots::runNext()
{
    if (m_steps.isEmpty() || !m_mainWindow) return;
    const auto step = m_steps.takeFirst();
    QTimer::singleShot(step.first, this, [this, step] {
        step.second();
        runNext();
    });
}

void AtritoScreenshots::shoot(const QString &name, QWidget *widget)
{
    QWidget *target = widget ? widget : static_cast<QWidget *>(m_mainWindow.data());
    if (!target) {
        note(name + QStringLiteral(": nada para fotografar"));
        return;
    }
    target->grab().save(m_folder + QLatin1Char('/') + name + QStringLiteral(".png"));
    if (QScreen *screen = target->screen()) {
        screen->grabWindow(0).save(m_folder + QLatin1Char('/') + name + QStringLiteral("-tela.png"));
    }
}

void AtritoScreenshots::note(const QString &line)
{
    QFile file(m_folder + QStringLiteral("/info.txt"));
    if (file.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream(&file) << line << '\n';
    }
}
