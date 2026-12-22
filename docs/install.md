# 安装澄屿桌面

[English](install.en.md) · [下载最新稳定版](https://github.com/ChengYuLinux/chengyu-desktop/releases/latest) · [版本历史](https://github.com/ChengYuLinux/chengyu-desktop/releases)

| 使用场景 | 入口 |
| --- | --- |
| 第一次用澄屿，或在虚拟机里体验 | [首次安装（全新环境）](#首次安装全新环境) |
| 已安装澄屿桌面和运行库套件 | [升级已有套件（保版最小升级）](#升级已有套件保版最小升级) |
| 只准备安装桌面包，运行库由系统提供 | [独立桌面包](../packaging/arch/README.md) |
| 打算开发或查看源码 | [构建与预览](../README.md#验证) |

## 系统要求

发行包适用于兼容的 x86-64 Arch Linux / CachyOS，安装需要管理员权限。发布页和包元数据列出了对应的 Qt、Plasma 依赖。先用以下命令查看机器架构和已安装的版本。Wayland 会话可以从 SDDM 等支持 Wayland 会话的登录管理器进入。

```bash
uname -m
pacman -Q qt6-base qt6-declarative qt6-wayland
```

其他 Linux 发行版、Windows 和 macOS 的用户可以用 x86-64 Arch 虚拟机按照同一份指南试用。源码验收脚本需要预先配置本地虚拟磁盘和构建环境。

## 下载并核对发布包

以下步骤用于下载完整套件。已有澄屿套件的用户可按[升级步骤](#升级已有套件保版最小升级)选择仓库升级或手动升级。

1. 打开稳定版 Release 的 **Assets**。将 12 个核心 `chengyu-*` 包（桌面、运行库、九款应用和 `chengyu-suite` 元包）及其 `.sig` 下载到空目录；若需要第 13 个可选包 `fcitx5-chengyu-xcb` 及其 `.sig` 也一并下载。再下载 `SHA256SUMS`、`SHA256SUMS.sig`、`SOURCE-COMMIT`、`SOURCE-COMMIT.sig` 和 `chengyu-release.asc`。页面的 **Source code** 压缩包用于查看源码。
2. 命令行用户也可以使用 GitHub CLI，把这些文件下载到新目录。若下载较旧版本，在 `release download` 后加上相应标签，例如 `v1.0.1`。

```bash
mkdir -p chengyu-download
cd chengyu-download
gh release download --repo ChengYuLinux/chengyu-desktop \
  --pattern '*.pkg.tar.zst' --pattern '*.pkg.tar.zst.sig' \
  --pattern SHA256SUMS --pattern SHA256SUMS.sig \
  --pattern SOURCE-COMMIT --pattern SOURCE-COMMIT.sig --pattern chengyu-release.asc
```

下载全部 13 包（含 `fcitx5-chengyu-xcb`）时，可在下载目录中运行 `sha256sum -c SHA256SUMS` 校验完整清单；仅单独下载 12 个核心 `chengyu-*` 包时，直接按下方[首次安装](#首次安装全新环境)命令校验清单签名、来源与选中包，无需补下可选项。

```bash
sha256sum -c SHA256SUMS
```

## 首次安装（全新环境）

第一次体验（全新环境或无本机定制包的 Arch/CachyOS 虚拟机）时按本节安装完整套件（12 个 `chengyu-*.pkg.tar.zst` 核心套件包，另可选安装第 13 个包 `fcitx5-chengyu-xcb`）。对于已有 KDE/Plasma 的机器，pacman 可能会询问是否替换桌面和套件所提供的发行版组件。安装前检查事务，确认是你准备迁移的系统，并保留已有桌面配置或可恢复的虚拟机快照。若本机已装有较新的澄屿定制包，请改按[升级已有套件（保版最小升级）](#升级已有套件保版最小升级)执行，勿直接全量传入 `./chengyu-*.pkg.tar.zst` 以免降级定制包。

首次信任澄屿发行密钥时，查看下载的公钥指纹。

```bash
gpg --show-keys --fingerprint ./chengyu-release.asc
```

确认指纹与发布页一致。当前发行密钥指纹为 `6AB7 BB65 5F50 8437 C068 AF7E 992F 7F2C BA94 0AD8`。核对后导入并本地签名。

```bash
sudo pacman-key --add ./chengyu-release.asc &&
  sudo pacman-key --lsign-key 6AB7BB655F508437C068AF7E992F7F2CBA940AD8
```

信任发行密钥后，在下载目录中先核验 `SHA256SUMS.sig` 与 `SOURCE-COMMIT.sig`，再确认选中的 12 个核心包（或全量 13 包）及其 `.sig` 完整、唯一匹配 `SHA256SUMS` 且未被篡改或缺失，最后验签并安装。[独立桌面包说明](../packaging/arch/README.md)列出了使用系统提供的依赖时的安装方法。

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

检查 pacman 显示的版本和替换列表。遇到依赖版本不兼容或签名错误时先停止事务，核对系统版本和下载目录中的文件。装完后保存现有会话的工作，从登录页选择 **Chengyu Desktop** Wayland 会话。已有的澄屿主题和用户配置会继续随你的账号加载。

如果你从只有命令行的 Arch 虚拟机开始，而且还没有配置登录管理器，可以安装 SDDM 并让它随系统启动。下次开机后在登录页选择澄屿会话。

```bash
sudo pacman -S --needed sddm &&
  sudo systemctl enable sddm.service
```

## 升级已有套件（保版最小升级）

已启用 `[chengyu]` 仓库的用户执行完整系统升级。pacman 会在同一笔事务中升级桌面、运行库、已安装的套件元包以及其他可升级的包。

```bash
sudo pacman -Syu
```

> [!IMPORTANT]
> 请区分**全新安装**与**已有环境保版最小升级**：若下载目录中放入了全部 13 个包，直接执行 `sudo pacman -U ./chengyu-*.pkg.tar.zst` 会将本机较新的定制包（例如 `chengyu-plasma-systemmonitor 6.8.3-4`）降级为发行清单里的旧版（如 `6.8.3-3`）。手动升级已安装澄屿的环境时，请仅将本轮更新的包加入事务（3 包；若本机已安装旧版 `chengyu-suite`，则必须一并带上新版元包共 4 包），不要把未变更的旧版应用包传入 `pacman -U`，以保留本机较新或定制包。

手动保版最小升级时，在 `v1.2.7` 发布页下载桌面 `1.2.7-1`、运行库 `6.8.3-33`、文档查看器 `26.08.3-4`、对应的 `.sig`、`SHA256SUMS` 和 `SHA256SUMS.sig`。若本机已安装旧版 `chengyu-suite`，还必须同时下载 `chengyu-suite-1.2.7-1-any.pkg.tar.zst` 及其 `.sig`（共 4 包）；未安装 `chengyu-suite` 时仅需前述 3 包。元包精确依赖对应版本的桌面和运行库，并要求受管应用版本不低于锁定下限（如 `chengyu-plasma-systemmonitor>=6.8.3-3`），因此 3 包或 4 包事务均会保留本机较新的定制包。所有对应包需在同一笔事务中升级。基础 `SHA256SUMS` 的校验范围是发布包及源码记录，仓库元包使用独立签名校验。若系统尚未信任发行密钥，请先按[首次安装](#首次安装全新环境)中的步骤导入密钥。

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

检查 pacman 显示的版本和依赖。升级完成后保存工作，再重新登录 **Chengyu Desktop** Wayland 会话。

## 安装后检查与求助

完整套件的检查命令如下。

```bash
pacman -Q chengyu-desktop chengyu-runtime
pacman -Dk
```

需要帮助时，附上发行版、架构、澄屿和 Qt 版本，以及你选的是首次安装还是升级。根据问题补充 pacman 输出或复现步骤。 [提交问题](https://github.com/ChengYuLinux/chengyu-desktop/issues)
