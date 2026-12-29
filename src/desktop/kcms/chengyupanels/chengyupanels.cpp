// SPDX-License-Identifier: GPL-2.0-or-later

#include "../../../common/glass/material.h"
#include "../../../common/settings/panelappearance.h"
#include "../../../common/settings/shellpreview.h"

#include <KLocalizedString>
#include <KPluginFactory>
#include <KQuickConfigModule>
#include <QDBusReply>
#include <QLocale>
#include <QColorDialog>
#include <QPointer>
#include <QApplication>

using namespace Qt::StringLiterals;

class ChengyuPanels : public KQuickConfigModule
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap appearance READ appearance NOTIFY appearanceChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool available READ available NOTIFY appearanceChanged)
    Q_PROPERTY(bool glassMaterialActive READ glassMaterialActive NOTIFY glassMaterialActiveChanged)
    Q_PROPERTY(bool solidTheme READ solidTheme NOTIFY glassMaterialActiveChanged)

public:
    ChengyuPanels(QObject *parent, const KPluginMetaData &metadata)
        : KQuickConfigModule(parent, metadata)
    {
        setButtons(Apply | Default);
        const auto watcher = KConfigWatcher::create(KSharedConfig::openConfig(u"plasmarc"_s));
        connect(watcher.get(), &KConfigWatcher::configChanged, this, [this, watcher](const KConfigGroup &group) {
            if (group.name() == u"Theme") {
                if (!glassMaterialActive() && m_picker) {
                    m_picker->reject();
                }
                Q_EMIT glassMaterialActiveChanged();
                updateState();
            }
        });
    }

    QVariantMap appearance() const { return m_draft; }
    QString error() const { return m_error; }
    bool available() const { return !m_saved.isEmpty(); }
    bool glassMaterialActive() const { return Chengyu::isCompatibleGlassTheme(Chengyu::plasmaTheme()); }
    bool solidTheme() const
    {
        const auto theme = Chengyu::plasmaTheme();
        return theme == u"chengyu-light" || theme == u"chengyu-dark";
    }

    Q_INVOKABLE void change(const QString &role, const QString &key, int value)
    {
        if (!available() || !m_draft.contains(role)) {
            return;
        }
        auto panel = m_draft.value(role).toMap();
        if (!panel.contains(key)) {
            return;
        }
        panel[key] = value;
        if (key == u"material" && value >= 0 && value < 4) {
            constexpr int blur[] = {5, 8, 12, 0};
            constexpr int highlight[] = {50, 25, 10, 0};
            panel[u"blur"_s] = blur[value];
            panel[u"highlight"_s] = highlight[value];
        }
        auto next = m_draft;
        next[role] = role == u"glass" ? Chengyu::normalizedGlassAppearance(panel)
                                      : Chengyu::normalizedPanelAppearance(panel, role == u"dock");
        setDraft(next);
    }

    Q_INVOKABLE void chooseColor(const QString &key, const QString &title, const QColor &initial)
    {
        if (!available() || !glassMaterialActive() || m_picker) {
            return;
        }
        auto *picker = new QColorDialog(initial, QApplication::activeWindow());
        m_picker = picker;
        picker->setWindowTitle(title);
        picker->setWindowModality(Qt::ApplicationModal);
        picker->setAttribute(Qt::WA_DeleteOnClose);
        connect(this, &QObject::destroyed, picker, &QObject::deleteLater);
        connect(picker, &QColorDialog::currentColorChanged, this, [this, key](const QColor &color) {
            m_preview.update({Chengyu::encodePanelAppearances(withColor(m_draft, key, color))});
        });
        connect(picker, &QDialog::finished, this, [this, picker, key](int result) {
            m_picker.clear();
            if (result == QDialog::Accepted) {
                const auto next = withColor(m_draft, key, picker->currentColor());
                if (next != m_draft) {
                    setDraft(next);
                    return;
                }
            }
            previewDraft();
        });
        picker->open();
    }

    Q_INVOKABLE void resetColors()
    {
        auto next = m_draft;
        auto glass = next.value(u"glass"_s).toMap();
        glass.remove(u"baseColor"_s);
        glass.remove(u"textColor"_s);
        glass.remove(u"iconColor"_s);
        glass.remove(u"disabledColor"_s);
        glass.remove(u"shortcutColor"_s);
        glass.remove(u"selectedColor"_s);
        next[u"glass"_s] = glass;
        setDraft(next);
    }

public Q_SLOTS:
    void load() override
    {
        if (m_picker) {
            m_picker->reject();
        }
        m_preview.reset();
        const QDBusReply<QByteArray> reply = call(u"chengyuPanelAppearance"_s);
        m_saved = reply.isValid() ? Chengyu::decodePanelAppearances(reply.value()) : QVariantMap{};
        m_draft = m_saved;
        setError(available() ? QString{} : localized("The Chengyu desktop shell is unavailable.", "无法连接澄屿桌面。"));
        updateState();
    }

    void defaults() override
    {
        if (available()) {
            setDraft(defaultAppearance());
        }
    }

    void save() override
    {
        if (m_saved == m_draft) {
            return;
        }
        const QDBusReply<bool> reply = call(u"applyChengyuPanels"_s, {Chengyu::encodePanelAppearances(m_draft)});
        if (!reply.isValid() || !reply.value()) {
            setError(localized("The panel settings could not be saved.", "无法保存面板设置。"));
            return;
        }
        m_preview.reset();
        m_saved = m_draft;
        setError({});
        updateState();
    }

Q_SIGNALS:
    void appearanceChanged();
    void errorChanged();
    void glassMaterialActiveChanged();

private:
    QString localized(const char *english, const char *chinese) const
    {
        return QLocale().language() == QLocale::Chinese ? QString::fromUtf8(chinese) : i18n(english);
    }

    QDBusMessage call(const QString &method, const QVariantList &arguments = {}) const
    {
        auto request = QDBusMessage::createMethodCall(u"org.kde.plasmashell"_s, u"/PlasmaShell"_s, u"org.kde.PlasmaShell"_s, method);
        request.setArguments(arguments);
        request.setAutoStartService(false);
        return QDBusConnection::sessionBus().call(request, QDBus::Block, 1500);
    }

    void setError(const QString &error)
    {
        if (m_error != error) {
            m_error = error;
            Q_EMIT errorChanged();
        }
    }

    void setDraft(const QVariantMap &next)
    {
        if (m_draft == next) {
            return;
        }
        m_draft = next;
        setError({});
        previewDraft();
        updateState();
    }

    static QVariantMap withColor(QVariantMap values, const QString &key, const QColor &color)
    {
        auto glass = values.value(u"glass"_s).toMap();
        glass[key] = color.name();
        values[u"glass"_s] = Chengyu::normalizedGlassAppearance(glass);
        return values;
    }

    void previewDraft()
    {
        if (m_draft == m_saved) {
            m_preview.reset();
        } else {
            m_preview.update({Chengyu::encodePanelAppearances(m_draft)});
        }
    }

    QVariantMap defaultAppearance() const
    {
        auto defaults = Chengyu::normalizedPanelAppearances();
        if (glassMaterialActive()) {
            return defaults;
        }
        defaults[u"glass"_s] = m_draft.value(u"glass"_s);
        for (const auto *role : {u"topBar", u"dock"}) {
            const QString name = QString::fromUtf16(role);
            auto panel = defaults.value(name).toMap();
            const auto current = m_draft.value(name).toMap();
            panel[u"inheritGlass"_s] = current.value(u"inheritGlass"_s);
            for (const auto *key : Chengyu::materialKeys) {
                const QString setting = QString::fromUtf16(key);
                panel[setting] = current.value(setting);
            }
            defaults[name] = panel;
        }
        return defaults;
    }

    void updateState()
    {
        setNeedsSave(m_draft != m_saved);
        setRepresentsDefaults(m_draft == defaultAppearance());
        Q_EMIT appearanceChanged();
    }

    QPointer<QColorDialog> m_picker;
    QVariantMap m_saved;
    QVariantMap m_draft;
    QString m_error;
    Chengyu::ShellPreview m_preview{u"previewChengyuPanels"_s, {QByteArray{}}};
};

K_PLUGIN_CLASS_WITH_JSON(ChengyuPanels, "kcm_chengyupanels.json")

#include "chengyupanels.moc"
