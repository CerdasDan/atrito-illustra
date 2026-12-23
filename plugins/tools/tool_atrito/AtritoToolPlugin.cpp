/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "AtritoToolPlugin.h"
#include "AtritoFerramenta.h"

#include <KoToolRegistry.h>
#include <kpluginfactory.h>

K_PLUGIN_FACTORY_WITH_JSON(AtritoToolPluginFactory, "kritatoolatrito.json", registerPlugin<AtritoToolPlugin>();)

AtritoToolPlugin::AtritoToolPlugin(QObject *parent, const QVariantList &)
    : QObject(parent)
{
    KoToolRegistry::instance()->add(new AtritoFerramentaFactory());
}

#include "AtritoToolPlugin.moc"
