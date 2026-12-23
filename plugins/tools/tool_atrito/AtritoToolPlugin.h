/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef ATRITOTOOLPLUGIN_H
#define ATRITOTOOLPLUGIN_H

#include <QObject>
#include <QVariant>

class AtritoToolPlugin : public QObject
{
    Q_OBJECT
public:
    AtritoToolPlugin(QObject *parent, const QVariantList &);
};

#endif
