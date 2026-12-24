/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoEstado.h"

#include <kis_config.h>

#include <QFile>
#include <QJsonDocument>
#include <cmath>

AtritoEstado *AtritoEstado::instance()
{
    static AtritoEstado *estado = new AtritoEstado;
    return estado;
}

const QJsonObject &AtritoEstado::dados()
{
    static const QJsonObject obj = [] {
        QFile f(QStringLiteral(":/atrito/interface/interface.json"));
        if (!f.open(QIODevice::ReadOnly)) return QJsonObject();
        return QJsonDocument::fromJson(f.readAll()).object();
    }();
    return obj;
}

static QJsonObject porId(const QJsonArray &lista, const QString &id)
{
    for (const QJsonValue &v : lista) {
        const QJsonObject o = v.toObject();
        if (o.value(QLatin1String("id")).toString() == id) return o;
    }
    return QJsonObject();
}

QJsonObject AtritoEstado::ferramenta(const QString &id) { return porId(dados().value(QLatin1String("ferramentas")).toArray(), id); }
QJsonObject AtritoEstado::aba(const QString &id) { return porId(dados().value(QLatin1String("abas")).toArray(), id); }

QJsonObject AtritoEstado::dadosDoTipo(const QString &ferr, const QString &tipo)
{
    return porId(ferramenta(ferr).value(QLatin1String("tipos")).toArray(), tipo);
}

QPair<QString, QString> AtritoEstado::dono() const
{
    if (noMover() && m_escolhido == QLatin1String("quadro")) return {QStringLiteral("requadro"), QStringLiteral("modelos")};
    return {m_ferr, tipo()};
}

QJsonObject AtritoEstado::dadosDoTipo() const
{
    QJsonObject o = dadosDoTipo(m_ferr, tipo());
    if (!noMover() || m_escolhido.isEmpty()) return o;
    const bool quadro = m_escolhido == QLatin1String("quadro");
    QJsonObject de = quadro ? dadosDoTipo(QStringLiteral("requadro"), QStringLiteral("modelos")) : dadosDoTipo(QStringLiteral("balao"), m_escolhido);
    if (de.isEmpty()) de = dadosDoTipo(QStringLiteral("texto"), m_escolhido);
    if (de.isEmpty()) de = dadosDoTipo(QStringLiteral("balao"), QStringLiteral("oval"));
    QJsonArray ajustes;
    for (const QJsonValue &v : de.value(QLatin1String("ajustes")).toArray()) if (v.toObject().contains(QLatin1String("k"))) ajustes << v;
    o.insert(QStringLiteral("ajustes"), ajustes);
    return o;
}

void AtritoEstado::setEscolhido(const QString &tipo, const QString &fonte)
{
    if (m_escolhido == tipo && m_fonteEscolhida == fonte) return;
    m_escolhido = tipo;
    m_fonteEscolhida = fonte;
    Q_EMIT mudouEscolhido();
}

bool AtritoEstado::rodaTriangulo() { return KisConfig(true).readEntry<bool>("AtritoRodaTriangulo", false); }

void AtritoEstado::setRodaTriangulo(bool v)
{
    if (v == rodaTriangulo()) return;
    KisConfig(false).writeEntry<bool>("AtritoRodaTriangulo", v);
    Q_EMIT mudouRoda();
}

AtritoEstado::AtritoEstado()
{
    KisConfig cfg(true);
    m_aba = cfg.readEntry<QString>("AtritoAba", QStringLiteral("ilustracao"));
    if (aba(m_aba).isEmpty()) m_aba = QStringLiteral("ilustracao");
    m_ferr = aba(m_aba).value(QLatin1String("inicial")).toString();
    m_grudar = cfg.readEntry<bool>("AtritoGrudar", true);
    const QJsonObject o = QJsonDocument::fromJson(cfg.readEntry<QString>("AtritoAjustes", QString()).toUtf8()).object();
    const QJsonObject tipos = o.value(QLatin1String("tipos")).toObject(), valores = o.value(QLatin1String("valores")).toObject();
    for (auto it = tipos.begin(); it != tipos.end(); ++it) m_tipos.insert(it.key(), it.value().toString());
    for (auto it = valores.begin(); it != valores.end(); ++it) m_valores.insert(it.key(), it.value().toVariant());
}

void AtritoEstado::guarda()
{
    QJsonObject tipos, valores;
    for (auto it = m_tipos.constBegin(); it != m_tipos.constEnd(); ++it) tipos.insert(it.key(), it.value());
    for (auto it = m_valores.constBegin(); it != m_valores.constEnd(); ++it) valores.insert(it.key(), QJsonValue::fromVariant(it.value()));
    QJsonObject o;
    o.insert(QStringLiteral("tipos"), tipos);
    o.insert(QStringLiteral("valores"), valores);
    KisConfig cfg(false);
    cfg.writeEntry<QString>("AtritoAjustes", QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
    cfg.writeEntry<QString>("AtritoAba", m_aba);
    cfg.writeEntry<bool>("AtritoGrudar", m_grudar);
}

QString AtritoEstado::tipoDe(const QString &ferr) const
{
    const QJsonArray tipos = ferramenta(ferr).value(QLatin1String("tipos")).toArray();
    const QString id = m_tipos.value(ferr);
    if (!id.isEmpty() && !porId(tipos, id).isEmpty()) return id;
    return tipos.isEmpty() ? QString() : tipos.first().toObject().value(QLatin1String("id")).toString();
}

QVariant AtritoEstado::valor(const QString &ferr, const QString &tipo, const QString &k) const
{
    const auto it = m_valores.constFind(ferr + QLatin1Char('/') + tipo + QLatin1Char('/') + k);
    if (it != m_valores.constEnd()) return it.value();
    for (const QJsonValue &v : dadosDoTipo(ferr, tipo).value(QLatin1String("ajustes")).toArray()) {
        const QJsonObject p = v.toObject();
        if (p.value(QLatin1String("k")).toString() != k) continue;
        const QVariant padrao = p.value(QLatin1String("v")).toVariant();
        const bool medida = p.value(QLatin1String("un")).toString() == QLatin1String("px");
        if (!medida || qFuzzyCompare(m_fator, 1.0)) return padrao;
        return qBound(p.value(QLatin1String("min")).toInt(), qRound(padrao.toDouble() * m_fator), p.value(QLatin1String("max")).toInt());
    }
    return QVariant();
}

void AtritoEstado::setFatorDaPagina(double fator)
{
    fator = qBound(1.0, fator, 6.0);
    if (qFuzzyCompare(fator, m_fator)) return;
    m_fator = fator;
    Q_EMIT mudouFerramenta();
}

void AtritoEstado::setAba(const QString &nova)
{
    const QJsonObject dadosAba = aba(nova);
    if (dadosAba.isEmpty()) return;
    m_aba = nova;
    bool tem = false;
    for (const QJsonValue &g : dadosAba.value(QLatin1String("grupos")).toArray()) {
        if (g.toObject().value(QLatin1String("itens")).toArray().contains(m_ferr)) tem = true;
    }
    if (!tem) m_ferr = dadosAba.value(QLatin1String("inicial")).toString();
    KisConfig(false).writeEntry<QString>("AtritoAba", m_aba);
    Q_EMIT mudouAba(nova);
    Q_EMIT mudouFerramenta();
}

void AtritoEstado::escolhe(const QString &ferr, const QString &tipo)
{
    if (ferramenta(ferr).isEmpty()) return;
    m_escolhido.clear();
    m_ferr = ferr;
    if (!tipo.isEmpty()) m_tipos.insert(ferr, tipo);
    if (ferr == QLatin1String("regua") && !m_mostraReguas) {
        m_mostraReguas = true;
        Q_EMIT mudouReguas();
    }
    Q_EMIT mudouFerramenta();
}

void AtritoEstado::setValor(const QString &k, const QVariant &v)
{
    const auto d = dono();
    setValorDe(d.first, d.second, k, v);
}

void AtritoEstado::setValorDe(const QString &ferr, const QString &tipo, const QString &k, const QVariant &v)
{
    const QString chave = ferr + QLatin1Char('/') + tipo + QLatin1Char('/') + k;
    if (m_valores.contains(chave) && m_valores.value(chave) == v) return;
    m_valores.insert(chave, v);
    if (qMakePair(ferr, tipo) == dono()) Q_EMIT mudouValor(k);
}

void AtritoEstado::setGrudar(bool v)
{
    if (m_grudar == v) return;
    m_grudar = v;
    Q_EMIT mudouReguas();
}

void AtritoEstado::setMostraReguas(bool v)
{
    if (m_mostraReguas == v) return;
    m_mostraReguas = v;
    Q_EMIT mudouReguas();
}
