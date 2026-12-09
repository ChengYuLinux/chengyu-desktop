# KDE 运行库回移

`build.py` 从 `packages.lock.json` 读取源码归档、补丁、外部软件包与必需文件。天气、KEmoji、屏幕键盘、GTK 配置模块和私有 XSettings 守护进程在本次打包的独立目录中构建。脚本校验归档和补丁的 SHA-256，检查暂存结果的文件归属、ELF 指令集声明和 RPATH，并记录到 `/usr/share/chengyu/suite/runtime-kde-backports.json`。原版包及外部输入仍使用 Arch 签名和锁定哈希复核。

| 组件 | 纳入运行库的内容 |
| --- | --- |
| KDE Plasma Add-ons | 固定提交的天气 Applet、Open-Meteo ion、PlasmaWeather 库及翻译。保留锁定的 6.8.3 包中的其余组件。 |
| Plasma Keyboard | 固定提交的键盘、KCM、QML、布局及翻译。移除 6.8.3 包中新版未安装的旧布局和模块。 |
| KEmoji | 固定提交的库、CMake 导出和 QML 模块。屏幕键盘在同一轮构建中使用此版本。 |
| KDE GTK Config | 对 KDE 6.8.3 源码应用 XSettings 分离补丁，保留原包的安装文件并增加 `kf6/kded-x11/gtkconfig_xsettings.so`。`kf6/kded/gtkconfig.so` 继续用于普通会话。 |

在干净的 Arch 构建环境中准备锁定的 Qt 6.12.1、KF6 6.32.0、Plasma 开发依赖和 `cmake`、`ninja`、`gettext`、`pkgconf`、`patch`、`curl`、`libarchive`、`gtk3`、`sassc`、`libx11`、`libxfixes`。安装清单中的 `anthy`、`libchewing`、`libhangul`、`libpinyin`、`qt6-graphs` 和 `qt6-multimedia` 及其传递依赖。已验证的后端是由 Arch 打包的 `qt6-multimedia-ffmpeg`。这些依赖由 pacman 管理。外部输入归档及 `.sig` 仍需放入 `--inputs`，供打包工具复核。

源码归档默认下载至 `INPUTS/sources`。离线构建可通过 `--source-cache` 指向按锁文件名预填的目录。发布构建使用固定的系统依赖和工具链，并设置统一的 `SOURCE_DATE_EPOCH`。使用优化版 CachyOS 工具链时，可由 `CHENGYU_GLIBC_CRT_DIR` 指定同版本的通用 x86-64 glibc 启动对象。临时目录、缓存归档、签名和编译产物由发布环境管理。

GTK 的原版 Arch 归档提供已签名的包元数据和文件清单，新增的 XSettings 模块和替换文件由本地源码构建提供。公开锁使用 `kde-gtk-config=6.8.3-1` 的提供版本。第二批 QA 曾把同一补丁打成 `kde-gtk-config 6.8.3-1.1`，再以临时密钥签名后合入运行库。公开源码流程直接构建补丁版本，避免发布依赖于该输入归档。

## XWayland 的 XSettings

X11 GTK 模块通过自身的 `QProcess` 启动 `/usr/lib/chengyu/xsettingsd`，并向这个子进程发送配置重载信号。私有守护进程使用锁定的 xsettingsd 1.0.4 源码。它在拥有 XSettings selection 的同一 X11 连接上设置并读取 XFixes 6 的 `Terminate` 模式。取得 selection 后，守护进程在同一个初始化显示打开并关闭一次普通连接。若首个应用在守护进程完成初始化前就已退出，这次关闭会让 XWayland 按照自己的客户端列表重新检查空闲状态。再次启动时，新模块与新守护进程从同一用户配置恢复 GTK 主题。其他会话仍可使用系统的 `xsettingsd`。

## 配套桌面和输入法

第二批需要同批次的桌面源码，包含 KWin 的 XWayland initfd 启动链、Workspace 的 X11 KDED 加载器及模块、KWin 的无障碍替代实现和会话入口中的 Fcitx 环境设置。构建桌面包时使用 `libplasma 6.8.4-1`。运行库仍沿用 6.8.3 的套件版本，锁定的 `libplasma`、`powerdevil` 和 `xdg-desktop-portal-kde` 单独使用 Arch 的 6.8.4-1 归档。

使用 Fcitx 5 时，[附加包](../components/fcitx5-chengyu-xcb/README.md)由独立的 PKGBUILD 构建并同批发布。附加包只提供澄屿私有的 XCB 模块。Qt 与 CJK 输入法依赖由系统管理。需要中文、日文及韩文字形的最小安装可选装 `noto-fonts-cjk`。
