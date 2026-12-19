/*
 * Atrito Illustra: prints automáticos para conferir o visual no build.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoScreenshots.h"

#include "AtritoWorkspaceTabs.h"
#include "KisMainWindow.h"
#include "dialogs/AtritoNewDocumentDialog.h"
#include "thememanager.h"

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

    add(20000, [this] {
        // a tela do servidor é pequena (1024 × 768); a janela fica num tamanho de monitor comum
        m_mainWindow->showNormal();
        m_mainWindow->resize(1600, 900);
    });
    add(2000, [this] {
        note(QStringLiteral("idiomas: %1").arg(KLocalizedString::languages().join(QLatin1Char(','))));
        note(QStringLiteral("fonte: %1").arg(QFontInfo(qApp->font()).family()));
        if (QWidget *modal = qApp->activeModalWidget()) shoot(QStringLiteral("00-janela-aberta"), modal);
        shoot(QStringLiteral("01-inicio"));
    });
    add(1000, [this] {
        AtritoNewDocumentDialog *dialog = new AtritoNewDocumentDialog(m_mainWindow);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowModality(Qt::NonModal);
        dialog->show();
        m_dialog = dialog;
    });
    add(2000, [this] {
        clickButton(m_dialog, QStringLiteral("Ilustração"));
    });
    add(1500, [this] { shoot(QStringLiteral("02-novo-documento-ilustracao"), m_dialog); });
    add(500, [this] { clickButton(m_dialog, QStringLiteral("Quadrinhos")); });
    add(1500, [this] { shoot(QStringLiteral("03-novo-documento-quadrinhos"), m_dialog); });
    add(500, [this] { clickButton(m_dialog, QStringLiteral("Criar")); });
    add(6000, [this] { shoot(QStringLiteral("04-documento")); });

    int n = 5;
    for (const QString &tab : AtritoWorkspaceTabs::workspaceNames()) {
        const QString name = QStringLiteral("%1-aba-%2").arg(n++, 2, 10, QLatin1Char('0')).arg(tab);
        add(500, [this, tab] { clickButton(m_mainWindow, tab); });
        add(3000, [this, name] {
            QStringList visible;
            for (QDockWidget *dock : m_mainWindow->dockWidgets()) {
                if (dock->isVisible()) visible << dock->objectName();
            }
            note(name + QStringLiteral(": ") + visible.join(QStringLiteral(", ")));
            shoot(name);
        });
    }

    add(500, [this] {
        if (Digikam::ThemeManager *themes = m_mainWindow->findChild<Digikam::ThemeManager *>()) {
            themes->setCurrentTheme(QStringLiteral("Atrito Grafite"));
        } else {
            note(QStringLiteral("tema: gerenciador não encontrado"));
        }
    });
    add(4000, [this] { shoot(QStringLiteral("08-grafite")); });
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

void AtritoScreenshots::clickButton(QWidget *parent, const QString &text)
{
    if (!parent) {
        note(QStringLiteral("clique em %1: janela fechada").arg(text));
        return;
    }
    for (QAbstractButton *button : parent->findChildren<QAbstractButton *>()) {
        if (QString(button->text()).remove(QLatin1Char('&')) == text && button->isVisible()) {
            button->click();
            return;
        }
    }
    note(QStringLiteral("clique em %1: botão não encontrado").arg(text));
}
