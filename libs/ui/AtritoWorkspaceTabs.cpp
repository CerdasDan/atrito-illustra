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
#include <QHash>
#include <QSet>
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
    // Coluna da direita de cada espaço, de cima para baixo. "a|b" = a e b em abas no mesmo lugar.
    // À esquerda ficam sempre as ferramentas e os pincéis (leftDocks).
    if (workspace == QLatin1String("Quadrinhos")) {
        return {QStringLiteral("SmallColorSelector"), QStringLiteral("KisLayerBox"), QStringLiteral("OverviewDocker")};
    }
    if (workspace == QLatin1String("Pintura")) {
        return {QStringLiteral("ColorSelectorNg"), QStringLiteral("PaletteDocker|DigitalMixer"), QStringLiteral("KisLayerBox")};
    }
    return {QStringLiteral("ColorSelectorNg"), QStringLiteral("KisLayerBox"), QStringLiteral("OverviewDocker")};
}

void AtritoWorkspaceTabs::applyWorkspace(const QString &workspace)
{
    if (!workspaceNames().contains(workspace)) return;

    QHash<QString, QDockWidget *> docks;
    for (QDockWidget *dock : m_mainWindow->dockWidgets()) {
        docks.insert(dock->objectName(), dock);
    }

    // o que cada espaço mostra; o resto fica escondido
    const QStringList left = {QStringLiteral("ToolBox"), QStringLiteral("PresetDocker")};
    QList<QList<QDockWidget *>> right;
    QSet<QDockWidget *> shown;
    for (const QString &name : left) {
        if (QDockWidget *dock = docks.value(name)) shown << dock;
    }
    for (const QString &slot : docksFor(workspace)) {
        QList<QDockWidget *> group;
        for (const QString &name : slot.split(QLatin1Char('|'))) {
            if (QDockWidget *dock = docks.value(name)) { group << dock; shown << dock; }
        }
        if (!group.isEmpty()) right << group;
    }
    for (QDockWidget *dock : docks) {
        if (!shown.contains(dock)) dock->hide();
    }

    // monta de novo as duas colunas, sempre no mesmo lugar, sem nada flutuando
    for (QDockWidget *dock : shown) {
        dock->setFloating(false);
        m_mainWindow->removeDockWidget(dock);
    }
    QDockWidget *toolBox = docks.value(left[0]);
    QDockWidget *brushes = docks.value(left[1]);
    if (toolBox) m_mainWindow->addDockWidget(Qt::LeftDockWidgetArea, toolBox);
    if (brushes) {
        if (toolBox) m_mainWindow->splitDockWidget(toolBox, brushes, Qt::Horizontal);
        else m_mainWindow->addDockWidget(Qt::LeftDockWidgetArea, brushes);
    }
    QDockWidget *previous = nullptr;
    QList<QDockWidget *> rightColumn;
    for (const QList<QDockWidget *> &group : right) {
        QDockWidget *first = group.first();
        if (!previous) m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, first);
        else m_mainWindow->splitDockWidget(previous, first, Qt::Vertical);
        previous = first;
        rightColumn << first;
    }
    // as abas só depois de dividir a coluna; antes, o Qt juntava o painel seguinte no mesmo grupo
    for (const QList<QDockWidget *> &group : right) {
        for (int i = 1; i < group.size(); ++i) m_mainWindow->tabifyDockWidget(group.first(), group[i]);
    }
    // nomes curtos nos títulos, como no board
    static const QHash<QString, QString> shortTitles = {
        {QStringLiteral("ToolBox"), QStringLiteral("Ferramentas")},
        {QStringLiteral("PresetDocker"), QStringLiteral("Pincéis")},
        {QStringLiteral("ColorSelectorNg"), QStringLiteral("Cor")},
        {QStringLiteral("SmallColorSelector"), QStringLiteral("Cor")},
        {QStringLiteral("KisLayerBox"), QStringLiteral("Camadas")},
        {QStringLiteral("OverviewDocker"), QStringLiteral("Navegador")},
        {QStringLiteral("PaletteDocker"), QStringLiteral("Paleta")},
        {QStringLiteral("DigitalMixer"), QStringLiteral("Misturador")},
    };
    for (QDockWidget *dock : shown) {
        const QString title = shortTitles.value(dock->objectName());
        if (!title.isEmpty()) dock->setWindowTitle(title);
        dock->show();
    }
    for (const QList<QDockWidget *> &group : right) group.first()->raise();

    // larguras e alturas do board aprovado
    if (toolBox && brushes) m_mainWindow->resizeDocks({toolBox, brushes}, {52, 236}, Qt::Horizontal);
    if (!rightColumn.isEmpty()) {
        m_mainWindow->resizeDocks({rightColumn.first()}, {290}, Qt::Horizontal);
        QList<int> heights;
        for (QDockWidget *dock : rightColumn) {
            const QString name = dock->objectName();
            heights << (name == QLatin1String("KisLayerBox") ? 600
                        : name == QLatin1String("OverviewDocker") ? 150
                        : name == QLatin1String("SmallColorSelector") ? 150 : 250);
        }
        m_mainWindow->resizeDocks(rightColumn, heights, Qt::Vertical);
    }

    for (AtritoWorkspaceTab *tab : m_tabs) {
        tab->setChecked(QString(tab->text()).remove(QLatin1Char('&')) == workspace);
    }
    KisConfig(false).writeEntry<QString>("AtritoWorkspace", workspace);
}
