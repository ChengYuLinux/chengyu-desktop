#include <QQmlEngine>
#include <QQmlContext>
#include "../../../common/settings/panelappearance.h"
#include "../../../common/glass/glassprofilewatcher.h"
#include "../../../common/glass/theme.h"
#include <QQmlExtensionPlugin>

#include <Plasma/Plasma>

class ComponentsPlugin : public QQmlExtensionPlugin
{
    Q_PLUGIN_METADATA(IID QQmlExtensionInterface_iid)
    Q_OBJECT
public:
    void initializeEngine(QQmlEngine *engine, const char *uri) override
    {
        Q_UNUSED(uri)
        if (Chengyu::isSession()) {
            auto *watcher = Chengyu::GlassProfileWatcher::instance();
            const auto refresh = [engine] {
                engine->rootContext()->setContextProperty(QStringLiteral("chengyuSessionProfile"), Chengyu::liveGlassProfile());
            };
            refresh();
            connect(watcher, &Chengyu::GlassProfileWatcher::changed, engine, refresh);
        }
        engine->setProperty("_kirigamiTheme", QStringLiteral("KirigamiPlasmaStyle"));
    }
    void registerTypes(const char *uri) override
    {
        Q_UNUSED(uri)
    }
};

#include "componentsplugin.moc"
