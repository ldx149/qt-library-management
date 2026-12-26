# Windows 打包与启动验收

对应 issue #9。目标是把 Qt 运行库、Windows 平台插件和 SQLite 驱动随程序一起交付，使目标电脑不需要安装 Qt。

## 一键构建

构建电脑需要 Windows x64、Qt 6 MinGW Kit、CMake、Ninja 和 MinGW。脚本为纯 ASCII，可直接在 Windows 自带的 PowerShell 5.1 中运行，也支持 PowerShell 7。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\build-windows-package.ps1
```

脚本会从常见安装路径自动寻找 Qt、MinGW、CMake 和 Ninja；Qt 不在默认路径时传入 `-QtRoot <路径>`。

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

已验证的工具范围：

- Qt 6.12.0 + MinGW 64-bit GCC 13.1.0（四号最终打包基线）
- Qt 6.9.3 + MinGW 64-bit GCC 13.1.0（第二轮检查记录中的兼容复测）
- CMake 3.30.5、Ninja 1.12.1
- Windows PowerShell 5.1.26100.9818 与 PowerShell 7

Qt 6.9.3 或 6.12.0 放在自定义目录时，通过 `-QtRoot` 指定该 Kit 的 `mingw_64` 目录即可。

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

## 返工分支本机验收记录（作者阶段）

- 初次验收：2026-12-15
- 返工复测：Windows PowerShell 5.1 默认参数完整流程
- 构建系统：Windows 11 专业版 10.0.26200 x64
- 应用基线：`main` 的 `884e621`
- 打包分支提交：`769d3cc`
- Qt：6.12.0
- 编译器：MinGW GCC 13.1.0
- CMake：3.30.5
- Ninja：1.12.1
- CTest：4/4 通过
- 压缩包：`dist/qt-library-management-windows.zip`
- 压缩包大小：30,029,477 字节
- ZIP SHA256：`A602092DD09CC5ED39D10CB15CCDF1C903FE30245C0B7A6CC43BB9F9D3D1DE14`

已完成的隔离验证：

- 把运行目录复制到含随机名称的临时目录。
- 启动进程的 `PATH` 只保留 `Windows/System32` 和 `Windows`。
- 清除 `QT_PLUGIN_PATH`、`QT_QPA_PLATFORM_PLUGIN_PATH`。
- 演示模式成功打开“登录 - 图书管理系统”，并创建 28,672 字节的 SQLite 演示库。
- 正常模式成功显示“创建初始管理员”，自动填写用户名、密码、确认密码后进入登录页，并创建 28,672 字节的 SQLite 正常库。
- 必需 DLL、`qwindows.dll` 与 `qsqlite.dll` 均从运行包自身加载。
- 两个脚本均无 UTF-8 BOM 和非 ASCII 字节，Windows PowerShell 5.1 语法解析 0 错误。
- 使用原始默认命令在 Windows PowerShell 5.1 下完成配置、构建、CTest、`windeployqt`、烟雾测试和 ZIP 生成。

复验命令：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\test-windows-package.ps1
```

## 2026-12-21 历史 main 回归验收（93860a8）

- 日期：2026-12-21
- 执行人 / 验证者：DeepSeek Harness（AI 助手按用户“收口”要求运行并核对日志与产物）
- 应用基线：最终 `main` 的 `93860a86ff2e1d1811b3afb68460d6f39465ad9f`
- 构建系统：Windows 11 Home China x64，10.0.26300；Qt 6.9.3 `mingw_64`（`C:\Qt\6.9.3\mingw_64`）；MinGW GCC 13.1.0；CMake 4.3.1-msvc1；Ninja 1.13.2；Windows PowerShell 5.1
- 构建与测试：Release 配置成功，81 个构建目标完成；CTest 7/7 全部通过（各组结果见 [最终测试记录](final-test-record.md)）
- 打包：`windeployqt` 部署完成，隔离烟雾测试和 ZIP 生成成功；仅出现非致命的 `dxcompiler.dll` / `dxil.dll` 未找到提示
- 交付压缩包：`dist/qt-library-management-windows.zip`
- 压缩包大小：28,639,829 字节
- ZIP SHA256：`048505BBC72918E463D60C3420C8B9028B2EA5EF874219956466166719FD22AA`
- 隔离烟雾测试结果：`Result: Passed`；演示窗口标题“登录 - 图书管理系统”，演示库 36,864 字节；正常模式显示“创建初始管理员”，完成初始管理员创建、登录，并创建正常库 28,672 字节；打包内 `VERSION.txt` 记录最终提交 `93860a8`、Qt 6.9.3、Release、Windows x64
- 最终界面验收：直接运行提交资料中的解压版，由读者甲、读者乙完成检索、失败提示、借出、归还、两页同步和隔离检查，逐项结果见 [2 号模块测试记录](test-report-2.md) 第 9 节

上述回归仍是在当前本机完成的构建、精简 `PATH` 的隔离启动和真实窗口操作；不能替代下面第二台实体电脑的人工验收。

## 最新 main 回归验收（2026-12-26，bcbad2d）

- 日期：2026-12-26。
- 执行人 / 验证者：DeepSeek Harness（AI 助手按用户“更新提交资料和 Windows 安装包”的要求运行并核对日志、哈希和界面）。
- 应用测试对象：最新 `main` 的 `bcbad2de2675b1c54b23f1345b004e0b68ce05eb`，包含三号分支的到期、超期、统计、迁移与管理员借还办理。
- 环境：Windows 11 Home China x64，10.0.26300；Qt 6.9.3 `mingw_64`；MinGW GCC 13.1.0；CMake 4.3.1-msvc1 + Ninja 1.13.2；Windows PowerShell 5.1。
- 构建与测试：Release 重新配置并构建成功，CTest **9/9 全部通过**，83 条 Qt Test 记录（含钩子）通过，`Total Test time (real) = 4.31 sec`。逐组结果见 [最终测试记录](final-test-record.md)。
- 打包：`windeployqt` 部署完成，独立临时目录精简 `PATH` 烟雾测试与 ZIP 生成成功。仅见非致命的 `dxcompiler.dll` / `dxil.dll` 未找到提示，不阻止启动。
- 交付压缩包：`dist/qt-library-management-windows.zip`，**28,682,034 字节**，SHA256 `3FA1F3E4604100D00E6C2B7C4149B115389361B569168830B44AE827CA8CBBCA`。
- 解压目录 32 个文件、68,144,764 字节；`qt-library-management.exe` 3,639,373 字节，SHA256 `59B90A724C2FD58FD8F075DC6F6271989D9886DECFD8978381A33C9468C7181C`。`VERSION.txt` 记录 `Git commit: bcbad2d`、`Qt version: 6.9.3`、Release、Windows x64。
- 隔离烟雾测试：`Result: Passed`；演示模式打开“登录 - 图书管理系统”，创建 49,152 字节演示库；正常模式显示“创建初始管理员”，自动完成初始管理员创建、登录并创建 40,960 字节正常库。
- 最新包真实界面验收：把新 ZIP 解压到独立目录，以 `--demo` 和全新验收库启动，由 `demo-admin` 在“借还办理”为演示读者甲代借 `CLASSIC-026`：界面可借 15→14，新增未还记录 4，状态提示“已办理借出”；随后在确认框确认归还：可借 14→15，记录 4 从未还列表移除，状态提示“已办理归还”。SQLite 核对 `due_at` 恰为借出后 30 天，借出/归还分别写入 `operator_id=borrowed_by=1`、`return_operator_id=returned_by=1`，库存与记录一致。逐项值、时间和三张新包整窗截图见 [最终测试记录第 4 节](final-test-record.md)。这次真实界面验收只覆盖新增管理员链路；读者端历史验收仍属于旧 `93860a8` 包。

## 第二台电脑人工验收

以下项目需要把 ZIP 复制到另一台干净的 Windows 10/11 x64 电脑后勾选：

- [ ] 解压后无需安装 Qt 即可启动。
- [ ] `start-normal.cmd` 首次启动可创建管理员并登录。
- [ ] `start-demo.cmd` 可用 `demo-admin / Admin123` 和两个读者账号登录。
- [ ] 退出后可以切换身份，管理员与读者进入不同页面。
- [ ] 停用有未还图书的读者会被拒绝，归还后可以停用。
- [ ] 完成一次查书、借书、归还和重启检查，库存与记录保持一致。
- [ ] 记录第二台电脑的 Windows 版本、运行步骤和依赖问题。

本机隔离测试和本机真实界面验收不能替代第二台实体电脑验收，因此这一组保持待人工完成；issue #9 应在拿到第二台电脑的实际验收记录后再关闭。

前面“返工分支本机验收记录”中的 30,029,477 字节 ZIP（SHA256 `A602...`）是作者阶段四号返工分支的复测包；“2026-12-21 历史 main 回归验收”的 28,639,829 字节 ZIP 是 `93860a8` 收口时的历史包，两者均只作历史记录。最新提交资料应使用本节“最新 main 回归验收（2026-12-26，bcbad2d）”的 28,682,034 字节 ZIP 和第二台电脑清单；第二台电脑尚未验收，7 项均保持未勾选。
