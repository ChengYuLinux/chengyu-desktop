# Chengyu Dark Glass with Union 6.8.3

This preview uses the installed KDE Union 6.8.3 engine and the existing Chengyu
Dark Glass preset. Each launch creates separate HOME and XDG directories and a
private session bus. It connects to the selected Wayland display. Closing the
app ends the preview. The launcher installs no theme into the login session and
writes no desktop defaults.

## Run it in the Chengyu guest

Use the same x86-64 Arch/CachyOS package set as batch 2, with
`chengyu-runtime` providing Union 6.8.3 and its Breeze CSS base. The guest
also needs the Chengyu System Settings dependencies, Chengyu Dolphin,
Chengyu Konsole and Python 3. The supplied archive contains the private
Settings executable and the style auditor. Extract it to a directory you own
while logged in to the guest's normal Chengyu Wayland session.

```sh
mkdir -p "$HOME/chengyu-union-preview"
tar -xzf chengyu-union-preview.tar.gz -C "$HOME/chengyu-union-preview"
cd "$HOME/chengyu-union-preview"
./experiments/union/launch settings
./experiments/union/launch settings -- kcm_kwinoptions
./experiments/union/launch dolphin
./experiments/union/launch konsole
```

Run applications separately as desired. Add `--baseline` for a parallel
comparison using Chengyu's ordinary styles inside the same isolation. Add
`--capture /absolute/path.png` to save the client-area rendering and exit.
The launcher expects the ordinary Chengyu installation at
`/opt/chengyu-desktop`; if it was installed elsewhere, pass `--prefix`.

To rebuild the auditor and copy the opt-in Settings binary from an already
configured build, run from the source checkout:

```sh
./experiments/union/launch prepare \
    --settings-build build/kde-integration/batch2/desktop-recipe/src/build-settings
```

Use `--settings-binary /path/to/chengyu-systemsettings` to supply a different
private build of the guarded Chengyu source. Building the auditor needs CMake,
a C++ compiler, Qt 6.11 or newer development files and Union 6.8.3 development
files. The supplied guest archive includes the source for the auditor and
the CSS generator.

## Theme and application selection

- The style package ID is `chengyu-dark-glass-preview`. The launcher's
  temporary `$XDG_DATA_HOME/union/styles/chengyu-dark-glass-preview` starts
  from the installed `/usr/share/union/styles/breeze` package.
  Its `contents/css/style.css` imports `chengyu-dark-glass.css` last.
- The generated CSS uses the live checkout's
  `defaults/appearance/glass.ini` for dark tint, alpha, foreground and edges.
  The palette comes from `defaults/org.chengyu.desktop/contents/colors`
  via Chengyu's existing theme generator. The temporary `kdeglobals`
  selects `ColorScheme=ChengyuDark` and `[KDE] unionStyle=chengyu-dark-glass-preview`.
  The temporary `plasmarc` selects `[Theme] name=chengyu-dark-glass`.
- **System Settings QtQuick** uses an application-only
  `CHENGYU_EXPERIMENT_USE_UNION=1` selector in `src/settings/main.cpp`.
  It selects `org.kde.union` for Qt Quick Controls and retains Chengyu's
  QWidget wrapper and explicitly authored QML glass surfaces. With the
  selector absent it still uses `Chengyu` for Qt Quick Controls.
- **Dolphin and Konsole QtWidgets** run their packaged binaries directly,
  preferring Chengyu's private suite binary when present. The stock Chengyu
  wrappers pass `-style ChengyuDolphin` and `-style ChengyuTerminal`. Both
  forks also call a style setter when `CHENGYU_SESSION=1`. The preview
  therefore runs only these processes without that flag and passes
  `QT_STYLE_OVERRIDE=Union` and `-style Union`. Konsole keeps its menu
  proxy style and receives `-p ColorScheme=chengyu-dark-glass`.
- The in-process auditor checks the actual widget style beneath proxies or the
  loaded Union Qt Quick plugin and ready QQuickWidget. It also checks the
  resolved theme ID and load status. An ordinary style in Union mode exits
  with status 78. Compare the `Union preview PASS` and `FAILED` lines.

## What the Wayland comparison showed

| App | Result | Remaining difference |
| --- | --- | --- |
| System Settings | Quick Settings and the Window Behavior KCM loaded Union controls. The Chengyu navigation frame and dark glass palette remained. | Quick Settings theme cards render at a different size and alignment. The glass frame and navigation surface are Chengyu QML, independent of the Union CSS. |
| Dolphin | Location field, toolbar and Places delegates run with Union QStyle and the Chengyu selection palette. | The Places sidebar loses the rounded, inset Chengyu glass frame. The file view uses its own item rendering and its background becomes opaque. |
| Konsole | Union styles the widgets beneath the menu proxy. Terminal text and canvas retain the Chengyu color scheme. | The toolbar differs from the Chengyu glass baseline. The terminal canvas and its translucency are owned by Konsole and its color scheme. |

The prototype concerns application controls. Window decorations, compositor
blur and native or self-drawn surfaces keep their respective implementations.
Client-area captures were made with real Wayland windows on an isolated virtual
KWin output. They do not measure blur behind a live window on the guest desktop.
