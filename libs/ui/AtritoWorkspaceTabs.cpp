/*
 * Atrito Illustra: os espaços de trabalho como abas na barra de menus.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoWorkspaceTabs.h"

#include <AtritoLook.h>
#include <KisMainWindow.h>
#include <KoResourceServer.h>
#include <kis_config.h>
#include <kis_workspace_resource.h>
#include <KisResourceServerProvider.h>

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
    return QSize(fontMetrics().horizontalAdvance(text()) + 28 + 15, 24);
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
    p.drawText(area, Qt::AlignCenter | Qt::TextSingleLine, text());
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

    const QString current = KisConfig(true).readEntry<QString>("AtritoWorkspace", QString());
    for (const QString &name : workspaceNames()) {
        AtritoWorkspaceTab *tab = new AtritoWorkspaceTab(name, this);
        tab->setChecked(name == current);
        connect(tab, SIGNAL(clicked()), SLOT(slotTabClicked()));
        layout->addWidget(tab);
        m_tabs << tab;
    }
    updateVisibility();
}

void AtritoWorkspaceTabs::updateVisibility()
{
    setVisible(AtritoLook::active());
}

void AtritoWorkspaceTabs::slotTabClicked()
{
    AtritoWorkspaceTab *clicked = qobject_cast<AtritoWorkspaceTab *>(sender());
    if (!clicked) return;

    KoResourceServer<KisWorkspaceResource> *server = KisResourceServerProvider::instance()->workspaceServer();
    KisWorkspaceResourceSP workspace = server->resource("", "", clicked->text());
    if (workspace) {
        m_mainWindow->restoreWorkspace(workspace);
        KisConfig(false).writeEntry<QString>("AtritoWorkspace", clicked->text());
    }
    for (AtritoWorkspaceTab *tab : m_tabs) {
        tab->setChecked(workspace && tab == clicked);
    }
}
