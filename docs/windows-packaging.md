# Windows 打包与启动验收

对应 issue #9。目标是把 Qt 运行库、Windows 平台插件和 SQLite 驱动随程序一起交付，使目标电脑不需要安装 Qt。

## 一键构建

构建电脑需要 Windows x64、Qt 6 MinGW Kit、CMake、Ninja 和 MinGW。

```powershell
pwsh -File tools/build-windows-package.ps1 -QtRoot D:/QT/6.12.0/mingw_64
```

脚本依次执行：

1. 在系统临时目录配置并构建 Release 版本，避免源码中文路径影响 moc。
2. 运行全部 CTest。
3. 复制 `qt_library_management.exe` 为 `qt-library-management.exe`。
4. 调用 `windeployqt` 复制 Qt DLL、MinGW 运行库、`platforms/qwindows.dll` 和 `sqldrivers/qsqlite.dll`。
5. 生成 `start-demo.cmd`、`start-normal.cmd` 和 `VERSION.txt`。
6. 检查必需的运行文件。
7. 在独立临时目录和精简 `PATH` 下执行烟雾测试。
8. 生成 `dist/qt-library-management-windows.zip`。

常用参数：

```powershell
-QtRoot <路径>       指定 Qt Kit
-BuildDir <路径>     指定 ASCII 构建目录
-OutputDir <路径>    指定 dist 内的输出目录
-SkipTests           跳过 CTest，不建议用于发布
-SkipSmokeTest       跳过隔离启动测试，不建议用于发布
-NoZip               只生成目录，不生成压缩包
```

## 运行包

输出目录：`dist/qt-library-management/`

关键文件：

```text
qt-library-management.exe
Qt6Core.dll / Qt6Gui.dll / Qt6Widgets.dll / Qt6Sql.dll / Qt6Network.dll
platforms/qwindows.dll
sqldrivers/qsqlite.dll
start-normal.cmd
start-demo.cmd
VERSION.txt
```

目标电脑解压后直接运行：

- `start-normal.cmd`：正常数据库；空白库首次启动时创建初始管理员。
- `start-demo.cmd`：独立演示库，自动准备虚构账号和借阅场景。
- 项目根目录的 `run-app.cmd`、`run-demo.cmd` 分别调用上述两种模式。

## 本机验收记录

- 日期：2026-12-15
- 构建系统：Windows 11 专业版 10.0.26200 x64
- 应用基线：`main` 的 `c169d1f`
- Qt：6.12.0
- 编译器：MinGW GCC 13.1.0
- CMake：3.30.5
- Ninja：1.12.1
- CTest：4/4 通过
- 压缩包：`dist/qt-library-management-windows.zip`

已完成的隔离验证：

- 把运行目录复制到含随机名称的临时目录。
- 启动进程的 `PATH` 只保留 `Windows/System32` 和 `Windows`。
- 清除 `QT_PLUGIN_PATH`、`QT_QPA_PLATFORM_PLUGIN_PATH`。
- 演示模式成功打开“登录 - 图书管理系统”，并创建 28,672 字节的 SQLite 演示库。
- 正常模式成功显示“创建初始管理员”，自动填写用户名、密码、确认密码后进入登录页，并创建 28,672 字节的 SQLite 正常库。
- 必需 DLL、`qwindows.dll` 与 `qsqlite.dll` 均从运行包自身加载。

复验命令：

```powershell
pwsh -File tools/test-windows-package.ps1
```

## 第二台电脑人工验收

以下项目需要把 ZIP 复制到另一台干净的 Windows 10/11 x64 电脑后勾选：

- [ ] 解压后无需安装 Qt 即可启动。
- [ ] `start-normal.cmd` 首次启动可创建管理员并登录。
- [ ] `start-demo.cmd` 可用 `demo-admin / Admin123` 和两个读者账号登录。
- [ ] 退出后可以切换身份，管理员与读者进入不同页面。
- [ ] 停用有未还图书的读者会被拒绝，归还后可以停用。
- [ ] 完成一次查书、借书、归还和重启检查，库存与记录保持一致。
- [ ] 记录第二台电脑的 Windows 版本、运行步骤和依赖问题。

本机隔离测试不能替代第二台实体电脑验收，因此这一组保持待人工完成。
