/*
 * Atrito Illustra: os espaços de trabalho como abas na barra de menus,
 * como os cômodos do Atrito Studio (Ilustração, Quadrinhos, Pintura).
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOWORKSPACETABS_H
#define ATRITOWORKSPACETABS_H

#include <QAbstractButton>
#include <QWidget>

class KisMainWindow;

class AtritoWorkspaceTab : public QAbstractButton
{
    Q_OBJECT
public:
    AtritoWorkspaceTab(const QString &text, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    void enterEvent(QEvent *event) override;
#else
    void enterEvent(QEnterEvent *event) override;
#endif
    void leaveEvent(QEvent *event) override;

private:
    bool m_hover {false};
};

class AtritoWorkspaceTabs : public QWidget
{
    Q_OBJECT
public:
    explicit AtritoWorkspaceTabs(KisMainWindow *mainWindow);

    /// Os nomes dos espaços de trabalho (o nome do arquivo .kws, sem extensão, é igual)
    static QStringList workspaceNames();

    /// Os painéis (pelo nome do objeto) que cada espaço mostra
    static QStringList docksFor(const QString &workspace);

    /// Mostra os painéis do espaço e esconde os outros
    void applyWorkspace(const QString &workspace);

public Q_SLOTS:
    /// Mostra as abas só nos temas Atrito
    void updateVisibility();

private Q_SLOTS:
    void slotTabClicked();

private:
    KisMainWindow *m_mainWindow;
    QList<AtritoWorkspaceTab *> m_tabs;
};

#endif // ATRITOWORKSPACETABS_H
