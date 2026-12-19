/*
 * Atrito Illustra: prints automáticos para conferir o visual no build.
 * Só funciona com a variável de ambiente ATRITO_ILLUSTRA_SHOTS apontando
 * para uma pasta; no uso normal do app não faz nada.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOSCREENSHOTS_H
#define ATRITOSCREENSHOTS_H

#include <QObject>
#include <QPointer>
#include <functional>

class KisMainWindow;
class QWidget;

class AtritoScreenshots : public QObject
{
    Q_OBJECT
public:
    /// Começa os prints se a variável de ambiente estiver definida (uma vez por execução)
    static void startIfRequested(KisMainWindow *mainWindow);

private:
    explicit AtritoScreenshots(KisMainWindow *mainWindow, const QString &folder);
    void runNext();
    void shoot(const QString &name, QWidget *widget = nullptr);
    void note(const QString &line);
    void clickButton(QWidget *parent, const QString &text);

    QPointer<KisMainWindow> m_mainWindow;
    QPointer<QWidget> m_dialog;
    QString m_folder;
    QList<QPair<int, std::function<void()>>> m_steps;
};

#endif // ATRITOSCREENSHOTS_H
