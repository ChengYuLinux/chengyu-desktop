# Install Chengyu Desktop

[简体中文](install.md) · [Download the latest stable release](https://github.com/ChengYuLinux/chengyu-desktop/releases/latest) · [Release history](https://github.com/ChengYuLinux/chengyu-desktop/releases)

| If you want to… | Start here |
| --- | --- |
| Install Chengyu or try it in a VM | [First install (clean system)](#first-install-clean-system) |
| Upgrade an existing Chengyu desktop and runtime suite | [Upgrade an existing suite (minimal preserve-versions)](#upgrade-an-existing-suite-minimal-preserve-versions) |
| Install only the desktop package with system-provided dependencies | [Standalone desktop packaging notes (Chinese)](../packaging/arch/README.md) |
| Work on the source | [Build and preview instructions (Chinese)](../README.md#验证) |

## Requirements

Release packages target compatible x86-64 Arch Linux and CachyOS systems. Installation requires administrator access. Check the release notes and package metadata for the required Qt and Plasma versions. You can check your architecture and installed Qt packages with:

```bash
uname -m
pacman -Q qt6-base qt6-declarative qt6-wayland
```

Select the Chengyu Desktop Wayland session from a display manager that supports it, such as SDDM. Users on macOS, Windows, or another Linux distribution can try the packages in a compatible x86-64 Arch guest. The repository's source test launcher expects a locally configured VM disk and build environment.

## Download and verify the release

These steps download the suite. For an existing Chengyu suite, follow the [upgrade instructions](#upgrade-an-existing-suite-minimal-preserve-versions) to choose a repository or manual upgrade.

In the release's **Assets** section, download the 12 core `chengyu-*` packages (desktop, runtime, 9 apps, and the `chengyu-suite` metapackage) with their corresponding `.sig` files, plus the optional 13th package `fcitx5-chengyu-xcb` and its `.sig` if needed. Also download `SHA256SUMS`, `SHA256SUMS.sig`, `SOURCE-COMMIT`, `SOURCE-COMMIT.sig`, and `chengyu-release.asc` into the same empty directory. The **Source code** archives are for browsing or building the source.

If you have GitHub CLI, you can download the same assets this way. To select an older release, pass its tag after `release download`.

```bash
mkdir -p chengyu-download
cd chengyu-download
gh release download --repo ChengYuLinux/chengyu-desktop \
  --pattern '*.pkg.tar.zst' --pattern '*.pkg.tar.zst.sig' \
  --pattern SHA256SUMS --pattern SHA256SUMS.sig \
  --pattern SOURCE-COMMIT --pattern SOURCE-COMMIT.sig --pattern chengyu-release.asc
sha256sum -c SHA256SUMS
```

If you downloaded all 13 packages (including `fcitx5-chengyu-xcb`), run `sha256sum -c SHA256SUMS` in the download directory so every package and signature reports `OK`. If you downloaded only the 12 core `chengyu-*` packages, use the manifest-and-signature verification command in [First install](#first-install-clean-system) directly so the omitted optional package does not cause a false failure while every selected package and signature is strictly checked.

## First install (clean system)

You can start in a clean Arch or CachyOS VM with the 12 core `chengyu-*.pkg.tar.zst` packages (plus the optional 13th package `fcitx5-chengyu-xcb`). On a system with KDE/Plasma installed, pacman may ask to replace distribution components that the Chengyu suite provides. Read the transaction before confirming. Keep your existing desktop configuration or a usable VM snapshot if you want to return to it. If the machine already has newer custom Chengyu packages installed locally, use [Upgrade an existing suite (minimal preserve-versions)](#upgrade-an-existing-suite-minimal-preserve-versions) instead of passing `./chengyu-*.pkg.tar.zst`, which would downgrade newer custom packages.

Display the fingerprint of the downloaded release key.

```bash
gpg --show-keys --fingerprint ./chengyu-release.asc
```

Compare it with the release page. The current fingerprint is `6AB7 BB65 5F50 8437 C068 AF7E 992F 7F2C BA94 0AD8`. Once it matches, add and locally sign the key.

```bash
sudo pacman-key --add ./chengyu-release.asc &&
  sudo pacman-key --lsign-key 6AB7BB655F508437C068AF7E992F7F2CBA940AD8
```

After trusting the release key, verify `SHA256SUMS.sig` and `SOURCE-COMMIT.sig` first, confirm the selected 12 core packages (or all 13 packages when `fcitx5-chengyu-xcb` is present) and their `.sig` files match `SHA256SUMS` uniquely without missing, tampered, or unlisted files, and then verify each package signature and install in one transaction. See the [standalone packaging notes](../packaging/arch/README.md) if you are using system-provided dependencies.

```bash
(
  shopt -s nullglob
  sudo pacman-key --verify SHA256SUMS.sig SHA256SUMS || exit 1
  sudo pacman-key --verify SOURCE-COMMIT.sig SOURCE-COMMIT || exit 1
  core=(./chengyu-*.pkg.tar.zst)
  optional=(./fcitx5-chengyu-xcb-*.pkg.tar.zst)
  [[ ${#core[@]} -eq 12 && ${#optional[@]} -le 1 ]] || exit 1
  packages=("${core[@]}" "${optional[@]}")
  manifest_names=$(awk '{print $2}' SHA256SUMS) || exit 1
  for package in "${packages[@]}"; do
    base=${package#./}
    for obj in "$base" "$base.sig"; do
      [[ -f ./$obj ]] || exit 1
      [[ $(grep -Fxc -- "$obj" <<<"$manifest_names") -eq 1 ]] || exit 1
      awk -v f="$obj" '$2 == f' SHA256SUMS | sha256sum -c - || exit 1
    done
  done
  if [[ ${#optional[@]} -eq 0 ]]; then
    grep -vE '^[0-9a-f]{64}[[:space:]]+\*?fcitx5-chengyu-xcb-.*\.pkg\.tar\.zst(\.sig)?$' SHA256SUMS | sha256sum -c - || exit 1
  else
    sha256sum -c SHA256SUMS || exit 1
  fi
  for package in "${packages[@]}"; do
    sudo pacman-key --verify "$package.sig" "$package" || exit 1
  done
  sudo pacman -U "${packages[@]}"
)
```

Review the versions and replacements displayed by pacman. If you see an incompatible dependency or a signature error, stop and check your distribution version and downloaded files. Save your work after installing, then select **Chengyu Desktop** at the login screen. Existing user settings stay with your account.

If you started with a command-line-only Arch VM and have no display manager configured, install and enable SDDM. On the next boot, select Chengyu Desktop at the login screen.

```bash
sudo pacman -S --needed sddm &&
  sudo systemctl enable sddm.service
```

## Upgrade an existing suite (minimal preserve-versions)

If you have enabled the `[chengyu]` repository, run a full system upgrade. Pacman upgrades the desktop, runtime, installed suite metapackage, and other available package updates in one transaction.

```bash
sudo pacman -Syu
```

> [!IMPORTANT]
> Distinguish **clean first install** from **minimal preserve-versions upgrade**: passing all 13 `./chengyu-*.pkg.tar.zst` archives to `sudo pacman -U` will downgrade newer locally built packages (for example, `chengyu-plasma-systemmonitor 6.8.3-4` down to `6.8.3-3`). On an existing host, include only the updated packages in the transaction (3 packages, or 4 packages when `chengyu-suite` is already installed) so newer custom packages are preserved untouched.

For a manual minimal upgrade, download desktop `1.2.7-1`, runtime `6.8.3-33`, Okular `26.08.3-4`, their `.sig` files, `SHA256SUMS`, and `SHA256SUMS.sig` from the `v1.2.7` release. If an older `chengyu-suite` is installed on the host, you must also download `chengyu-suite-1.2.7-1-any.pkg.tar.zst` and its `.sig` file (4 packages total); otherwise install the 3 updated packages above. Because `chengyu-suite` pins exact desktop and runtime versions while allowing newer builds of suite applications (`>=`), both the 3-package and 4-package transactions preserve newer custom packages such as `chengyu-plasma-systemmonitor 6.8.3-4`. Upgrade all selected packages in one transaction. The base `SHA256SUMS` covers the release packages and source records. Verify the metapackage with its detached signature. If your system needs to trust the release key, follow the key import steps under [First install (clean system)](#first-install-clean-system).

```bash
(
  packages=(
    ./chengyu-desktop-1.2.7-1-x86_64.pkg.tar.zst
    ./chengyu-runtime-6.8.3-33-x86_64.pkg.tar.zst
    ./chengyu-okular-26.08.3-4-x86_64.pkg.tar.zst
  )
  if pacman -Q chengyu-suite >/dev/null 2>&1; then
    packages+=(./chengyu-suite-1.2.7-1-any.pkg.tar.zst)
  fi
  sudo pacman-key --verify SHA256SUMS.sig SHA256SUMS || exit 1
  sha256sum -c --ignore-missing SHA256SUMS || exit 1
  for package in "${packages[@]}"; do
    sudo pacman-key --verify "$package.sig" "$package" || exit 1
  done
  sudo pacman -U "${packages[@]}"
)
```

Review the package versions and dependencies shown by pacman. Save your work after the upgrade, then log in to the **Chengyu Desktop** Wayland session again.

## Check the installation and get help

To check the complete suite, run:

```bash
pacman -Q chengyu-desktop chengyu-runtime
pacman -Dk
```

When asking for help, include your distribution, architecture, Chengyu and Qt versions, and whether this was a first install or an upgrade. Include the pacman output or reproduction steps where relevant. [Report an issue](https://github.com/ChengYuLinux/chengyu-desktop/issues)
