/*
 * Atrito Illustra: o que está escolhido na interface (aba, ferramenta, tipo e ajustes).
 * A janela escreve aqui, o motor e as ferramentas próprias leem daqui.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOESTADO_H
#define ATRITOESTADO_H

#include "kritaui_export.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPair>
#include <QVariant>
#include <functional>

class KRITAUI_EXPORT AtritoEstado : public QObject
{
    Q_OBJECT
public:
    static AtritoEstado *instance();

    /// krita/data/atrito/interface/interface.json: ferramentas, abas, tamanhos, modelos e ícones
    static const QJsonObject &dados();
    static QJsonObject ferramenta(const QString &id);
    static QJsonObject aba(const QString &id);

    QString abaAtual() const { return m_aba; }
    QString ferr() const { return m_ferr; }
    QString tipo() const { return tipoDe(m_ferr); }
    QString tipoDe(const QString &ferr) const;
    /// Em Mover, os ajustes são os do balão ou do quadro que está escolhido na página
    QJsonObject dadosDoTipo() const;
    static QJsonObject dadosDoTipo(const QString &ferr, const QString &tipo);

    /// O valor de um ajuste no tipo em uso. Sem escolha do usuário, vale o de fábrica.
    QVariant valor(const QString &k) const { const auto d = dono(); return valor(d.first, d.second, k); }
    QVariant valor(const QString &ferr, const QString &tipo, const QString &k) const;
    int inteiro(const QString &k) const { return valor(k).toInt(); }
    bool ligado(const QString &k) const { return valor(k).toBool(); }

    /// Medidas de fábrica foram pensadas para 150 pontos por polegada; em páginas mais finas elas crescem
    void setFatorDaPagina(double fator);

    /// O que está escolhido na página, em Mover: "quadro", o tipo do balão ou nada
    QString escolhido() const { return m_escolhido; }
    void setEscolhido(const QString &tipo, const QString &fonte = QString());

    bool grudar() const { return m_grudar; }
    /// A roda de cores tem um quadrado ou um triângulo no meio
    static bool rodaTriangulo();
    void setRodaTriangulo(bool v);

    bool mostraReguas() const { return m_mostraReguas; }

    void guarda();

    /// A ferramenta em uso apaga o que estiver escolhido (balão, quadro). Devolve falso se não havia nada
    std::function<bool()> aoApagar;

public Q_SLOTS:
    void setAba(const QString &aba);
    void escolhe(const QString &ferr, const QString &tipo = QString());
    void setValor(const QString &k, const QVariant &v);
    void setValorDe(const QString &ferr, const QString &tipo, const QString &k, const QVariant &v);
    void setGrudar(bool v);
    void setMostraReguas(bool v);

Q_SIGNALS:
    void mudouAba(const QString &aba);
    void mudouFerramenta();
    void mudouValor(const QString &k);
    void mudouReguas();
    void mudouEscolhido();
    void mudouRoda();

private:
    AtritoEstado();
    QPair<QString, QString> dono() const;   // de que ferramenta e tipo são os valores em uso
    bool noMover() const { return m_ferr == QLatin1String("objeto") && tipo() == QLatin1String("obj"); }
    QString m_aba, m_ferr, m_escolhido, m_fonteEscolhida;
    QHash<QString, QString> m_tipos;
    QHash<QString, QVariant> m_valores;
    double m_fator {1.0};
    bool m_grudar {true}, m_mostraReguas {true};
};

#endif
