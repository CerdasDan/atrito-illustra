/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoConfiguracoes.h"
#include "AtritoEstado.h"

#include <KPageDialog>
#include <KPageWidgetModel>
#include <kis_icon_utils.h>

#include <QButtonGroup>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QPushButton>
#include <QRadioButton>
#include <QTabWidget>
#include <QVBoxLayout>

void AtritoConfiguracoes::poePagina(KPageDialog *tela, KPageWidgetItem *antesDe)
{
    tela->setWindowTitle(QStringLiteral("Configurações"));
    QWidget *w = new QWidget;
    QVBoxLayout *l = new QVBoxLayout(w);
    QGroupBox *g = new QGroupBox(QStringLiteral("Formato da roda de cores"));
    QVBoxLayout *lg = new QVBoxLayout(g);
    QRadioButton *quadrado = new QRadioButton(QStringLiteral("Quadrado no meio")), *triangulo = new QRadioButton(QStringLiteral("Triângulo no meio"));
    lg->addWidget(quadrado);
    lg->addWidget(triangulo);
    l->addWidget(g);
    l->addStretch(1);
    (AtritoEstado::rodaTriangulo() ? triangulo : quadrado)->setChecked(true);
    KPageWidgetItem *p = tela->insertPage(antesDe, w, QStringLiteral("Illustra"));
    p->setHeader(QStringLiteral("Illustra"));
    p->setIcon(KisIconUtils::loadIcon(QStringLiteral("config-color-manage")));
    QObject::connect(tela, &QDialog::accepted, w, [triangulo] { AtritoEstado::instance()->setRodaTriangulo(triangulo->isChecked()); });
    if (QPushButton *b = tela->button(QDialogButtonBox::RestoreDefaults)) QObject::connect(b, &QPushButton::clicked, quadrado, [quadrado] { quadrado->setChecked(true); });
}

static void esconde(QWidget *raiz, const QStringList &nomes)
{
    if (!raiz) return;
    for (const QString &n : nomes) if (QWidget *w = raiz->findChild<QWidget *>(n)) w->hide();
}

static void tiraAba(QWidget *raiz, const QString &nome)
{
    if (!raiz) return;
    QWidget *aba = raiz->findChild<QWidget *>(nome);
    for (QTabWidget *t : raiz->findChildren<QTabWidget *>()) if (aba && t->indexOf(aba) >= 0) return t->removeTab(t->indexOf(aba));
}

void AtritoConfiguracoes::escondeSobras(QWidget *geral, QWidget *exibicao)
{
    tiraAba(geral, QStringLiteral("Animation"));
    esconde(geral, {QStringLiteral("m_chkTrimFramesImport"),
                    // a janela é nossa: não há janelas soltas, nem letra de interface para trocar
                    QStringLiteral("label_2"), QStringLiteral("m_cmbMDIType"), QStringLiteral("group_subWinMode"), QStringLiteral("chkUseCustomFont"),
                    // onde ficavam as opções da ferramenta e a rolagem dos painéis do Krita
                    QStringLiteral("groupBox_4"), QStringLiteral("m_groupBoxKineticScrollingSettings"),
                    // o app sempre começa na nossa tela inicial
                    QStringLiteral("label_12"), QStringLiteral("cmbStartupSession"), QStringLiteral("chkSaveSessionOnQuit"),
                    // só apareciam no painel de camadas do Krita
                    QStringLiteral("chkShowRootLayer")});
    esconde(exibicao, {QStringLiteral("chkHidePopups")});
}

bool AtritoConfiguracoes::paginaSemEfeito(const QString &id)
{
    return id == QLatin1String("ColorSelectorSettings") || id == QLatin1String("canvasonly") || id == QLatin1String("popuppalette");
}
