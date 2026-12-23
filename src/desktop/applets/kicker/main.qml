/*
    SPDX-FileCopyrightText: 2014-2015 Eike Hein <hein@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
pragma ComponentBehavior: Bound

import QtQuick

import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.kde.plasma.private.kicker as Kicker

PlasmoidItem {
    id: kicker

    signal reset
    signal modelRefreshed

    // The panel button opens its own DashboardWindow.
    switchWidth: 0
    switchHeight: 0
    preferredRepresentation: fullRepresentation
    compactRepresentation: null
    fullRepresentation: compactRepresentationComponent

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
        active: kicker.dashboardRequested

        sourceComponent: Item {
            readonly property alias rootModel: rootModelInstance
            readonly property alias runnerModel: runnerModelInstance

            Kicker.RootModel {
                id: rootModelInstance

                autoPopulate: false

                appNameFormat: 0 // appNameFormat = 0 -> AppName Only
                flat: true
                sorted: Plasmoid.configuration.alphaSort
                showSeparators: false
                showRootSeparator: false
                highlightNewlyInstalledApps: Plasmoid.configuration.highlightNewlyInstalledApps
                // TODO: appletInterface property now can be ported to "applet" and have the real Applet* assigned directly
                appletInterface: kicker

                showAllApps: true
                showAllAppsCategorized: true
                showTopLevelItems: false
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
            Plasmoid.activationTogglesExpanded = false
        }
    }
}
