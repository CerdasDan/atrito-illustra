/*
 * Atrito Illustra: a tela de novo documento.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoNewDocumentDialog.h"
#include "atrito/AtritoJanela.h"
#include "atrito/AtritoMotor.h"
#include <kis_node.h>

#include <AtritoLook.h>
#include <KisDocument.h>
#include <KisPart.h>
#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <KoUnit.h>
#include <kis_config.h>
#include <kis_guides_config.h>

#include <QAbstractButton>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QtMath>

namespace {

const double kSafeMarginMm = 5.0;   // área segura, para dentro do corte
const int kMaxRecent = 6;

QFont titleFont(int pixelSize)
{
    QFont f(QStringLiteral("Boldonse"));
    f.setPixelSize(pixelSize);
    return f;
}

QString number(double value, bool pixels)
{
    return QLocale().toString(value, 'f', pixels || qFuzzyCompare(value, qRound(value)) ? 0 : 1);
}

QString sizeText(const AtritoPagePreset &p)
{
    return QStringLiteral("%1 × %2 %3").arg(number(p.width, p.pixels), number(p.height, p.pixels),
                                            p.pixels ? QStringLiteral("px") : QStringLiteral("mm"));
}

bool guidesByDefault(const AtritoPagePreset &p)
{
    return !p.pixels && p.bleed > 0
        && (p.category == QLatin1String("quadrinhos") || p.category == QLatin1String("manga"));
}

/// Botão com relevo; ligado fica preto, com a lâmpada amarela e o texto branco
class AtritoChoiceButton : public QAbstractButton
{
public:
    AtritoChoiceButton(const QString &text, bool alignLeft, QWidget *parent = nullptr)
        : QAbstractButton(parent), m_alignLeft(alignLeft)
    {
        setText(text);
        setCheckable(true);
        setFocusPolicy(Qt::TabFocus);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    QSize sizeHint() const override
    {
        return QSize(fontMetrics().horizontalAdvance(text()) + 40, m_alignLeft ? 34 : 28);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const AtritoLook::Colors &c = AtritoLook::colors();
        const bool on = isChecked() || isDown();
        if (on) {
            AtritoLook::drawPressed(p, rect());
        } else {
            AtritoLook::drawRaised(p, rect(), underMouse() ? c.hover : c.body);
        }
        p.setPen(on ? QColor(Qt::white) : c.ink);
        if (m_alignLeft) {
            if (on) AtritoLook::drawLamp(p, QPoint(16, height() / 2));
            p.drawText(rect().adjusted(28, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine | Qt::TextHideMnemonic, text());
        } else {
            const int textWidth = fontMetrics().horizontalAdvance(QString(text()).remove(QLatin1Char('&')));
            QRect area = rect();
            if (on) {
                const int left = (width() - textWidth - 12) / 2;
                AtritoLook::drawLamp(p, QPoint(left + 3, height() / 2));
                area.setLeft(left + 12);
                area.setWidth(textWidth + 2);
            }
            p.drawText(area, Qt::AlignCenter | Qt::TextSingleLine | Qt::TextHideMnemonic, text());
        }
    }

private:
    bool m_alignLeft;
};

/// Cartão de um tamanho pronto: o desenho da página, o nome e as medidas
class AtritoPresetCard : public QAbstractButton
{
public:
    AtritoPresetCard(const AtritoPagePreset &preset, QWidget *parent = nullptr)
        : QAbstractButton(parent), m_preset(preset)
    {
        setCheckable(true);
        setFocusPolicy(Qt::TabFocus);
        setAttribute(Qt::WA_Hover);
        setFixedHeight(214);
        setMinimumWidth(140);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setToolTip(preset.note);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const AtritoLook::Colors &c = AtritoLook::colors();
        const bool on = isChecked() || isDown();
        if (on) {
            AtritoLook::drawPressed(p, rect());
            AtritoLook::drawLamp(p, QPoint(12, 12));
        } else {
            AtritoLook::drawRaised(p, rect(), underMouse() ? c.hover : c.body);
        }
        const QColor ink = on ? QColor(Qt::white) : c.ink;

        // a página, na proporção certa, com a sangria em cinza e a área segura tracejada
        const double bleed = m_preset.pixels ? 0 : m_preset.bleed;
        const double fullW = m_preset.width + 2 * bleed, fullH = m_preset.height + 2 * bleed;
        const double box = 112.0;
        const double k = qMin(box / fullW, box / fullH);
        const int bw = qMax(6, qRound(fullW * k)), bh = qMax(6, qRound(fullH * k));
        const QRect page((width() - bw) / 2, 16 + (120 - bh) / 2, bw, bh);
        const int b = bleed > 0 ? qMax(2, qRound(bleed * k)) : 0;
        if (b > 0) {
            p.fillRect(page, QColor(0xbd, 0xbd, 0xbd));
        }
        const QRect trim = page.adjusted(b, b, -b, -b);
        p.fillRect(trim, Qt::white);
        p.setPen(ink);
        p.drawRect(trim.adjusted(-1, -1, 0, 0));
        if (b > 0) {
            const int s = qMax(3, qRound(kSafeMarginMm * k));
            QPen dashed(QColor(0x8a, 0x8a, 0x8a));
            dashed.setStyle(Qt::DashLine);
            p.setPen(dashed);
            p.drawRect(trim.adjusted(s, s, -s - 1, -s - 1));
        }

        // os textos
        const QRect text(8, 144, width() - 16, 20);
        QFont bold = font();
        bold.setBold(true);
        p.setFont(bold);
        p.setPen(ink);
        p.drawText(text, Qt::AlignCenter, fontMetrics().elidedText(m_preset.name, Qt::ElideRight, text.width()));
        p.setFont(font());
        p.drawText(text.translated(0, 20), Qt::AlignCenter, sizeText(m_preset));
        QFont small = font();
        small.setPointSizeF(font().pointSizeF() * 0.88);
        p.setFont(small);
        const QFontMetrics fm(small);
        p.drawText(text.translated(0, 40), Qt::AlignCenter, fm.elidedText(m_preset.note, Qt::ElideRight, text.width()));
    }

private:
    AtritoPagePreset m_preset;
};

QHBoxLayout *choicePair(const QString &a, const QString &b, QButtonGroup *group, QWidget *parent)
{
    QHBoxLayout *row = new QHBoxLayout();
    row->setSpacing(4);
    int id = 0;
    for (const QString &name : {a, b}) {
        AtritoChoiceButton *button = new AtritoChoiceButton(name, false, parent);
        group->addButton(button, id++);
        row->addWidget(button);
    }
    group->button(0)->setChecked(true);
    return row;
}

QLabel *fieldLabel(const QString &text, QWidget *parent)
{
    QLabel *label = new QLabel(text, parent);
    QFont f = label->font();
    f.setPointSizeF(f.pointSizeF() * 0.88);
    label->setFont(f);
    return label;
}

} // namespace

AtritoNewDocumentDialog::AtritoNewDocumentDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Novo documento"));
    setWindowModality(Qt::WindowModal);
    resize(1100, 700);
    setMinimumSize(900, 600);

    QVBoxLayout *main = new QVBoxLayout(this);
    main->setContentsMargins(12, 12, 12, 10);
    main->setSpacing(10);
    QHBoxLayout *body = new QHBoxLayout();
    body->setSpacing(10);
    main->addLayout(body, 1);

    // Categorias
    m_categories = QStringList({QStringLiteral("recentes"), QStringLiteral("ilustracao"), QStringLiteral("quadrinhos"),
                                QStringLiteral("manga"), QStringLiteral("webtoon"), QStringLiteral("digital"),
                                QStringLiteral("personalizado")});
    const QStringList categoryNames = {QStringLiteral("Recentes"), QStringLiteral("Ilustração"), QStringLiteral("Quadrinhos"),
                                       QStringLiteral("Mangá"), QStringLiteral("Webtoon"), QStringLiteral("Digital/Redes"),
                                       QStringLiteral("Personalizado")};
    QVBoxLayout *left = new QVBoxLayout();
    left->setSpacing(4);
    m_categoryGroup = new QButtonGroup(this);
    for (int i = 0; i < m_categories.size(); ++i) {
        AtritoChoiceButton *button = new AtritoChoiceButton(categoryNames[i], true, this);
        button->setFixedWidth(190);
        m_categoryGroup->addButton(button, i);
        left->addWidget(button);
        if (i == 0) left->addSpacing(8);
    }
    left->addStretch(1);
    body->addLayout(left);

    // Tamanhos prontos
    QVBoxLayout *center = new QVBoxLayout();
    center->setSpacing(8);
    QHBoxLayout *header = new QHBoxLayout();
    m_categoryTitle = new QLabel(this);
    m_categoryTitle->setFont(titleFont(13));
    m_categoryNote = new QLabel(this);
    m_categoryNote->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    header->addWidget(m_categoryTitle);
    header->addStretch(1);
    header->addWidget(m_categoryNote);
    center->addLayout(header);

    QScrollArea *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QWidget *cards = new QWidget(scroll);
    m_presetGrid = new QGridLayout(cards);
    m_presetGrid->setContentsMargins(10, 10, 10, 10);
    m_presetGrid->setSpacing(10);
    m_presetGrid->setAlignment(Qt::AlignTop);
    for (int column = 0; column < 3; ++column) m_presetGrid->setColumnStretch(column, 1);
    scroll->setWidget(cards);
    center->addWidget(scroll, 1);
    body->addLayout(center, 1);

    m_presetGroup = new QButtonGroup(this);

    // Resumo
    QWidget *right = new QWidget(this);
    right->setFixedWidth(280);
    QVBoxLayout *summary = new QVBoxLayout(right);
    summary->setContentsMargins(0, 0, 0, 0);
    summary->setSpacing(6);
    m_presetName = new QLabel(right);
    m_presetName->setFont(titleFont(13));
    summary->addWidget(m_presetName);

    QGridLayout *size = new QGridLayout();
    size->setHorizontalSpacing(6);
    size->setVerticalSpacing(2);
    m_width = new QDoubleSpinBox(right);
    m_height = new QDoubleSpinBox(right);
    for (QDoubleSpinBox *box : {m_width, m_height}) {
        box->setRange(1, 100000);
        box->setKeyboardTracking(false);
    }
    size->addWidget(fieldLabel(QStringLiteral("Largura"), right), 0, 0);
    size->addWidget(fieldLabel(QStringLiteral("Altura"), right), 0, 1);
    size->addWidget(m_width, 1, 0);
    size->addWidget(m_height, 1, 1);
    summary->addLayout(size);

    summary->addWidget(fieldLabel(QStringLiteral("Resolução"), right));
    m_resolution = new QComboBox(right);
    for (int dpi : {72, 150, 300, 350, 600, 1200}) {
        m_resolution->addItem(QStringLiteral("%1 dpi").arg(dpi), dpi);
    }
    summary->addWidget(m_resolution);

    m_orientationGroup = new QButtonGroup(this);
    summary->addWidget(fieldLabel(QStringLiteral("Orientação"), right));
    summary->addLayout(choicePair(QStringLiteral("Retrato"), QStringLiteral("Paisagem"), m_orientationGroup, right));
    m_colorGroup = new QButtonGroup(this);
    summary->addWidget(fieldLabel(QStringLiteral("Cor"), right));
    summary->addLayout(choicePair(QStringLiteral("Colorido"), QStringLiteral("Preto e branco"), m_colorGroup, right));
    m_backgroundGroup = new QButtonGroup(this);
    summary->addWidget(fieldLabel(QStringLiteral("Fundo"), right));
    summary->addLayout(choicePair(QStringLiteral("Branco"), QStringLiteral("Transparente"), m_backgroundGroup, right));

    summary->addSpacing(4);
    m_guides = new QCheckBox(QStringLiteral("Guias de corte, sangria e área segura"), right);
    summary->addWidget(m_guides);
    m_guidesNote = fieldLabel(QString(), right);
    m_guidesNote->setWordWrap(true);
    m_guidesNote->setContentsMargins(22, 0, 0, 0);
    summary->addWidget(m_guidesNote);
    summary->addStretch(1);

    QPushButton *advanced = new QPushButton(QStringLiteral("Avançado: perfil de cor, bits e camadas..."), right);
    summary->addWidget(advanced);
    body->addWidget(right);

    // Rodapé
    QHBoxLayout *footer = new QHBoxLayout();
    m_footer = new QLabel(this);
    footer->addWidget(m_footer, 1);
    QPushButton *cancel = new QPushButton(QStringLiteral("Cancelar"), this);
    QPushButton *create = new QPushButton(QStringLiteral("Criar"), this);
    create->setDefault(true);
    cancel->setMinimumWidth(120);
    create->setMinimumWidth(140);
    footer->addWidget(cancel);
    footer->addWidget(create);
    main->addLayout(footer);

#if QT_VERSION < QT_VERSION_CHECK(5, 15, 0)
    connect(m_categoryGroup, SIGNAL(buttonClicked(int)), SLOT(slotCategoryChanged(int)));
    connect(m_presetGroup, SIGNAL(buttonClicked(int)), SLOT(slotPresetChanged(int)));
    connect(m_orientationGroup, SIGNAL(buttonClicked(int)), SLOT(slotOrientationChanged(int)));
#else
    connect(m_categoryGroup, &QButtonGroup::idClicked, this, &AtritoNewDocumentDialog::slotCategoryChanged);
    connect(m_presetGroup, &QButtonGroup::idClicked, this, &AtritoNewDocumentDialog::slotPresetChanged);
    connect(m_orientationGroup, &QButtonGroup::idClicked, this, &AtritoNewDocumentDialog::slotOrientationChanged);
#endif
    connect(m_width, SIGNAL(valueChanged(double)), SLOT(slotValuesEdited()));
    connect(m_height, SIGNAL(valueChanged(double)), SLOT(slotValuesEdited()));
    connect(m_resolution, SIGNAL(currentIndexChanged(int)), SLOT(slotValuesEdited()));
    connect(m_guides, SIGNAL(toggled(bool)), SLOT(slotValuesEdited()));
    connect(advanced, SIGNAL(clicked()), SLOT(slotAdvanced()));
    connect(cancel, SIGNAL(clicked()), SLOT(reject()));
    connect(create, SIGNAL(clicked()), SLOT(slotCreate()));

    // Abre em Recentes quando há algum; senão, em Ilustração
    KisConfig cfg(true);
    QString start = cfg.readEntry<QString>("AtritoNewDocumentCategory", QString());
    if (!m_categories.contains(start)) start = QStringLiteral("ilustracao");
    if (!recentPresets().isEmpty()) start = QStringLiteral("recentes");
    const int startId = m_categories.indexOf(start);
    m_categoryGroup->button(startId)->setChecked(true);
    slotCategoryChanged(startId);
}

QList<AtritoPagePreset> AtritoNewDocumentDialog::presetsFor(const QString &category) const
{
    struct Row { const char *name; double w, h; bool px; double bleed; int dpi; bool bw; const char *note; };
    QList<Row> rows;
    if (category == QLatin1String("ilustracao")) {
        rows = {{"A4", 210, 297, false, 0, 300, false, "O mais usado"},
                {"A3", 297, 420, false, 0, 300, false, "Pôster pequeno e portfólio"},
                {"A5", 148, 210, false, 0, 300, false, "Caderno e cartão grande"},
                {"Pôster", 500, 700, false, 0, 300, false, "50 × 70 cm"},
                {"Cartão-postal", 100, 150, false, 0, 300, false, "10 × 15 cm"},
                {"Capa de livro", 160, 230, false, 3, 300, false, "Com sangria para a gráfica"}};
    } else if (category == QLatin1String("quadrinhos")) {
        rows = {{"Gibi americano", 168, 260, false, 3, 600, true, "Formato dos gibis dos EUA"},
                {"Formatinho", 135, 190, false, 3, 600, true, "O gibi de banca brasileiro"},
                {"Digest", 140, 216, false, 3, 600, true, "Encadernado pequeno"},
                {"Álbum europeu", 216, 286, false, 3, 600, true, "Franco-belga, capa dura"},
                {"A4", 210, 297, false, 3, 600, true, "Fanzine e impressão caseira"},
                {"Tira", 297, 90, false, 0, 600, true, "Tirinha de jornal e redes"}};
    } else if (category == QLatin1String("manga")) {
        rows = {{"B4 comercial", 257, 364, false, 3, 600, true, "Página final em A4"},
                {"A4 fanzine", 210, 297, false, 3, 600, true, "Página final em B5"},
                {"Tankōbon", 127, 190, false, 3, 600, true, "O volume encadernado"},
                {"B5", 182, 257, false, 3, 600, true, "Doujinshi"},
                {"A5", 148, 210, false, 3, 600, true, "Doujinshi pequeno"},
                {"Yonkoma", 90, 280, false, 0, 600, true, "Tira de 4 quadros"}};
    } else if (category == QLatin1String("webtoon")) {
        rows = {{"Webtoon", 1600, 2560, true, 0, 72, false, "Trabalho em dobro; exporta a 800 px"},
                {"Webtoon final", 800, 1280, true, 0, 72, false, "Tamanho da imagem enviada"},
                {"Tira longa", 1600, 12800, true, 0, 72, false, "Capítulo inteiro numa tela"},
                {"Tapas", 940, 1400, true, 0, 72, false, "Largura do Tapas"},
                {"Celular", 1080, 1920, true, 0, 72, false, "Tela inteira"},
                {"Miniatura", 1080, 1080, true, 0, 72, false, "Capa do episódio"}};
    } else if (category == QLatin1String("digital")) {
        rows = {{"Post quadrado", 1080, 1080, true, 0, 72, false, "Instagram"},
                {"Post vertical", 1080, 1350, true, 0, 72, false, "Instagram 4:5"},
                {"Stories", 1080, 1920, true, 0, 72, false, "Stories e Reels"},
                {"Full HD", 1920, 1080, true, 0, 72, false, "Vídeo e tela"},
                {"4K", 3840, 2160, true, 0, 72, false, "Papel de parede"},
                {"Banner", 2560, 1440, true, 0, 72, false, "Capa do YouTube"}};
    } else if (category == QLatin1String("personalizado")) {
        KisConfig cfg(true);
        AtritoPagePreset p;
        p.name = QStringLiteral("Tamanho livre");
        p.note = QStringLiteral("Mude as medidas à direita");
        p.width = cfg.defImageWidth();
        p.height = cfg.defImageHeight();
        p.pixels = true;
        p.dpi = qRound(cfg.defImageResolution() * 72.0);
        p.category = category;
        return {p};
    } else if (category == QLatin1String("recentes")) {
        return recentPresets();
    }

    QList<AtritoPagePreset> result;
    for (const Row &r : rows) {
        AtritoPagePreset p;
        p.name = QString::fromUtf8(r.name);
        p.note = QString::fromUtf8(r.note);
        p.width = r.w;
        p.height = r.h;
        p.pixels = r.px;
        p.bleed = r.bleed;
        p.dpi = r.dpi;
        p.blackAndWhite = r.bw;
        p.category = category;
        result << p;
    }
    return result;
}

QList<AtritoPagePreset> AtritoNewDocumentDialog::recentPresets() const
{
    KisConfig cfg(true);
    const QStringList saved = cfg.readEntry<QStringList>("AtritoRecentPresets", QStringList());
    QList<AtritoPagePreset> result;
    for (const QString &line : saved) {
        const QStringList f = line.split(QLatin1Char('\t'));
        if (f.size() < 9) continue;
        AtritoPagePreset p;
        p.name = f[0];
        p.note = f[1];
        p.width = f[2].toDouble();
        p.height = f[3].toDouble();
        p.pixels = f[4] == QLatin1String("1");
        p.bleed = f[5].toDouble();
        p.dpi = f[6].toInt();
        p.blackAndWhite = f[7] == QLatin1String("1");
        p.category = f[8];
        if (p.width >= 1 && p.height >= 1 && p.dpi > 0) result << p;
    }
    return result;
}

void AtritoNewDocumentDialog::rememberRecent(const AtritoPagePreset &preset) const
{
    auto line = [](const AtritoPagePreset &p) {
        QString note = QStringLiteral("%1 dpi").arg(p.dpi);
        if (p.bleed > 0) note += QStringLiteral(" · sangria de %1 mm").arg(QLocale().toString(p.bleed));
        return QStringList({p.name, note, QString::number(p.width), QString::number(p.height),
                            p.pixels ? QStringLiteral("1") : QStringLiteral("0"), QString::number(p.bleed),
                            QString::number(p.dpi), p.blackAndWhite ? QStringLiteral("1") : QStringLiteral("0"),
                            p.category}).join(QLatin1Char('\t'));
    };
    QStringList list = {line(preset)};
    for (const AtritoPagePreset &p : recentPresets()) {
        const bool same = qFuzzyCompare(p.width, preset.width) && qFuzzyCompare(p.height, preset.height)
            && p.pixels == preset.pixels && qFuzzyCompare(1 + p.bleed, 1 + preset.bleed) && p.dpi == preset.dpi;
        if (!same && list.size() < kMaxRecent) list << line(p);
    }
    KisConfig cfg(false);
    cfg.writeEntry<QStringList>("AtritoRecentPresets", list);
}

void AtritoNewDocumentDialog::slotCategoryChanged(int id)
{
    if (id < 0 || id >= m_categories.size()) return;
    m_category = m_categories[id];
    const QStringList titles = {QStringLiteral("Recentes"), QStringLiteral("Ilustração"), QStringLiteral("Quadrinhos"),
                                QStringLiteral("Mangá"), QStringLiteral("Webtoon"), QStringLiteral("Digital/Redes"),
                                QStringLiteral("Personalizado")};
    const QStringList notes = {QStringLiteral("Os últimos tamanhos que você usou"),
                               QStringLiteral("Para imprimir: em milímetros, a 300 dpi"),
                               QStringLiteral("Medidas da página final, com sangria de 3 mm"),
                               QStringLiteral("Página final, com sangria de 3 mm"),
                               QStringLiteral("Em pixels, tira vertical"),
                               QStringLiteral("Em pixels, para tela"),
                               QStringLiteral("Qualquer medida")};
    m_categoryTitle->setText(titles[id]);
    m_categoryNote->setText(notes[id]);
    if (m_category != QLatin1String("recentes")) {
        KisConfig(false).writeEntry<QString>("AtritoNewDocumentCategory", m_category);
    }
    fillPresets();
}

void AtritoNewDocumentDialog::fillPresets()
{
    for (QAbstractButton *button : m_presetGroup->buttons()) {
        m_presetGroup->removeButton(button);
        delete button;
    }
    m_presets = presetsFor(m_category);
    for (int i = 0; i < m_presets.size(); ++i) {
        AtritoPresetCard *card = new AtritoPresetCard(m_presets[i], m_presetGrid->parentWidget());
        m_presetGroup->addButton(card, i);
        m_presetGrid->addWidget(card, i / 3, i % 3);
    }
    if (m_presets.isEmpty()) {
        // Recentes ainda vazio: começa com um A4
        AtritoPagePreset a4 = presetsFor(QStringLiteral("ilustracao")).first();
        showPreset(a4);
        return;
    }
    m_presetGroup->button(0)->setChecked(true);
    slotPresetChanged(0);
}

void AtritoNewDocumentDialog::slotPresetChanged(int id)
{
    if (id < 0 || id >= m_presets.size()) return;
    showPreset(m_presets[id]);
}

void AtritoNewDocumentDialog::showPreset(const AtritoPagePreset &preset)
{
    m_loading = true;
    m_base = preset;
    m_presetName->setText(preset.name);
    const QString suffix = preset.pixels ? QStringLiteral(" px") : QStringLiteral(" mm");
    for (QDoubleSpinBox *box : {m_width, m_height}) {
        box->setDecimals(preset.pixels ? 0 : 1);
        box->setSuffix(suffix);
    }
    m_width->setValue(preset.width);
    m_height->setValue(preset.height);
    int index = m_resolution->findData(preset.dpi);
    if (index < 0) {
        m_resolution->addItem(QStringLiteral("%1 dpi").arg(preset.dpi), preset.dpi);
        index = m_resolution->count() - 1;
    }
    m_resolution->setCurrentIndex(index);
    m_orientationGroup->button(preset.width > preset.height ? 1 : 0)->setChecked(true);
    m_colorGroup->button(preset.blackAndWhite ? 1 : 0)->setChecked(true);
    m_guides->setEnabled(!preset.pixels);
    m_guides->setChecked(guidesByDefault(preset));
    if (preset.pixels) {
        m_guidesNote->setText(QStringLiteral("Só nos tamanhos de impressão."));
    } else if (guidesByDefault(preset)) {
        m_guidesNote->setText(QStringLiteral("Ligadas por padrão em quadrinho e mangá. Dá para desligar."));
    } else {
        m_guidesNote->setText(QStringLiteral("Desligadas nesta categoria. Dá para ligar."));
    }
    m_loading = false;
    updateFooter();
}

void AtritoNewDocumentDialog::slotOrientationChanged(int id)
{
    const bool landscape = id == 1;
    if ((landscape && m_width->value() < m_height->value()) || (!landscape && m_width->value() > m_height->value())) {
        m_loading = true;
        const double w = m_width->value();
        m_width->setValue(m_height->value());
        m_height->setValue(w);
        m_loading = false;
        updateFooter();
    }
}

void AtritoNewDocumentDialog::slotValuesEdited()
{
    if (m_loading) return;
    const bool sizeChanged = !qFuzzyCompare(m_width->value(), m_base.width) || !qFuzzyCompare(m_height->value(), m_base.height);
    const bool swapped = qFuzzyCompare(m_width->value(), m_base.height) && qFuzzyCompare(m_height->value(), m_base.width);
    if (sizeChanged && !swapped) {
        m_presetName->setText(QStringLiteral("Personalizado"));
    }
    m_orientationGroup->button(m_width->value() > m_height->value() ? 1 : 0)->setChecked(true);
    updateFooter();
}

AtritoPagePreset AtritoNewDocumentDialog::currentValues() const
{
    AtritoPagePreset p = m_base;
    p.name = m_presetName->text();
    p.width = m_width->value();
    p.height = m_height->value();
    p.dpi = m_resolution->currentData().toInt();
    p.blackAndWhite = m_colorGroup->checkedId() == 1;
    return p;
}

void AtritoNewDocumentDialog::updateFooter()
{
    const AtritoPagePreset p = currentValues();
    if (p.pixels) {
        m_footer->setText(QStringLiteral("Documento: %1 × %2 px").arg(qRound(p.width)).arg(qRound(p.height)));
        return;
    }
    const double w = p.width + 2 * p.bleed, h = p.height + 2 * p.bleed;
    const int pw = qRound(w / 25.4 * p.dpi), ph = qRound(h / 25.4 * p.dpi);
    QString text = p.bleed > 0
        ? QStringLiteral("Documento: %1 × %2 mm com a sangria").arg(number(w, false), number(h, false))
        : QStringLiteral("Documento: %1 × %2 mm").arg(number(w, false), number(h, false));
    m_footer->setText(text + QStringLiteral(" · %1 × %2 px").arg(pw).arg(ph));
}

void AtritoNewDocumentDialog::slotAdvanced()
{
    m_wantsAdvanced = true;
    reject();
}

void AtritoNewDocumentDialog::slotCreate()
{
    const AtritoPagePreset p = currentValues();
    const double resolution = p.dpi / 72.0;   // o Krita guarda a resolução em pixels por ponto
    const double bleed = p.pixels ? 0 : p.bleed;
    qint32 width, height;
    if (p.pixels) {
        width = qRound(p.width);
        height = qRound(p.height);
    } else {
        width = qRound((p.width + 2 * bleed) / 25.4 * p.dpi);
        height = qRound((p.height + 2 * bleed) / 25.4 * p.dpi);
    }

    KoColorSpaceRegistry *registry = KoColorSpaceRegistry::instance();
    const KoColorSpace *cs = p.blackAndWhite ? registry->graya8() : registry->rgb8();
    const bool transparent = m_backgroundGroup->checkedId() == 1;
    QColor background(Qt::white);
    background.setAlpha(transparent ? 0 : 255);
    KoColor bgColor(background, cs);

    KisConfig cfg(true);
    KisDocument *doc = static_cast<KisDocument *>(KisPart::instance()->createDocument());
    if (!doc->newImage(p.name, width, height, cs, bgColor, cfg.defaultBackgroundStyle(),
                       cfg.numDefaultLayers(), QString(), resolution)) {
        delete doc;
        return;
    }

    if (m_guides->isChecked() && !p.pixels) {
        // As guias ficam em pontos, a unidade interna do documento
        const double ptPerMm = 72.0 / 25.4;
        const double docW = width / resolution, docH = height / resolution;
        const double trim = bleed * ptPerMm, safe = (bleed + kSafeMarginMm) * ptPerMm;
        KisGuidesConfig guides = doc->guidesConfig();
        guides.removeAllGuides();
        QList<qreal> vertical, horizontal;
        if (trim > 0) {
            vertical << trim << docW - trim;
            horizontal << trim << docH - trim;
        }
        vertical << safe << docW - safe;
        horizontal << safe << docH - safe;
        guides.setVerticalGuideLines(vertical);
        guides.setHorizontalGuideLines(horizontal);
        guides.setShowGuides(true);
        guides.setLockGuides(true);
        guides.setUnitType(KoUnit::Millimeter);
        doc->setGuidesConfig(guides);
    }

    // as camadas e a aba são as mesmas da tela inicial
    m_aba = p.category == QLatin1String("quadrinhos") || p.category == QLatin1String("manga") || p.category == QLatin1String("webtoon")
        ? QStringLiteral("quadrinhos") : QStringLiteral("ilustracao");
    KisNodeSP ativa = AtritoMotor::camadasDaAba(doc, doc->image(), m_aba);
    doc->setModified(false);
    rememberRecent(p);
    KisPart::instance()->addDocument(doc);
    if (AtritoJanela *janela = AtritoJanela::instancia()) {
        janela->motor()->janela()->addViewAndNotifyLoadingCompleted(doc);
        janela->motor()->comeca(ativa);
    }
    accept();
}
