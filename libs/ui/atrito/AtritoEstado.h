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
    QJsonObject dadosDoTipo() const { return dadosDoTipo(m_ferr, tipo()); }
    static QJsonObject dadosDoTipo(const QString &ferr, const QString &tipo);

    /// O valor de um ajuste no tipo em uso. Sem escolha do usuário, vale o de fábrica.
    QVariant valor(const QString &k) const { return valor(m_ferr, tipo(), k); }
    QVariant valor(const QString &ferr, const QString &tipo, const QString &k) const;
    int inteiro(const QString &k) const { return valor(k).toInt(); }
    bool ligado(const QString &k) const { return valor(k).toBool(); }

    /// Medidas de fábrica foram pensadas para 150 pontos por polegada; em páginas mais finas elas crescem
    void setFatorDaPagina(double fator);

    bool grudar() const { return m_grudar; }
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

private:
    AtritoEstado();
    QString m_aba, m_ferr;
    QHash<QString, QString> m_tipos;
    QHash<QString, QVariant> m_valores;
    double m_fator {1.0};
    bool m_grudar {true}, m_mostraReguas {true};
};

#endif
