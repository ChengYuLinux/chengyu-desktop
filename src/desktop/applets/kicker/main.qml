/*
    SPDX-FileCopyrightText: 2014-2015 Eike Hein <hein@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.kde.plasma.private.kicker as Kicker

PlasmoidItem {
    id: kicker

    signal reset
    signal modelRefreshed

    readonly property bool isDash: Plasmoid.configuration.chengyuDashboard

    switchWidth: isDash || !fullRepresentationItem ? 0 : fullRepresentationItem.Layout.minimumWidth
    switchHeight: isDash || !fullRepresentationItem ? 0 : fullRepresentationItem.Layout.minimumHeight

    // this is a bit of a hack to prevent Plasma from spawning a dialog on its own when we're Dash
    preferredRepresentation: isDash ? fullRepresentation : null

    compactRepresentation: isDash ? null : compactRepresentationComponent
    fullRepresentation: isDash ? compactRepresentationComponent : menuRepresentationComponent

    readonly property Component itemListDialogComponent: Component {
        ItemListDialog {}
    }

    property bool dashboardRequested: false
    readonly property Kicker.RootModel rootModel: modelLoader.item?.rootModel ?? null
    readonly property Kicker.RunnerModel runnerModel: modelLoader.item?.runnerModel ?? null
    readonly property Kicker.KAStatsFavoritesModel globalFavorites: rootModel ? rootModel.favoritesModel as Kicker.KAStatsFavoritesModel : null
    readonly property Kicker.SimpleFavoritesModel systemFavorites: rootModel ? rootModel.systemFavoritesModel as Kicker.SimpleFavoritesModel : null

    Plasmoid.icon: Plasmoid.configuration.useCustomButtonImage ? Plasmoid.configuration.customButtonImage : Plasmoid.configuration.icon

    onSystemFavoritesChanged: {
        if (systemFavorites) {
            systemFavorites.favorites = Plasmoid.configuration.favoriteSystemActions;
        }
    }

    function action_menuedit() {
        processRunner.runMenuEditor();
    }

    Component {
        id: compactRepresentationComponent
        CompactRepresentation {
            dashWindowComponent: dashboardRepresentationComponent
            toolTipSubText: kicker.toolTipSubText
            onDashboardRequested: kicker.dashboardRequested = true
        }
    }

    Component {
        id: menuRepresentationComponent
        MenuRepresentation {
            globalFavorites: kicker.globalFavorites
            systemFavorites: kicker.systemFavorites
            rootModel: kicker.rootModel
            runnerModel: kicker.runnerModel
            onInteractionConcluded: kicker.expanded = false
        }
    }

    Component {
        id: dashboardRepresentationComponent
        DashboardRepresentation {
            globalFavorites: kicker.globalFavorites
            systemFavorites: kicker.systemFavorites
            rootModel: kicker.rootModel
            runnerModel: kicker.runnerModel
            onInteractionConcluded: toggle()
        }
    }

    // A dashboard button can stay on a panel without loading its application and search models.
    Loader {
        id: modelLoader
        active: !kicker.isDash || kicker.dashboardRequested

        sourceComponent: Item {
            readonly property alias rootModel: rootModelInstance
            readonly property alias runnerModel: runnerModelInstance

            Kicker.RootModel {
                id: rootModelInstance

                autoPopulate: false

                appNameFormat: kicker.isDash ? 0 : Plasmoid.configuration.appNameFormat // appNameFormat = 0 -> AppName Only
                flat: kicker.isDash || Plasmoid.configuration.limitDepth
                sorted: Plasmoid.configuration.alphaSort
                showSeparators: !kicker.isDash && !sorted
                showRootSeparator: !kicker.isDash
                highlightNewlyInstalledApps: Plasmoid.configuration.highlightNewlyInstalledApps
                // TODO: appletInterface property now can be ported to "applet" and have the real Applet* assigned directly
                appletInterface: kicker

                showAllApps: kicker.isDash
                showAllAppsCategorized: true
                showTopLevelItems: !kicker.isDash
                showRecentApps: Plasmoid.configuration.showRecentApps
                showRecentDocs: Plasmoid.configuration.showRecentDocs
                showRecentFolders: Plasmoid.configuration.showRecentFolders
                recentOrdering: Plasmoid.configuration.recentOrdering

                onShowRecentAppsChanged: {
                    Plasmoid.configuration.showRecentApps = showRecentApps;
                }

                onShowRecentDocsChanged: {
                    Plasmoid.configuration.showRecentDocs = showRecentDocs;
                }

                onRecentOrderingChanged: {
                    Plasmoid.configuration.recentOrdering = recentOrdering;
                }

                onRefreshed: kicker.modelRefreshed()

                Component.onCompleted: {
                    (favoritesModel as Kicker.KAStatsFavoritesModel).initForClient("org.kde.plasma.kicker.favorites.instance-" + Plasmoid.id)

                    if (!Plasmoid.configuration.favoritesPortedToKAstats) {
                        if (favoritesModel.count < 1) {
                            (favoritesModel as Kicker.KAStatsFavoritesModel).portOldFavorites(Plasmoid.configuration.favoriteApps);
                        }
                        Plasmoid.configuration.favoritesPortedToKAstats = true;
                    }
                }
            }

            Kicker.RunnerModel {
                id: runnerModelInstance

                appletInterface: kicker

                favoritesModel: kicker.globalFavorites as Kicker.KAStatsFavoritesModel

                runners: {
                    const results = ["krunner_services",
                                     "krunner_systemsettings",
                                     "krunner_sessions",
                                     "krunner_powerdevil",
                                     "calculator",
                                     "unitconverter"];

                    if (Plasmoid.configuration.useExtraRunners) {
                        results.push(...Plasmoid.configuration.extraRunners);
                    }

                    return results;
                }
            }
        }
    }

    Connections {
        target: kicker.systemFavorites

        function onFavoritesChanged() {
            Plasmoid.configuration.favoriteSystemActions = kicker.systemFavorites.favorites;
        }
    }

    Connections {
        target: Plasmoid.configuration

        function onFavoriteSystemActionsChanged() {
            if (kicker.systemFavorites) {
                kicker.systemFavorites.favorites = Plasmoid.configuration.favoriteSystemActions;
            }
        }
    }

    Kicker.DragHelper {
        id: dragHelper

        dragIconSize: Kirigami.Units.iconSizes.medium
    }

    Kicker.ProcessRunner {
        id: processRunner
    }

    Connections {
        target: kicker

        function onExpandedChanged(expanded) {
            if (!expanded) {
                kicker.reset();
            }
        }
    }

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            text: i18nc("@action:inmenu launches kmenuedit", "Edit Applications…")
            icon.name: "kmenuedit"
            visible: Plasmoid.immutability !== PlasmaCore.Types.SystemImmutable
            onTriggered: processRunner.runMenuEditor()
        }
    ]

    Component.onCompleted: {
        if (Plasmoid.hasOwnProperty("activationTogglesExpanded")) {
            Plasmoid.activationTogglesExpanded = !kicker.isDash
        }
    }
}
