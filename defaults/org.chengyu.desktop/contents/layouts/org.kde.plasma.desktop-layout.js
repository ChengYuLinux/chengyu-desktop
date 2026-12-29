// Shell reconciliation can request either missing panel independently.
const emptyLayout = panels().length === 0;
const seedTopBar = typeof chengyuSeedTopBar === "undefined" ? emptyLayout : chengyuSeedTopBar;
const seedDock = typeof chengyuSeedDock === "undefined" ? emptyLayout : chengyuSeedDock;

if (seedTopBar) {
    const menuBar = new Panel();
    menuBar.location = "top";
    menuBar.height = 32;
    menuBar.lengthMode = "fill";
    menuBar.hiding = "none";
    menuBar.floating = false;
    menuBar.opacity = "translucent";
    const launcher = menuBar.addWidget("org.kde.plasma.kicker");
    launcher.currentConfigGroup = ["General"];
    launcher.writeConfig("icon", "chengyu-launcher");
    menuBar.addWidget("org.kde.plasma.appmenu");
    if (knownWidgetTypes.includes("org.kde.plasma.pager")) {
        menuBar.addWidget("org.kde.plasma.pager");
    }
    menuBar.addWidget("org.kde.plasma.panelspacer");
    menuBar.addWidget("org.kde.plasma.marginsseparator");

    const openWindows = menuBar.addWidget("org.kde.plasma.icontasks");
    openWindows.currentConfigGroup = ["General"];
    openWindows.writeConfig("launchers", []);
    openWindows.writeConfig("groupingStrategy", 1);
    openWindows.writeConfig("showOnlyCurrentDesktop", false);
    openWindows.writeConfig("showOnlyCurrentScreen", false);

    menuBar.addWidget("org.kde.plasma.systemtray");
    menuBar.addWidget("org.kde.plasma.marginsseparator");
    const clock = menuBar.addWidget("org.kde.plasma.digitalclock");
    clock.currentConfigGroup = ["Appearance"];
    clock.writeConfig("showDate", true);
    clock.writeConfig("showSeconds", 0);
    clock.writeConfig("use24hFormat", 2);
    clock.writeConfig("boldText", true);
    clock.writeConfig("fontFamily", "Inter");
    clock.writeConfig("fontStyleName", "SemiBold");
    clock.writeConfig("fontWeight", 600);
    if (knownWidgetTypes.includes("org.kde.plasma.battery")) {
        menuBar.addWidget("org.kde.plasma.battery");
    }
}

if (seedDock) {
    const dock = new Panel();
    dock.location = "bottom";
    dock.height = 66;
    dock.alignment = "center";
    dock.lengthMode = "fit";
    dock.hiding = "autohide";
    dock.floating = true;
    dock.opacity = "translucent";
    const tasks = dock.addWidget("org.kde.plasma.icontasks");
    tasks.currentConfigGroup = ["General"];
    tasks.writeConfig("launchers", [
        "preferred://filemanager",
        "applications:systemsettings.desktop",
        "applications:org.kde.plasma-systemmonitor.desktop",
        "applications:org.kde.konsole.desktop",
        "preferred://browser",
    ]);

    dock.addWidget("org.kde.plasma.marginsseparator");
    dock.addWidget("org.kde.plasma.trash");
    if (knownWidgetTypes.indexOf("org.kde.milou") !== -1) {
        dock.addWidget("org.kde.milou");
    }
    const dockLauncher = dock.addWidget("org.kde.plasma.kicker");
    dockLauncher.currentConfigGroup = ["General"];
    dockLauncher.writeConfig("icon", "chengyu-launcher");
}

if (typeof chengyuSeedDesktop !== "undefined" && chengyuSeedDesktop) {
    const desktop = desktopForScreen(0);
    if (desktop) {
        const wallpaper = "/usr/share/wallpapers/cachyos-wallpapers/CachyOS_GreenSpace.png";
        if (fileExists(wallpaper)) {
            desktop.wallpaperPlugin = "org.kde.image";
            desktop.currentConfigGroup = ["Wallpaper", "org.kde.image", "General"];
            desktop.writeConfig("Image", "file://" + wallpaper);
        }

        const screen = screenGeometry(0);
        const scaleWidth = screen.width / 1707;
        const scaleHeight = Math.max(0, screen.height - 32) / 1035;
        const addWidget = (id, x, y, width, height) => {
            if (!knownWidgetTypes.includes(id)) {
                return null;
            }
            const widget = desktop.addWidget(id, Math.round(x * scaleWidth), Math.round(y * scaleHeight),
                Math.round(width * scaleWidth), Math.round(height * scaleHeight));
            return typeof widget?.writeConfig === "function" ? widget : null;
        };

        const clock = addWidget("org.kde.plasma.analogclock", 1520, 0, 160, 160);
        if (clock) {
            clock.currentConfigGroup = ["General"];
            clock.writeConfig("showSecondHand", true);
        }
        addWidget("org.kde.plasma.systemmonitor.net", 1200, 272, 496, 288);
        const cpu = addWidget("org.kde.plasma.systemmonitor.cpucore", 1200, 569, 496, 464);
        if (cpu) {
            cpu.currentConfigGroup = ["Appearance"];
            cpu.writeConfig("chartFace", "org.kde.ksysguard.linechart");
            cpu.currentConfigGroup = ["org.kde.ksysguard.linechart", "General"];
            cpu.writeConfig("lineChartStacked", true);
        }

        const addLaunchers = (y, applications) => {
            const urls = applications.map(id => applicationPath(id))
                .filter(path => typeof path === "string" && path.startsWith("/") && path.endsWith(".desktop"))
                .map(path => "file://" + path);
            if (!urls.length) {
                return;
            }
            const launchers = addWidget("org.kde.plasma.quicklaunch", 0, y, 1184, 96);
            if (launchers) {
                launchers.currentConfigGroup = ["General"];
                launchers.writeConfig("launcherUrls", urls);
                launchers.writeConfig("enablePopup", true);
                launchers.writeConfig("showLauncherNames", true);
            }
        };
        addLaunchers(832, ["chatgpt.desktop", "antigravity.desktop", "com.anthropic.Claude.desktop", "magpie.desktop",
            "jetbrains-toolbox.desktop", "Rider", "CLion", "WebStorm", "PyCharm", "RustRover", "com.visualstudio.code.desktop"]);
        addLaunchers(928, ["com.tencent.WeChat.desktop", "com.qq.QQ.desktop", "feishu.desktop", "com.tencent.wemeet.desktop",
            "wps-office-prometheus.desktop", "com.google.Chrome.desktop", "com.baidu.NetDisk.desktop", "grok-bot.desktop",
            "epic-games-launcher.desktop", "com.epicgames.UnrealEngineEditor.desktop", "cachyos-pi.desktop"]);
    }
}
