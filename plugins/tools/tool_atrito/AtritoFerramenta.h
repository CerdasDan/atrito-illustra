/*
 * Atrito Illustra: a ferramenta que faz tudo o que é nosso. O jeito de agir vem de AtritoEstado
 * (requadro, balão, texto, régua, retícula, linhas de ação, balde, formas, degradê, mover, girar).
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOFERRAMENTA_H
#define ATRITOFERRAMENTA_H

#include <KoIcon.h>
#include <KoToolFactoryBase.h>
#include <atrito/AtritoPagina.h>
#include <kis_image.h>
#include <kis_painting_assistant.h>
#include <kis_tool.h>

#include <QPainterPath>
#include <QPointer>

class KisView;
class QPlainTextEdit;
class QTimer;

class AtritoFerramenta : public KisTool
{
    Q_OBJECT
public:
    explicit AtritoFerramenta(KoCanvasBase *canvas);
    ~AtritoFerramenta() override;

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;
    void beginPrimaryDoubleClickAction(KoPointerEvent *event) override;
    void mouseMoveEvent(KoPointerEvent *event) override;
    void paint(QPainter &gc, const KoViewConverter &converter) override;
    void deleteSelection() override;
    bool eventFilter(QObject *o, QEvent *e) override;

public Q_SLOTS:
    void activate(const QSet<KoShape *> &shapes) override;
    void deactivate() override;

private Q_SLOTS:
    void mudouFerramenta();
    void mudouValor(const QString &k);

protected:
    QWidget *createOptionWidget() override { return nullptr; }

private:
    enum Pega { Nada, Cria, MoveBalao, CantoBalao, Rabicho, Vertice, Aresta, Alca, Gira, Escreve };
    KisView *vista() const;
    KisImageSP img() const;
    double escala() const;      // pixels da página por pixel da tela
    void refresca();
    bool pegaExistente(const QPointF &p, bool soSelecionado);
    int balaoEm(const QPointF &p) const;
    void atualizaBaloes();
    AtritoPagina::Balao balaoNovo(const QString &tipo) const;
    void edita(const AtritoPagina::Balao &b);
    void terminaEdicao(bool cancela = false);
    void posicionaEdicao();
    void criaRegua(const QPointF &a, const QPointF &b);
    void guardaReguas(const QString &nome);
    bool apaga();
    void terminaGesto(KoPointerEvent *e);
    /// Quadros prontos podem ser ajustados com a mão, em Mover e em Modelos de página
    bool mexeEmQuadros() const;
    bool pegaLado(const QPointF &p);
    void aplicaCalha();
    /// Conta para a janela o que está escolhido em Mover, para os ajustes dele aparecerem
    void contaEscolhido();

    Pega m_pega {Nada};
    QPointF m_a, m_b, m_mouse;
    bool m_arrastou {false};
    int m_indice {-1};                       // vértice, aresta, canto ou alça em uso
    AtritoPagina::Balao m_balao, m_antes;    // o balão escolhido
    bool m_temBalao {false};
    QList<QPolygonF> m_quadros;
    double m_borda {5};
    int m_quadro {-1};
    QList<QPolygonF> m_quadrosAntes;
    QList<AtritoPagina::Lado> m_lados;       // os lados que andam juntos
    QPointF m_normal;
    QTimer *m_tCalha {nullptr};              // junta as mudanças enquanto o controle é arrastado
    bool m_calhaH {false}, m_calhaV {false};
    KisPaintingAssistantHandleSP m_alca;
    QList<KisPaintingAssistantSP> m_reguasAntes;
    QPointer<QPlainTextEdit> m_edita;
    AtritoPagina::Balao m_editando;
    double m_giro {0};
    bool m_ativa {false}, m_contando {false};
    QString m_tipoAntes;
};

class AtritoFerramentaFactory : public KoToolFactoryBase
{
public:
    AtritoFerramentaFactory()
        : KoToolFactoryBase(QStringLiteral("Atrito/Ferramenta"))
    {
        setToolTip(QStringLiteral("Atrito Illustra"));
        setSection(ToolBoxSection::Main);
        setIconName(koIconNameCStr("tool_comic_panel"));
        setPriority(90);
        setActivationShapeId(QStringLiteral("flake/always"));
    }
    KoToolBase *createTool(KoCanvasBase *canvas) override { return new AtritoFerramenta(canvas); }
};

#endif
