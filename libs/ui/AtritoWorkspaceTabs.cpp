/*
 * Atrito Illustra: os espaços de trabalho como abas na barra de menus.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoWorkspaceTabs.h"

#include <AtritoLook.h>
#include <KisMainWindow.h>
#include <kis_config.h>

#include <QDockWidget>
#include <QTimer>

#include <QHBoxLayout>
#include <QPainter>

AtritoWorkspaceTab::AtritoWorkspaceTab(const QString &text, QWidget *parent)
    : QAbstractButton(parent)
{
    setText(text);
    setCheckable(true);
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

QSize AtritoWorkspaceTab::sizeHint() const
{
    // espaço para a lâmpada quando ligado
    return QSize(fontMetrics().horizontalAdvance(QString(text()).remove(QLatin1Char('&'))) + 28 + 15, 24);
}

void AtritoWorkspaceTab::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const AtritoLook::Colors &c = AtritoLook::colors();
    const bool on = isChecked() || isDown();
    if (on) {
        AtritoLook::drawPressed(p, rect());
    } else {
        AtritoLook::drawRaised(p, rect(), m_hover ? c.hover : c.body);
    }
    p.setPen(on ? QColor(Qt::white) : c.ink);
    QRect area = rect();
    if (on) {
        AtritoLook::drawLamp(p, QPoint(12, height() / 2));
        area.setLeft(22);
    }
    p.drawText(area, Qt::AlignCenter | Qt::TextSingleLine | Qt::TextHideMnemonic, text());
}

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
void AtritoWorkspaceTab::enterEvent(QEvent *)
#else
void AtritoWorkspaceTab::enterEvent(QEnterEvent *)
#endif
{
    m_hover = true;
    update();
}

void AtritoWorkspaceTab::leaveEvent(QEvent *)
{
    m_hover = false;
    update();
}

//-----------------------------------------------------------------------------

QStringList AtritoWorkspaceTabs::workspaceNames()
{
    return {QStringLiteral("Ilustração"), QStringLiteral("Quadrinhos"), QStringLiteral("Pintura")};
}

AtritoWorkspaceTabs::AtritoWorkspaceTabs(KisMainWindow *mainWindow)
    : QWidget(mainWindow)
    , m_mainWindow(mainWindow)
{
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 2, 4, 2);
    layout->setSpacing(4);

    QString current = KisConfig(true).readEntry<QString>("AtritoWorkspace", QString());
    if (!workspaceNames().contains(current)) current = workspaceNames().first();
    for (const QString &name : workspaceNames()) {
        AtritoWorkspaceTab *tab = new AtritoWorkspaceTab(name, this);
        tab->setChecked(name == current);
        connect(tab, SIGNAL(clicked()), SLOT(slotTabClicked()));
        layout->addWidget(tab);
        m_tabs << tab;
    }
    updateVisibility();
    // Aplica o espaço guardado depois que a janela termina de montar os painéis
    QTimer::singleShot(0, this, [this, current] { applyWorkspace(current); });
}

void AtritoWorkspaceTabs::updateVisibility()
{
    setVisible(AtritoLook::active());
}

void AtritoWorkspaceTabs::slotTabClicked()
{
    AtritoWorkspaceTab *clicked = qobject_cast<AtritoWorkspaceTab *>(sender());
    if (clicked) applyWorkspace(QString(clicked->text()).remove(QLatin1Char('&')));
}

QStringList AtritoWorkspaceTabs::docksFor(const QString &workspace)
{
    // Os painéis de cada espaço. A caixa de ferramentas e as opções da ferramenta ficam em todos.
    const QStringList always = {QStringLiteral("ToolBox"), QStringLiteral("sharedtooldocker")};
    if (workspace == QLatin1String("Quadrinhos")) {
        return always + QStringList({QStringLiteral("KisLayerBox"), QStringLiteral("PresetDocker"),
                                     QStringLiteral("OverviewDocker"), QStringLiteral("TextProperties"),
                                     QStringLiteral("SmallColorSelector")});
    }
    if (workspace == QLatin1String("Pintura")) {
        return always + QStringList({QStringLiteral("ColorSelectorNg"), QStringLiteral("PaletteDocker"),
                                     QStringLiteral("DigitalMixer"), QStringLiteral("KisLayerBox"),
                                     QStringLiteral("PresetDocker"), QStringLiteral("History")});
    }
    // Ilustração
    return always + QStringList({QStringLiteral("ColorSelectorNg"), QStringLiteral("KisLayerBox"),
                                 QStringLiteral("PresetDocker")});
}

void AtritoWorkspaceTabs::applyWorkspace(const QString &workspace)
{
    if (!workspaceNames().contains(workspace)) return;
    const QStringList wanted = docksFor(workspace);
    for (QDockWidget *dock : m_mainWindow->dockWidgets()) {
        const bool show = wanted.contains(dock->objectName());
        if (show) {
            if (dock->isFloating()) dock->setFloating(false);
            if (m_mainWindow->dockWidgetArea(dock) == Qt::NoDockWidgetArea) {
                m_mainWindow->addDockWidget(dock->objectName() == QLatin1String("ToolBox")
                                                ? Qt::LeftDockWidgetArea : Qt::RightDockWidgetArea, dock);
            }
        }
        dock->setVisible(show);
    }
    for (AtritoWorkspaceTab *tab : m_tabs) {
        tab->setChecked(QString(tab->text()).remove(QLatin1Char('&')) == workspace);
    }
    KisConfig(false).writeEntry<QString>("AtritoWorkspace", workspace);
}
