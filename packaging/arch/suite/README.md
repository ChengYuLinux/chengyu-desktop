# 澄屿运行库与应用套件

套件包含桌面、运行库和九个澄屿应用包。本版的 `chengyu-runtime 6.8.3-33` 依赖 `chengyu-desktop 1.2.7-1`。运行库使用锁定版本的 Arch 签名包以及[从源码构建的 KDE 回移组件](runtime-overlays.md)。本版更新桌面以修复玻璃弹窗及补全列表的透字叠影和 `chengyu-ink` 系列主题下的 GTK 窗口控制符号图标缺失问题（保持已有文件管理器修复），并基于系统 Poppler 26.12.0 重建文档查看器（含 `libpoppler.so=167-64` 直接 SONAME 依赖），其余应用包沿用上一发行版的产物，保留对应上游包的许可证、资源和系统集成数据。各包沿用二进制、插件和桌面文件的系统路径，供现有应用调用。

pacman 在同一次事务中用等价的包版本替换被套件接管的发行版包。套件仍使用系统提供的 Qt、图形驱动、音频服务和其他通用依赖。后续更新运行库时，需要更新锁定清单、重新生成包并复验桌面会话。完整构建来源记录在 `/usr/share/chengyu/suite/`。

已安装澄屿套件的用户可通过 `[chengyu]` 仓库执行完整系统升级。手动升级时，应在同一笔事务中升级桌面、运行库和已安装的 `chengyu-suite` 元包。

## 首次安装和验证

[下载与安装指南](../../../docs/install.md)包括浏览器下载、首次信任发行密钥、用虚拟机试用和已有套件升级。

在兼容的 x86-64 Arch/CachyOS 虚拟机中解开测试套件。先校验清单签名 `SHA256SUMS.sig` 与来源 `SOURCE-COMMIT.sig`，再确认 12 个核心 `chengyu-*` 包（含 `chengyu-suite`）单独下载或连同第 13 个可选包 `fcitx5-chengyu-xcb` 全下载均唯一、完整匹配 `SHA256SUMS` 并完成各包签名核验（拒绝缺失、篡改或未列入包）。已安装首版至第三版澄屿 Beta 的环境通常已经信任澄屿发行密钥。初次使用的环境应核对公钥指纹 `6AB7 BB65 5F50 8437 C068 AF7E 992F 7F2C BA94 0AD8`，再导入并本地签名。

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

升级时逐项确认 pacman 显示的替换列表。安装完成后，以新的澄屿 Wayland 会话登录，检查文件管理器、终端、系统设置、锁屏和电源服务。新装系统还需要配置登录管理器。

## 升级已有套件

已启用 `[chengyu]` 仓库的用户执行 `sudo pacman -Syu`。手动升级请区分全新安装与保版最小升级：若直接传入全部 `./chengyu-*.pkg.tar.zst`，pacman 会将本机较新或定制包（如 `chengyu-plasma-systemmonitor 6.8.3-4`）降级为套件锁定版；保版最小升级时仅按[安装指南](../../../docs/install.md#升级已有套件保版最小升级)验证并成对传入本轮变更包（`chengyu-desktop 1.2.7-1`、`chengyu-runtime 6.8.3-33`、`chengyu-okular 26.08.3-4`），若已安装 `chengyu-suite` 必须将经过独立签名验证的 `chengyu-suite-1.2.7-1-any.pkg.tar.zst` 加入同一笔事务。

## 重新打包

`packages.lock.json` 固定了 Arch 输入包的名称、版本、校验值，以及各应用对应的 ChengYuLinux 源码提交。准备清单中所有原始 `.pkg.tar.zst` 及同名 `.sig` 文件，可以使用已有的 pacman 缓存或归档中的对应版本。

```bash
mkdir -p inputs
jq -r '.runtime[], .applications[], .runtime_backports.external_inputs[] | [.name,.filename] | @tsv' packaging/arch/suite/packages.lock.json |
while IFS=$'\t' read -r name archive; do
    base="https://archive.archlinux.org/packages/${name:0:1}/$name"
    curl -fL "$base/$archive" -o "inputs/$archive" &&
        curl -fL "$base/$archive.sig" -o "inputs/$archive.sig" || exit 1
done
```

分别在锁定提交上构建每个应用。使用 Qt 6.12.1、KF6 与 Plasma 6.8.3 开发环境，将应用安装至独立的暂存目录。以 `dolphin` 为例。

```bash
apps="$HOME/Projects/ChengYuLinux"
cmake -S "$apps/chengyu-dolphin" -B build/dolphin -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DKDE_INSTALL_USE_QT_SYS_PATHS=ON -DKDE_INSTALL_SYSCONFDIR=/etc \
    -DKDE_INSTALL_LIBEXECDIR=lib -DCMAKE_SKIP_INSTALL_RPATH=ON \
    -DBUILD_TESTING=OFF
cmake --build build/dolphin
DESTDIR="$PWD/stages/dolphin" cmake --install build/dolphin
```

Okular 需要 `kdegraphics-mobipocket` 的开发文件来构建 Mobipocket 插件。没有 `kdoctools` 时，可用 `-DFORCE_NOT_REQUIRED_DEPENDENCIES=KF6DocTools` 省略离线手册。使用优化版 CachyOS glibc 构建时，用 `-DCMAKE_EXE_LINKER_FLAGS=-B<Arch glibc 启动对象目录>/` 指向同版本的通用 x86-64 glibc 启动对象。

按[回移组件构建说明](runtime-overlays.md)准备开发环境，再以普通用户运行打包工具。它会复核 Arch 包签名和哈希、应用源码提交、KDE 源码及补丁哈希、重建的二进制和文件归属，再调用 makepkg。

```bash
python3 packaging/arch/suite/build.py \
    --inputs inputs --stages stages --apps /path/to/ChengYuLinux \
    --output build/standalone-suite/release
```

仅重建受影响的运行库或单个应用时，可追加 `--only runtime --only okular`；打包脚本也会读取 `packages.lock.json` 中的 `extra_depends`（如 Okular 对 `libpoppler.so=167-64` 的直接 SONAME 约束）。生成候选包后，可运行以下命令核对完整 13 包的必需依赖、可选提供者（不强装可选项）、ELF 基线和 RPATH：

```bash
python3 packaging/arch/suite/check-candidate-deps.py \
    --repo-dir build/standalone-suite/release --require-suite
```
