# 澄屿 Wayland 会话的 Fcitx 5

使用配套版本的 Fcitx 5 时，安装此 PKGBUILD 生成的 `fcitx5-chengyu-xcb`。
包只安装 `/opt/chengyu-desktop/lib/fcitx5/libxcb.so`，并声明相同 Fcitx 源码版本
的依赖。升级 Fcitx 版本时需同步重新构建并验收 addon。

`start-chengyu` 在私有 addon 已安装时设置启动环境。系统自启动、Fcitx 的 D-Bus
激活服务和 KWin 按照虚拟键盘设置启动的 Fcitx 使用同一环境。只有在澄屿 Wayland
会话中，addon 才跳过默认 X11 连接。在已有 XWayland 服务器上，它仍支持按需注册
legacy XIM，并将内部连接标记为可随空闲 XWayland 终止。Fcitx 的用户配置、输入法
引擎和系统提供的 XDG 自启动、D-Bus 服务仍通过各自原有路径加载。

首次有 X11 客户端时，系统 Fcitx 的 `/etc/xdg/Xwayland-session.d/20-fcitx-x11`
从 KWin 获得 initfd 对应的 DISPLAY，并通过 `fcitx5-remote --check -x` 接入
已运行的 Fcitx。若 D-Bus 所有者随后才出现，KWin 使用同一个 initfd 补接。此调用
不主动激活未运行的 Fcitx，也不打开用于拉起 XWayland 的主监听 socket。

正式包运行要求 XWayland 23.1.0 或更新版本，服务器应具备 initfd 及 XFixes 6
连接断开模式。KWin 构建需要 `xcb-xfixes` 的
`xcb_xfixes_set_client_disconnect_mode`，并根据目标版本的 `xwayland.pc`
决定是否传入 10 秒终止延时。

在 SDDM 登录澄屿后，分别通过 XDG 自启动、D-Bus 晚激活和 KWin 虚拟键盘启动方式验证
空闲时无 XWayland 进程、首次 X11 客户端可用、`xprop -root XIM_SERVERS` 包含 Fcitx、
最后一个 X11 客户端退出后可回收并重新连接。在非澄屿会话验证 stock Fcitx 启动和
配置。
