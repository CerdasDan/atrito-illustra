/*
 *  SPDX-FileCopyrightText: 2002 Patrick Julien <freak@codepimps.org>
 *  SPDX-FileCopyrightText: 2009 Sven Langkamp <sven.langkamp@gmail.com>
 *  SPDX-FileCopyrightText: 2011 Silvio Heinrich <plassy@web.de>
 *  SPDX-FileCopyrightText: 2011 Srikanth Tiyyagura <srikanth.tulasiram@gmail.com>
 *  SPDX-FileCopyrightText: 2011 José Luis Vergara <pentalis@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_preset_chooser.h"

#include <QVBoxLayout>
#include <QPainter>
#include <QAbstractItemDelegate>
#include <QStyleOptionViewItem>
#include <QSortFilterProxyModel>
#include <KisResourceModel.h>
#include <QApplication>

#include <kis_config.h>
#include <klocalizedstring.h>
#include <KisKineticScroller.h>

#include <KoIcon.h>
#include <KisResourceItemChooser.h>
#include <KisResourceItemChooserSync.h>
#include <KisResourceItemListView.h>
#include <KisResourceLocator.h>
#include <KisResourceTypes.h>

#include <brushengine/kis_paintop_settings.h>
#include <brushengine/kis_paintop_preset.h>
#include "kis_config_notifier.h"
#include <kis_icon.h>
#include <KisResourceModelProvider.h>
#include <KisTagFilterResourceProxyModel.h>
#include <KisResourceThumbnailCache.h>
#include <KisResourceMetaDataModel.h>
#include <AtritoLook.h>
#include <QPainterPath>
#include <QtMath>
#include <random>


/// The resource item delegate for rendering the resource preview
class KisPresetDelegate : public QAbstractItemDelegate
{
public:
    KisPresetDelegate(QObject * parent = 0)
        : QAbstractItemDelegate(parent)
        , m_showText(false)
        , m_useDirtyPresets(false) {}

    ~KisPresetDelegate() override {}

    /// reimplemented
    void paint(QPainter *, const QStyleOptionViewItem &, const QModelIndex &) const override;

    /// reimplemented
    QSize sizeHint(const QStyleOptionViewItem & option, const QModelIndex &) const override {
        return option.decorationSize;
    }

    void setShowText(bool showText) {
        m_showText = showText;
    }

    void setUseDirtyPresets(bool value) {
        m_useDirtyPresets = value;
    }

private:
    bool m_showText;
    bool m_useDirtyPresets;
};


//-----------------------------------------------------------------------------
// Atrito Illustra: a lista de pincéis do Atrito Studio. Cada linha tem o nome,
// o número e uma prévia do traço desenhada como no Studio (brushStroke() em
// atritopanels.cpp): pontas leves e meio firme. O tipo do traço sai do motor do
// pincel e do nome; ainda não é o traço real do pincel.

namespace {

enum class AtritoStrokeKind { Hard, Soft, Dry };

struct AtritoStrokeLook {
    AtritoStrokeKind kind;
    double size;     // espessura no meio do traço, em px
    double minRatio; // espessura das pontas em relação ao meio
};

AtritoStrokeLook atritoStrokeLook(const QString &name, const QString &paintopId)
{
    const QString n = name.toLower();
    auto has = [&n](std::initializer_list<const char *> words) {
        for (const char *w : words) {
            if (n.contains(QLatin1String(w))) return true;
        }
        return false;
    };
    if (paintopId == QLatin1String("hairybrush") || has({"bristle", "dry", "seco", "rough"})) {
        return {AtritoStrokeKind::Dry, 8.0, 0.7};
    }
    if (paintopId == QLatin1String("sprayop") || paintopId == QLatin1String("particlebrush")
        || has({"pencil", "lápis", "lapis", "charcoal", "chalk", "carv", "graphite", "crayon", "texture", "airbrush", "spray", "soft"})) {
        const bool wide = has({"airbrush", "spray", "soft"});
        return {AtritoStrokeKind::Soft, wide ? 11.0 : 2.4, wide ? 0.8 : 0.6};
    }
    if (has({"marker", "marcador", "flat", "block", "eraser", "fill"})) {
        return {AtritoStrokeKind::Hard, 9.0, 1.0};
    }
    if (has({"ink", "nanquim", "fineliner", "pen", "caneta", "liner"})) {
        return {AtritoStrokeKind::Hard, 4.0, 0.15};
    }
    return {AtritoStrokeKind::Hard, 5.0, 0.35};
}

QPixmap atritoStroke(const AtritoStrokeLook &look, int width, int height, const QColor &color, qreal dpr)
{
    static QHash<QString, QPixmap> cache;
    const QString key = QStringLiteral("%1 %2 %3 %4 %5 %6 %7").arg(int(look.kind)).arg(look.size)
        .arg(look.minRatio).arg(width).arg(height).arg(color.name()).arg(dpr);
    auto it = cache.constFind(key);
    if (it != cache.constEnd()) return it.value();

    QPixmap result(qRound(width * dpr), qRound(height * dpr));
    result.setDevicePixelRatio(dpr);
    result.fill(Qt::transparent);
    QPainter p(&result);
    p.setRenderHint(QPainter::Antialiasing);

    const double top = qBound(1.2, look.size, 15.0);
    const double low = look.minRatio * top;
    auto point = [&](double t) {
        return QPointF(8 + t * (width - 16), height / 2.0 + 5.5 * std::sin(M_PI * 2 * t - 0.2));
    };
    auto widthAt = [&](double t) {
        return low + (top - low) * std::pow(std::sin(M_PI * t), 0.6);
    };

    if (look.kind == AtritoStrokeKind::Hard) {
        QPolygonF up, down;
        for (int i = 0; i <= 60; i++) {
            const double t = i / 60.0;
            const QPointF c = point(t);
            const QPointF d = point(qMin(1.0, t + 0.01)) - point(qMax(0.0, t - 0.01));
            const double length = std::hypot(d.x(), d.y());
            const QPointF normal(-d.y() / length, d.x() / length);
            const double half = qMax(0.5, widthAt(t) / 2);
            up << c + normal * half;
            down.prepend(c - normal * half);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPolygon(up + down);
    } else {
        // macio: o grão do papel aparece; seco: fios compridos
        std::minstd_rand random(7);
        p.setPen(QPen(color, 0.9));
        const int count = look.kind == AtritoStrokeKind::Dry ? 520 : 700;
        for (int i = 0; i < count; i++) {
            const double t = (random() % 10000) / 10000.0;
            const double half = qMax(1.0, widthAt(t) / 2 + 0.4);
            const double off = ((random() % 2000) / 1000.0 - 1) * half;
            const QPointF c = point(t) + QPointF(0, off);
            const double len = look.kind == AtritoStrokeKind::Dry ? 2.5 + (random() % 10) / 2.0
                                                                  : 0.4 + (random() % 10) / 12.0;
            p.drawLine(c, c + QPointF(len, 0));
        }
    }
    p.end();
    cache.insert(key, result);
    return result;
}

} // namespace

void KisPresetDelegate::paint(QPainter * painter, const QStyleOptionViewItem & option, const QModelIndex & index) const
{
    painter->save();
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    if (!(option.state & QStyle::State_Enabled)) {
        painter->setOpacity(0.2);
    }

    if (!index.isValid()) {
        painter->restore();
        return;
    }

    bool dirty = index.data(Qt::UserRole + KisAbstractResourceModel::Dirty).toBool();

    // Atrito Illustra: no modo de lista, a linha do Atrito Studio
    if (m_showText && AtritoLook::active()) {
        const AtritoLook::Colors &c = AtritoLook::colors();
        const QRect row = option.rect;
        const bool on = option.state & QStyle::State_Selected;
        const QColor fg = on ? QColor(Qt::white) : c.ink;
        if (on) {
            painter->fillRect(row, Qt::black);
            painter->fillRect(row.adjusted(0, 1, 0, -1), c.active);
            AtritoLook::drawLamp(*painter, QPoint(row.x() + 12, row.y() + 12));
        } else if (option.state & QStyle::State_MouseOver) {
            painter->fillRect(row, c.hover);
        }
        const QString name = index.data(Qt::UserRole + KisAbstractResourceModel::Name).toString().replace("_", " ")
            + ((m_useDirtyPresets && dirty) ? QStringLiteral(" *") : QString());
        const QString number = QString::number(index.row() + 1);
        painter->setPen(fg);
        const int textLeft = row.x() + (on ? 23 : 10);
        const QRect nameRect(textLeft, row.y() + 2, row.width() - (textLeft - row.x()) - 40, 20);
        painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                          painter->fontMetrics().elidedText(name, Qt::ElideRight, nameRect.width()));
        painter->drawText(QRect(row.x(), row.y() + 2, row.width() - 10, 20), Qt::AlignRight | Qt::AlignVCenter, number);

        const QVariantMap metaData = index.data(Qt::UserRole + KisAbstractResourceModel::MetaData).toMap();
        const AtritoStrokeLook look = atritoStrokeLook(name, metaData.value(QStringLiteral("paintopid")).toString());
        const int strokeWidth = qMin(216, row.width() - 20);
        const int strokeHeight = qMax(16, qMin(28, row.height() - 24));
        if (strokeWidth > 40) {
            const QPixmap stroke = atritoStroke(look, strokeWidth, strokeHeight, fg, painter->device()->devicePixelRatioF());
            painter->drawPixmap(row.x() + (row.width() - strokeWidth) / 2, row.y() + 22, stroke);
        }
        painter->restore();
        return;
    }

    QImage preview = KisResourceThumbnailCache::instance()->getImage(index);

    if (preview.isNull()) {
        preview = QImage(512, 512, QImage::Format_RGB32);
        preview.fill(Qt::red);
    }

    qreal devicePixelRatioF = painter->device()->devicePixelRatioF();

    QRect paintRect = option.rect.adjusted(1, 1, -1, -1);
    if (!m_showText) {
        QImage previewHighDpi =
            KisResourceThumbnailCache::instance()->getImage(index,
                                                             paintRect.size() * devicePixelRatioF,
                                                             Qt::IgnoreAspectRatio,
                                                             Qt::SmoothTransformation);
        previewHighDpi.setDevicePixelRatio(devicePixelRatioF);
        painter->drawImage(paintRect.x(), paintRect.y(), previewHighDpi);
    }
    else {
        QSize pixSize(paintRect.height(), paintRect.height());
        QImage previewHighDpi = KisResourceThumbnailCache::instance()->getImage(index,
                                                                                 pixSize * devicePixelRatioF,
                                                                                 Qt::KeepAspectRatio,
                                                                                 Qt::SmoothTransformation);
        previewHighDpi.setDevicePixelRatio(devicePixelRatioF);
        painter->drawImage(paintRect.x(), paintRect.y(), previewHighDpi);

        // Put an asterisk after the preset if it is dirty. This will help in case the pixmap icon is too small

        QString dirtyPresetIndicator = QString("");
        if (m_useDirtyPresets && dirty) {
            dirtyPresetIndicator = QString("*");
        }

//        qreal brushSize = metaData["paintopSize"].toReal();
//        qDebug() << "brushsize" << brushSize;
//        QString brushSizeText;
//        // Disable displayed decimal precision beyond a certain brush size
//        if (brushSize < 100) {
//            brushSizeText = QString::number(brushSize, 'g', 3);
//        }
//        else {
//            brushSizeText = QString::number(brushSize, 'f', 0);
//        }

//        painter->drawText(pixSize.width() + 10, option.rect.y() + option.rect.height() - 10, brushSizeText); // brush size

        QString presetDisplayName = index.data(Qt::UserRole + KisAbstractResourceModel::Name).toString().replace("_", " "); // don't need underscores that might be part of the file name
        painter->drawText(pixSize.width() + 10, option.rect.y() + option.rect.height() - 10, presetDisplayName.append(dirtyPresetIndicator));

    }

    if (m_useDirtyPresets && dirty) {
        const QIcon icon = KisIconUtils::loadIcon("dirty-preset");
        QPixmap pixmap = icon.pixmap(QSize(16,16));
        painter->drawPixmap(paintRect.x() + 3, paintRect.y() + 3, pixmap);
    }

    if (index.data(Qt::UserRole + KisAbstractResourceModel::BrokenStatus).toBool()) {
        const QIcon icon = KisIconUtils::loadIcon("broken-preset");
        icon.paint(painter, QRect(paintRect.x() + paintRect.height() - 25, paintRect.y() + paintRect.height() - 25, 25, 25));
    }

    if (option.state & QStyle::State_Selected) {
        painter->setCompositionMode(QPainter::CompositionMode_HardLight);
        painter->setOpacity(1.0);
        painter->fillRect(option.rect, option.palette.highlight());

        // highlight is not strong enough to pick out preset. draw border around it.
        painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
        painter->setPen(QPen(option.palette.highlight(), 4, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        QRect selectedBorder = option.rect.adjusted(2 , 2, -2, -2); // constrict the rectangle so it doesn't bleed into other presets
        painter->drawRect(selectedBorder);
    }

    painter->restore();

}

KisPresetChooser::KisPresetChooser(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("KisPresetChooser");

    QVBoxLayout * layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_chooser = new KisResourceItemChooser(ResourceType::PaintOpPresets, false, this);
    m_chooser->setRowHeight(50);
    m_delegate = new KisPresetDelegate(this);
    m_chooser->setItemDelegate(m_delegate);
    m_chooser->setSynced(true);
    m_chooser->showImportExportBtns(false);
    layout->addWidget(m_chooser);

    connect(m_chooser, SIGNAL(resourceSelected(KoResourceSP )),
            this, SLOT(slotResourceWasSelected(KoResourceSP )));

    connect(m_chooser, SIGNAL(resourceSelected(KoResourceSP )),
            this, SIGNAL(resourceSelected(KoResourceSP )));
    connect(m_chooser, SIGNAL(resourceClicked(KoResourceSP )),
            this, SIGNAL(resourceClicked(KoResourceSP )));

    connect(m_chooser, &KisResourceItemChooser::listViewModeChanged, this, &KisPresetChooser::showHideBrushNames);

    m_mode = ViewMode::THUMBNAIL;
    // Atrito Illustra: nos temas Atrito, a lista com prévia do traço vem primeiro
    if (AtritoLook::active()) {
        m_chooser->setRowHeight(54);
        m_mode = ViewMode::DETAIL;
        updateViewSettings();
    }

    connect(KisConfigNotifier::instance(), SIGNAL(configChanged()),
            SLOT(notifyConfigChanged()));


    notifyConfigChanged();
}

KisPresetChooser::~KisPresetChooser()
{
}

void KisPresetChooser::setViewMode(KisPresetChooser::ViewMode mode)
{
    m_mode = mode;
    updateViewSettings();
}

void KisPresetChooser::setViewModeToThumbnail()
{
    setViewMode(KisPresetChooser::ViewMode::THUMBNAIL);
}

void KisPresetChooser::setViewModeToDetail()
{
    setViewMode(KisPresetChooser::ViewMode::DETAIL);
}

void KisPresetChooser::notifyConfigChanged()
{
    KisConfig cfg(true);
    m_delegate->setUseDirtyPresets(cfg.useDirtyPresets());
    setIconSize(cfg.presetIconSize());
}

void KisPresetChooser::slotResourceWasSelected(KoResourceSP resource)
{
    m_currentPresetConnections.clear();
    if (!resource) return;

    KisPaintOpPresetSP preset = resource.dynamicCast<KisPaintOpPreset>();
    KIS_SAFE_ASSERT_RECOVER_RETURN(preset);

    m_currentPresetConnections.addUniqueConnection(
        preset->updateProxy(), SIGNAL(sigSettingsChanged()),
        this, SLOT(slotCurrentPresetChanged()));
}

void KisPresetChooser::slotCurrentPresetChanged()
{
    KoResourceSP currentResource = m_chooser->currentResource();
    if (!currentResource) return;

    QModelIndex index = m_chooser->tagFilterModel()->indexForResource(currentResource);
    Q_EMIT m_chooser->tagFilterModel()->dataChanged(index,
                                               index,
                                               {Qt::UserRole + KisAbstractResourceModel::Thumbnail});
}

void KisPresetChooser::updateViewSettings()
{
    switch (m_mode) {
    case ViewMode::THUMBNAIL: {
        m_chooser->setListViewMode(ListViewMode::IconGrid);
        m_delegate->setShowText(false);
        break;
    }
    case ViewMode::DETAIL: {
        m_chooser->setListViewMode(ListViewMode::Detail);
        m_delegate->setShowText(true);
        break;
    }
    }
}

void KisPresetChooser::setCurrentResource(KoResourceSP resource)
{
    m_chooser->setCurrentResource(resource);
}

KoResourceSP KisPresetChooser::currentResource() const
{
    return m_chooser->currentResource();
}

void KisPresetChooser::showTaggingBar(bool show)
{
    m_chooser->showTaggingBar(show);
}

KisResourceItemChooser *KisPresetChooser::itemChooser()
{
    return m_chooser;
}

void KisPresetChooser::setPresetFilter(const QString& paintOpId)
{
    QMap<QString, QVariant> metaDataFilter;
    if (!paintOpId.isEmpty()) { // empty means "all"
        metaDataFilter["paintopid"] = paintOpId;
    }
    m_chooser->tagFilterModel()->setMetaDataFilter(metaDataFilter);
    updateViewSettings();
}

void KisPresetChooser::setIconSize(int newSize)
{
    KisResourceItemChooserSync* chooserSync = KisResourceItemChooserSync::instance();
    chooserSync->setBaseLength(newSize);
}

int KisPresetChooser::iconSize()
{
    KisResourceItemChooserSync* chooserSync = KisResourceItemChooserSync::instance();
    return chooserSync->baseLength();
}

void KisPresetChooser::saveIconSize()
{
    // save icon size
    if (KisConfig(true).presetIconSize() != iconSize()) {
        KisConfig(false).setPresetIconSize(iconSize());
    }
}

void KisPresetChooser::showHideBrushNames(ListViewMode newViewMode)
{
    switch (newViewMode) {
    case ListViewMode::Detail: {
        m_delegate->setShowText(true);
        break;
    }
    default: {
        m_delegate->setShowText(false);
    }
    }
}
