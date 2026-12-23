set_source_files_properties(ActionMenu.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

plasma_add_applet(org.kde.plasma.kicker
    QML_SOURCES
    config.qml
    ActionMenu.qml
    CompactRepresentation.qml
    ConfigGeneral.qml
    DashboardRepresentation.qml
    HoverBlocker.qml
    ItemAbstractDelegate.qml
    ItemGridDelegate.qml
    ItemGridView.qml
    ItemMultiGridView.qml
    main.qml

    RESOURCES
    main.xml

    GENERATE_APPLET_CLASS
)

ecm_target_qml_sources(org.kde.plasma.kicker SOURCES code/tools.js PATH code)
