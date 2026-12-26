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
- `start-demo.cmd`：独立演示库，自动准备演示账号和借阅场景；已完成演示库也会保留后来产生的业务与密码修改。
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

## 最新 main 回归验收（2026-12-26，精简重复导航，17fc93c）

- 日期：2026-12-26。
- 执行人 / 验证者：DeepSeek Harness（AI 助手按用户“把这些多余的按钮删除”的要求移除管理员/读者的顶部与底部重复快捷入口，并重新构建、测试、打包和核对真实桌面界面）。
- 应用测试对象：`main` 的 `17fc93c3b8d84604e0f7b7c63ee2952b4c147fa3`，包含此前全部账号、馆藏、借还、统计与迁移功能；本轮只修改 `src/app/main_window.cpp`、`src/main.cpp` 和 `tests/integration/tst_library_integration.cpp`（3 文件，+6 / -103 行）。
- 界面结果：管理员仅保留主标签“读者管理 / 图书管理 / 借还办理 / 借阅记录”，读者仅保留“图书查询 / 我的借阅”，右上角仍保留身份信息和独立“退出”；顶部横排快捷按钮与底部图标栏均已删除。管理员与读者集成测试均新增旧控件不存在的断言，保留原有角色分流、标签切换及业务联调测试。
- 环境：Windows 11 Home China x64，10.0.26300；Qt 6.9.3 `mingw_64`；MinGW GCC 13.1.0；CMake 4.3.1-msvc1 + Ninja 1.13.2；Windows PowerShell 5.1。
- 构建与测试：全新 Release 构建目录配置、104 个目标构建成功；独立 `ctest -V` 为 **10/10 组通过**，93 条 Qt Test 记录通过，`Total Test time (real) = 5.63 sec`。打包脚本内全量测试同为 10/10、0 失败，`Total Test time (real) = 4.06 sec`。逐组记录数、改动与验收见 [最新测试与界面清理验收记录](final-test-record.md)。
- 打包：`windeployqt` 部署完成，独立临时目录精简 `PATH` 的隔离烟雾测试和 ZIP 生成成功。演示模式启动“登录 - 图书管理系统”，演示库 53,248 字节；正常模式显示“创建初始管理员”，自动创建并登录初始管理员，正常库 45,056 字节（`InitialAdminFlow: Passed`）；仅有非致命可选图形组件提示。
- 最新交付压缩包：`dist/qt-library-management-windows.zip`，**28,711,809 字节**，SHA256 `895CE9C0EE1EF58C0236E08D9F4D8A06E540ADAE43455A61350659F5221C16CF`。
- 解压目录 32 个文件、68,245,477 字节；`qt-library-management.exe` 3,740,086 字节，SHA256 `E3D9549733512214A654B87F8949B64DFB6F3D284F304B244B593C9C10FDD096`。`VERSION.txt` 记录 `Git commit: 17fc93c`、Qt 6.9.3、Release、Windows x64。
- 最终包真实桌面验收：把最终 ZIP 解压到独立目录，以 `--demo` 和全新验收库启动。管理员张永昌 `25334162 / 25334162` 登录后右上为张永昌 / 管理员 / 退出，界面无顶部快捷按钮、无底部图标栏，主标签只有读者管理、图书管理、借还办理、借阅记录，默认页仍列出洪祥与梁健飞两位读者。关闭后以读者洪祥 `25334044 / 25334044` 登录，右上为洪祥 / 读者 / 退出，界面无顶部快捷按钮、无底部图标栏，主标签只有图书查询、我的借阅。两张真实整窗截图与证据索引见 [最新测试与界面清理验收记录](final-test-record.md#4-最终-zip-真实桌面验收两种角色的清理后界面)。
- 账号与演示数据：管理员张永昌 `25334162`、廖达雄 `24322075`；读者洪祥 `25334044`、梁健飞 `25334063`，密码均为各自学号。账号、密码、演示数据和借还规则本轮未改动，全量自动化回归通过；真实界面抽查管理员与读者各一名，未把自动化说成逐一人工重测。
- 结论：最新交付以本节 ZIP、哈希和 `17fc93c` 为准；第二台实体电脑人工验收仍未完成，下面 7 项保持未勾选。

## 2026-12-26 历史回归验收（8c6ca49，学号演示账号）

- 日期：2026-12-26。
- 执行人 / 验证者：DeepSeek Harness（AI 助手按用户要求把四名组员的学号同时作为演示账号和密码，按姓名区分管理员/读者，并核对日志、哈希、数据库和真实桌面界面）。
- 应用测试对象：`main` 的 `8c6ca49fb802f91aea049813d5146cca8d837ca0`，包含此前的读者注册/验证码/资料扩展、管理员借还办理与到期统计，以及本轮四个学号演示账号、旧演示库原子迁移和回归测试。
- 环境：Windows 11 Home China x64，10.0.26300；Qt 6.9.3 `mingw_64`；MinGW GCC 13.1.0；CMake 4.3.1-msvc1 + Ninja 1.13.2；Windows PowerShell 5.1。
- 构建与测试：在全新 Release 构建目录重新配置、构建并运行全量测试，CTest **10/10 全部通过**，93 条 Qt Test 记录（含生命周期钩子）通过，`Total Test time (real) = 4.71 sec`。`demo_catalog` 7 条记录含新账号种子、旧演示库升级保留历史并修正归属、冲突整事务回滚、重复启动不改写密码；逐组结果见 [最终测试记录](final-test-record.md)。
- 打包：`windeployqt` 部署完成，独立临时目录精简 `PATH` 烟雾测试和 ZIP 生成成功，只有非致命的可选图形组件提示。
- 最终交付压缩包：`dist/qt-library-management-windows.zip`，**28,715,392 字节**，SHA256 `376381EB5811C4B146596BF6A7D4A3C2726DF66D56FABE56FD417D421F8630B1`。
- 解压目录 32 个文件、68,257,196 字节；`qt-library-management.exe` 3,751,805 字节，SHA256 `7F0E49F7DFF579A8381F1B23A68FA8133FD70990D7E60B7BB8D9C6E645AD124A`。`VERSION.txt` 记录 `Git commit: 8c6ca49`、Qt 6.9.3、Release、Windows x64。
- 隔离烟雾测试：`Result: Passed`；演示模式打开“登录 - 图书管理系统”，创建 53,248 字节演示库；正常模式显示“创建初始管理员”，自动完成初始管理员创建、登录并创建 45,056 字节正常库（`InitialAdminFlow: Passed`）。
- 最终包真实桌面验收：把最终 ZIP 解压到独立目录，以 `--demo` 和全新验收库启动，不引用仓库构建产物或独立安装的 Qt。**管理员 `25334162 / 25334162` 登录后右上角为张永昌 / 管理员，馆员工作台“读者管理”仅显示两位读者 `25334044` 洪祥与 `25334063` 梁健飞（普通读者、正常、资料未填写）；`24322075 / 24322075` 重新启动最终包登录后右上角为廖达雄 / 管理员，同一读者列表正确。读者 `25334044 / 25334044` 和 `25334063 / 25334063` 分别登录后右上角为洪祥 / 读者、梁健飞 / 读者，均进入读者服务而不是馆员工作台。** 四次真实界面认证使用同一最终解压包和干净验收库。
- SQLite 交叉核对：最终验收库四行 `users` 的学号、姓名、角色、启用状态与上述一致，四份密码都是 PBKDF2-SHA256 带盐哈希，不是明文。馆藏仍为 68 种，迁移后的历史借阅记录归到新学号的洪祥/梁健飞，未还/已还状态和经办追溯保留。四张带系统标题栏的最终包整窗截图与逐项值见 [最终测试记录](final-test-record.md#4-最新交付包与真实桌面验收)。
- 结论：该历史轮次的交付以本节 ZIP、哈希和 `8c6ca49` 为准，后续已由 `17fc93c` 的界面清理包替代；第二台实体电脑人工验收仍未完成，下面 7 项保持未勾选。

## 2026-12-26 历史回归验收（2a9969e，学号账号重构前）

- 日期：2026-12-26。
- 执行人 / 验证者：DeepSeek Harness（AI 助手按用户“整合进来重新打包”的要求运行并核对日志、哈希、数据库和真实桌面界面）。
- 应用测试对象：应用集成基线 `2a9969e4917c8fe6e40f6713482c73109ad6b422`，包含读者注册/验证码/读者资料扩展、管理员借还办理与到期统计等全部已合并模块。
- 环境：Windows 11 Home China x64，10.0.26300；Qt 6.9.3 `mingw_64`；MinGW GCC 13.1.0；CMake 4.3.1-msvc1 + Ninja 1.13.2；Windows PowerShell 5.1。
- 构建与测试：Release 重新配置并构建成功，CTest **10/10 全部通过**，90 条 Qt Test 记录（含钩子）通过，`Total Test time (real) = 4.04 sec`。逐组结果见 [2a9969e 历史测试记录](final-test-record-2a9969e.md)。
- 打包：`windeployqt` 部署完成，独立临时目录精简 `PATH` 烟雾测试与 ZIP 生成成功。仅见非致命的可选部署组件提示，不阻止启动。
- 交付压缩包：`dist/qt-library-management-windows.zip`，**28,713,811 字节**，SHA256 `F60340204D224F3FAE24D3BD098279F1F9B32A7CD83D33F32A881DD7DE75C6BD`。
- 解压目录 32 个文件、68,251,592 字节；`qt-library-management.exe` 3,746,201 字节，SHA256 `703CA7889C827E7F62B8392061B519306418F40A490102D86351588258F09648`。`VERSION.txt` 记录 `Git commit: 2a9969e`、Qt 6.9.3、Release、Windows x64。
- 隔离烟雾测试：`Result: Passed`；演示模式打开“登录 - 图书管理系统”，创建 53,248 字节演示库；正常模式显示“创建初始管理员”，自动完成初始管理员创建、登录并创建 45,056 字节正常库（`InitialAdminFlow: Passed`）。
- 该历史包真实桌面验收：把当时的 2a9969e ZIP 解压到独立目录，以 `--demo` 和全新验收库启动；实际填写注册卡片，输入随机 4 位验证码、勾选协议并提交，界面返回登录页显示“注册成功，请使用新账号登录”；用新注册的 `accept_new_reader` 登录进入读者服务；再以旧演示管理员 `demo-admin` 进入馆员工作台，读者管理显示 4 位读者且新账号为普通读者/正常。SQLite 核对新账号 `id=5`、角色 `reader`、启用状态 1、空资料列规范存储、密码为带盐哈希。六张带系统标题栏的整窗截图和逐项值归档于 [2a9969e 最终测试记录](final-test-record-2a9969e.md)。本轮 8c6ca49 已用学号账号替换这些旧演示身份，该段仅作历史证据。

## 2026-12-26 上午历史回归验收（bcbad2d）

- 日期：2026-12-26。
- 执行人 / 验证者：DeepSeek Harness（AI 助手按用户“更新提交资料和 Windows 安装包”的要求运行并核对日志、哈希和界面）。
- 应用测试对象：当时 `main` 的 `bcbad2de2675b1c54b23f1345b004e0b68ce05eb`，包含三号分支的到期、超期、统计、迁移与管理员借还办理，不含后续注册扩展。
- 环境：Windows 11 Home China x64，10.0.26300；Qt 6.9.3 `mingw_64`；MinGW GCC 13.1.0；CMake 4.3.1-msvc1 + Ninja 1.13.2；Windows PowerShell 5.1。
- 构建与测试：Release 重新配置并构建成功，CTest **9/9 全部通过**，83 条 Qt Test 记录（含钩子）通过，`Total Test time (real) = 4.31 sec`。逐组结果见 [最终测试记录](final-test-record.md)。
- 打包：`windeployqt` 部署完成，独立临时目录精简 `PATH` 烟雾测试与 ZIP 生成成功。仅见非致命的 `dxcompiler.dll` / `dxil.dll` 未找到提示，不阻止启动。
- 交付压缩包：`dist/qt-library-management-windows.zip`，**28,682,034 字节**，SHA256 `3FA1F3E4604100D00E6C2B7C4149B115389361B569168830B44AE827CA8CBBCA`。
- 解压目录 32 个文件、68,144,764 字节；`qt-library-management.exe` 3,639,373 字节，SHA256 `59B90A724C2FD58FD8F075DC6F6271989D9886DECFD8978381A33C9468C7181C`。`VERSION.txt` 记录 `Git commit: bcbad2d`、`Qt version: 6.9.3`、Release、Windows x64。
- 隔离烟雾测试：`Result: Passed`；演示模式打开“登录 - 图书管理系统”，创建 49,152 字节演示库；正常模式显示“创建初始管理员”，自动完成初始管理员创建、登录并创建 40,960 字节正常库。
- 该历史包真实界面验收：把当时的 ZIP 解压到独立目录，以 `--demo` 和全新验收库启动，由 `demo-admin` 在“借还办理”为演示读者甲代借 `CLASSIC-026`：界面可借 15→14，新增未还记录 4，状态提示“已办理借出”；随后在确认框确认归还：可借 14→15，记录 4 从未还列表移除，状态提示“已办理归还”。SQLite 核对 `due_at` 恰为借出后 30 天，借出/归还分别写入 `operator_id=borrowed_by=1`、`return_operator_id=returned_by=1`，库存与记录一致。三张历史包截图及逐项值保留在 [最终测试记录第 5.1 节](final-test-record.md)。该验收不包含注册功能，读者端全流程历史验收仍属于更早的 `93860a8` 包。

## 第二台电脑人工验收

以下项目需要把 ZIP 复制到另一台干净的 Windows 10/11 x64 电脑后勾选：

- [ ] 解压后无需安装 Qt 即可启动。
- [ ] `start-normal.cmd` 首次启动可创建管理员并登录。
- [ ] `start-demo.cmd` 可用四个学号账号登录：管理员 `25334162`（张永昌）、`24322075`（廖达雄）；读者 `25334044`（洪祥）、`25334063`（梁健飞），密码均为对应学号。
- [ ] 退出后可以切换身份，管理员与读者进入不同页面。
- [ ] 停用有未还图书的读者会被拒绝，归还后可以停用。
- [ ] 完成一次查书、借书、归还和重启检查，库存与记录保持一致。
- [ ] 记录第二台电脑的 Windows 版本、运行步骤和依赖问题。

本机隔离测试和本机真实界面验收不能替代第二台实体电脑验收，因此这一组保持待人工完成；issue #9 应在拿到第二台电脑的实际验收记录后再关闭。

前面“返工分支本机验收记录”中的 30,029,477 字节 ZIP（SHA256 `A602...`）、`93860a8` 的 28,639,829 字节 ZIP、`bcbad2d` 的 28,682,034 字节 ZIP、`2a9969e` 的 28,713,811 字节 ZIP 与 `8c6ca49` 的 28,715,392 字节 ZIP 均只作历史记录，不能代替最新包。最新提交资料应使用“最新 main 回归验收（2026-12-26，精简重复导航，17fc93c）”的 **28,711,809 字节 ZIP**、`VERSION.txt` 中的 `17fc93c`、四个学号账号和第二台电脑清单；第二台电脑尚未验收，7 项均保持未勾选。
