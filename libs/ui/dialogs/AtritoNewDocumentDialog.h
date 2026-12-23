/*
 * Atrito Illustra: a tela de novo documento.
 * Categorias à esquerda, tamanhos prontos no meio e um resumo curto à direita.
 * As opções completas do Krita continuam no botão Avançado.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITONEWDOCUMENTDIALOG_H
#define ATRITONEWDOCUMENTDIALOG_H

#include <QDialog>
#include <QList>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGridLayout;
class QLabel;
class QAbstractButton;

struct AtritoPagePreset {
    QString name;
    QString note;
    double width {0};    // milímetros ou pixels, sem a sangria
    double height {0};
    bool pixels {false};
    double bleed {0};    // milímetros, de cada lado
    int dpi {300};
    bool blackAndWhite {false};
    QString category;
};

class AtritoNewDocumentDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AtritoNewDocumentDialog(QWidget *parent = nullptr);

    /// A pessoa pediu as opções completas do Krita (Avançado)
    bool wantsAdvanced() const { return m_wantsAdvanced; }

public:
    /// A aba que combina com o tamanho escolhido
    QString aba() const { return m_aba; }

private Q_SLOTS:
    void slotCategoryChanged(int id);
    void slotPresetChanged(int id);
    void slotOrientationChanged(int id);
    void slotValuesEdited();
    void slotAdvanced();
    void slotCreate();

private:
    QList<AtritoPagePreset> presetsFor(const QString &category) const;
    QList<AtritoPagePreset> recentPresets() const;
    void rememberRecent(const AtritoPagePreset &preset) const;
    void fillPresets();
    void showPreset(const AtritoPagePreset &preset);
    AtritoPagePreset currentValues() const;
    void updateFooter();

    QStringList m_categories;
    QString m_category;
    QList<AtritoPagePreset> m_presets;
    bool m_loading {false};
    bool m_wantsAdvanced {false};

    QButtonGroup *m_categoryGroup {nullptr};
    QButtonGroup *m_presetGroup {nullptr};
    QButtonGroup *m_orientationGroup {nullptr};
    QButtonGroup *m_colorGroup {nullptr};
    QButtonGroup *m_backgroundGroup {nullptr};
    QGridLayout *m_presetGrid {nullptr};
    QLabel *m_categoryTitle {nullptr};
    QLabel *m_categoryNote {nullptr};
    QLabel *m_presetName {nullptr};
    QDoubleSpinBox *m_width {nullptr};
    QDoubleSpinBox *m_height {nullptr};
    QComboBox *m_resolution {nullptr};
    QCheckBox *m_guides {nullptr};
    QLabel *m_guidesNote {nullptr};
    QLabel *m_footer {nullptr};
    AtritoPagePreset m_base;
    QString m_aba {QStringLiteral("ilustracao")};
};

#endif // ATRITONEWDOCUMENTDIALOG_H
