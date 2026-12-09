# KDE 源码基线

澄屿的合成器、工作区和桌面组件以 KDE 6.8.3 的完整文件树为起点。下面记录初始导入版本，三个组件的后续开发都在本仓库进行。

| 澄屿源码目录 | 原组件与版本 | 导入提交 |
| --- | --- | --- |
| [src/compositor](../src/compositor) | [KWin v6.8.3](https://github.com/KDE/kwin/tree/v6.8.3) | `3e528155d822d41285a509d09751a88fa956267f` |
| [src/workspace](../src/workspace) | [Plasma Workspace v6.8.3](https://github.com/KDE/plasma-workspace/tree/v6.8.3) | `4302f699329ebb155097beaab2d5aabbb21e33b3` |
| [src/desktop](../src/desktop) | [Plasma Desktop v6.8.3](https://github.com/KDE/plasma-desktop/tree/v6.8.3) | `b1ab0f473fa41e6758d3fcc9ebb594993e71e480` |
| [src/settings](../src/settings) | [System Settings v6.8.3](https://github.com/KDE/systemsettings/tree/v6.8.3) 的应用源码 | `d407ead7085f4593db83a5b767c7f2d767e71b3c` |

各组件保留上游版权声明、SPDX 标识和许可证文件。KDE Frameworks、libplasma、Qt、Breeze、Dolphin、Konsole 等目前作为外部依赖使用。

澄屿会话运行自行构建的系统设置应用。分类数据、翻译、运行器和独立设置模块由发行版的运行时软件包提供。

上游安全和兼容修复由项目评估后手动移植，记录来源提交，并在测试会话验证。发行版构建需要固定外部依赖及其版本，避免 Qt 或 Frameworks 的更新与澄屿构建产物不兼容。

## 从 Plasma 6.8.4 回移的修复

| 组件 | 修复及上游提交 |
| --- | --- |
| KWin | [按后端输出处理 DPMS 唤醒](https://invent.kde.org/plasma/kwin/-/commit/d54aba0d696e617b6a460419da0e02a7fba9ac7b) |
| KWin | [图形后端初始化失败时使用软件渲染](https://invent.kde.org/plasma/kwin/-/commit/220c5eb7a5a0aaa7992475c44a4961fa6f1aa9c2) |
| KWin | [关闭 HDR 后恢复硬件亮度](https://invent.kde.org/plasma/kwin/-/commit/37a68d78e1de4b0af6ac8be0fadaf0f6490bfc2b) |
| KWin | [GPU 重置处理](https://invent.kde.org/plasma/kwin/-/commit/b56152aa6c320f082f32b7a66eca90e251b20189)、[渲染器保留 EGL 上下文](https://invent.kde.org/plasma/kwin/-/commit/90cf38f7ef81e3c5c50cfdc61adb2ead3aae2e88)、[处理效果上下文创建失败](https://invent.kde.org/plasma/kwin/-/commit/e863dcc6acc8891cd03fa0f87eb12ae848a7a6d8) |
| Plasma Workspace | [忙碌设备拔出时的通知修复](https://invent.kde.org/plasma/plasma-workspace/-/commit/6200f9d214c4a09a680daae69ec7e4b0cabebc3d)、[媒体弹窗模糊背景尺寸修复](https://invent.kde.org/plasma/plasma-workspace/-/commit/09a9c931114c42e601fd1fbb9cce27e9c4db3ed9) |

## 从 Plasma 6.9 回移的功能

- KWin [屏幕提示位置设置](https://invent.kde.org/plasma/kwin/-/merge_requests/9537)和[真实窗口切换器预览](https://invent.kde.org/plasma/kwin/-/merge_requests/10154)。
- Plasma Workspace [托盘图标排序](https://invent.kde.org/plasma/plasma-workspace/-/merge_requests/6958)和[新桌面小组件的初始尺寸](https://invent.kde.org/plasma/plasma-workspace/-/merge_requests/7342)。
