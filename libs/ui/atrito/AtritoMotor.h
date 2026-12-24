/*
 * Atrito Illustra: a ponte entre a nossa interface e o motor do Krita.
 * Só este arquivo sabe qual ferramenta, pincel ou comando do Krita faz cada coisa.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOMOTOR_H
#define ATRITOMOTOR_H

#include "kritaui_export.h"

#include <kis_signal_auto_connection.h>
#include <kis_types.h>

#include <QHash>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <KisMainWindow.h>
#include <QTimer>
#include <QVariant>

class KisCanvas2;
class KisDocument;

class KisView;
class KisViewManager;
class QAction;

class KRITAUI_EXPORT AtritoMotor : public QObject
{
    Q_OBJECT
public:
    explicit AtritoMotor(KisMainWindow *janela);

    KisMainWindow *janela() const { return m_janela; }
    KisViewManager *vm() const;
    KisView *vista() const;
    KisDocument *documento() const;
    KisImageSP imagem() const;
    KisCanvas2 *tela() const;

    QAction *acao(const QString &nome) const;
    bool aciona(const QString &nome);

    /// Um traço de exemplo do pincel do motor, para a lista de tipos
    QImage amostra(const QString &ferr, const QString &tipo);

    QColor cor() const;
    QColor cor2() const;
    QStringList recentes() const { return m_recentes; }
    /// As cores guardadas pelo usuário, embaixo da roda
    static QStringList paletaDeFabrica();
    QStringList paleta() const;
    void guardaNaPaleta(int i, const QString &cor);   // com -1, voltam todas as de fábrica

    double zoom() const;
    double rotacao() const;
    bool espelhada() const;
    QString medida() const;

    /// Cria o arquivo novo já com as camadas de cada aba
    bool novoArquivo(const QString &aba, const QJsonObject &tamanho, const QString &nome = QString());
    /// As camadas com que cada aba começa. Devolve a que fica escolhida
    static KisNodeSP camadasDaAba(KisDocument *doc, KisImageSP img, const QString &aba);
    void comeca(KisNodeSP ativa);
    void igualA(KisDocument *modelo, bool copia);
    QStringList arquivosRecentes() const;
    void abre(const QString &arquivo);
    void mostra(KisDocument *doc);

    QStringList reguasDaPagina() const;
    void apagaRegua(int i);
    void terminaTransformar(bool aplica);
    /// Eixo em pixels da página; lados 0 desliga
    void poeSimetria(const QPointF &a, const QPointF &b, int lados);
    void mudaLados(int lados);
    void semSimetria();
    void semGuias();

public Q_SLOTS:
    void aplicaFerramenta();
    void aplicaValor(const QString &k);
    void aplicaReguas();
    void setCor(const QColor &c);
    void trocaCores();
    void ajustaNaTela();
    /// Refaz o ajuste quando a janela muda de tamanho, se a pessoa não mexeu no zoom depois do último
    void reajusta();
    void setZoom(double z);
    void desvira();
    void setEspelhada(bool v);

private Q_SLOTS:
    void mudouVista();
    void corUsada();
    void mudouRecurso(int k, const QVariant &v);

Q_SIGNALS:
    void mudouDocumento();
    void mudouImagem();
    void mudouCamada();
    void mudouCor();
    void mudouPaleta();
    void mudouVistaDaPagina();

private:
    void aplicaPincel(const QJsonObject &tipo);
    void aplicaTamanho();
    void aplicaTraco();
    QPointer<KisMainWindow> m_janela;
    KisSignalAutoConnectionsStore m_ligacoes;
    QHash<QString, QImage> m_amostras;
    QStringList m_recentes;
    QTimer m_imagem, m_camada;
    QString m_pincel;
    QColor m_corAntes;
    double m_zoomAjustado {0};
    bool m_aplicando {false}, m_comecou {false};
};

#endif
