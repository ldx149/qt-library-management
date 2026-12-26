# 四号模块测试记录（账号注册与读者资料补全）

- 作者阶段日期：2026-12-24
- 分支：`feat/accounts-registration-profile`，基线 `9d525e8`（PR #17 合并后的 `main`）
- 阶段集成验证（历史归档）：2026-12-26，应用集成基线 `2a9969e`（已合入 `main`）；最新学号演示账号口径见文首更新说明与[最终测试记录](final-test-record.md)
- 范围：登录页注册/忘记密码入口、读者自助注册与图形验证码、管理员读者资料扩展、旧账号库迁移、界面对象名与测试。
- 作者阶段结论：标准 Release 构建成功，CTest **8/8 通过**，Qt Test 共 **73 条记录通过（0 失败、0 跳过）**；真实主程序 `--demo --database <临时文件>` 离屏启动 3 秒保持运行并生成 40,960 字节演示库。
- **阶段集成复验（`2a9969e`，现已归档）**：账号扩展与三号分支、管理员借还办理合并后，在 Windows 11 + Qt 6.9.3 Release 重新构建，CTest **10/10 通过**，Qt Test 共 **90 条记录通过**；其中 `accounts` 7 条、`accounts_ui` 6 条（含新增旧库备份恢复回归）。当时解压后的真实 Windows 包完成新读者注册、登录、管理员读者列表与 SQLite 核对，详见 [2a9969e 最终测试记录](final-test-record-2a9969e.md)。其后 `8c6ca49` 把默认演示身份改为四个学号账号并保留账号扩展；最新重建、回归和四账号真实验收见 [当前最终测试记录](final-test-record.md)。

## 1. 验证环境

| 项目 | 版本 / 说明 |
| --- | --- |
| 系统 | Windows 11 x64 |
| Qt | 6.9.3 `mingw_64`，`C:\Qt\6.9.3\mingw_64` |
| 编译器 | MinGW GCC 13.1.0，`C:\Qt\Tools\mingw1310_64` |
| 构建 | CMake 4.3.1-msvc1 + Ninja 1.13.2，Release |
| 测试 | Qt Test 6.9.3，CTest 全量运行 |
| 数据库 | SQLite（Qt `QSQLITE` 驱动） |
| 构建目录 | `_supplement/build-accounts`（工作区内，不进入提交） |

界面测试环境：`QT_QPA_PLATFORM=offscreen`、`QT_QPA_FONTDIR=C:/Windows/Fonts`；生成截图时额外设置 `ACCOUNTS_SCREENSHOT_DIR`。离屏插件的 `FT_New_Face failed with index 0 : 2`、`This plugin does not support propagateSizeHints()` 为无害环境提示，不影响通过结果。测试全部为自动化运行；本轮没有在实体显示器上人工点选，也没有替代 issue #9 的第二台实体电脑验收。

## 2. 执行的命令

```powershell
$env:PATH = "C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.9.3\mingw_64\bin;C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;$env:PATH"
cmake --build ..\..\build-accounts --parallel 8
$env:QT_QPA_PLATFORM = 'offscreen'
$env:QT_QPA_FONTDIR = 'C:/Windows/Fonts'
ctest --test-dir ..\..\build-accounts --output-on-failure -V
```

演示模式烟雾测试：

```powershell
$env:QT_QPA_PLATFORM = 'offscreen'; $env:QT_QPA_FONTDIR = 'C:/Windows/Fonts'
.\..\..\build-accounts\qt_library_management.exe --demo --database <临时空路径>\smoke.sqlite3
```

进程 3 秒后仍存活；SQLite 查询确认 `users` 有 10 列、`idx_users_reader_card_no` 为带 `WHERE reader_card_no <> ''` 的唯一索引、4 个演示账号存在且 `demo-reader-a` / `demo-reader-b` 分别携带 `READER-0001` / `READER-0002`。

另在纯 ASCII 的独立构建目录用 `qmake ..\wt\accounts\qt-library-management.pro CONFIG+=release` + `mingw32-make -j8` 验证了 Qt Creator 使用的 `.pro` 工程：退出码 0，生成 `release\qt-library-management.exe`（3,369,472 字节），新增源文件均已列入工程。

## 3. 作者分支阶段 CTest 全量结果（8 组）

```text
100% tests passed, 0 tests failed out of 8
Total Test time (real) = 3.16 sec
```

| CTest 组 | 范围 | 结果 | Qt Test Totals | CTest 用时 |
| --- | --- | --- | --- | --- |
| `catalog_service` | 馆藏书目、搜索、库存规则 | Passed | 18 passed, 0 failed | 0.51 s |
| `catalog_ui` | 馆藏界面、统计与真实千册数据 | Passed | 13 passed, 0 failed | 0.89 s |
| `accounts` | 登录、密码哈希、角色、读者管理、注册校验、SQLite 仓储 | Passed | 7 passed, 0 failed | 0.13 s |
| `accounts_ui` | 登录/注册控件交互、管理员读者资料界面、旧库迁移 | Passed | 5 passed, 0 failed | 0.61 s |
| `library_integration` | 账号、馆藏与借还联调 | Passed | 3 passed, 0 failed | 0.20 s |
| `reader` | 读者端检索、借还与界面刷新 | Passed | 19 passed, 0 failed | 0.59 s |
| `demo_catalog` | 千册演示数据、双语检索与持久化 | Passed | 4 passed, 0 failed | 0.16 s |
| `circulation_rollback` | 借书、还书事务回滚 | Passed | 4 passed, 0 failed | 0.06 s |

合计 73 条 Qt Test `Totals` 记录（包含 `initTestCase` / `cleanupTestCase` 生命周期记录）。与扩展前相比新增 `accounts_ui` 一组，`accounts` 增加注册与验证码用例。

## 4. 新增/扩展用例

### 4.1 `accounts`（业务层，7 条记录含 2 个钩子）

| 测试函数 | 覆盖要点 |
| --- | --- |
| `passwordHashRoundTrip` | PBKDF2-SHA256 带盐哈希、错误密码、不同盐 |
| `loginFlow` | 正确/错误密码、未知账号、停用拦截、角色到会话 |
| `readerManagementPermissionsAndRules` | 管理员新增/编辑/启用停用；读者无权；有未还书不可停用；资料字段、空读者类型落为普通读者、证号唯一冲突、搜索匹配姓名/证号 |
| `registrationFlowAndCaptcha` | 验证码 4 位、大小写不敏感、空输入不消费、错误即消费并刷新、旧码不可复用；5 分钟过期边界（注入时钟）；用户名/密码/确认密码/协议勾选/重复用户名逐项失败；成功后角色固定读者、默认启用、显示名称取用户名、证号等资料为空、读者类型普通读者、密码哈希后可用新密码登录；注册接口没有角色或启用状态入参 |
| `sqliteRepositoryIntegration` | 完整 `users` 表绑定、资料持久化、NULL 转空串、部分唯一索引（空证号可多个、重复证号被数据库拒绝并映射 `ReaderCardTaken`）、`listActiveReaders` 过滤停用读者 |

### 4.2 `accounts_ui`（真实控件，最终 6 条记录含 2 个钩子）

| 测试函数 | 覆盖要点 |
| --- | --- |
| `registrationDialogFlow` | 登录卡片链接存在；忘记密码提示不改库不登录；立即注册切换到独立注册卡片；返回登录清空注册输入；验证码刷新换新码；非法用户名（空验证码）不消费旧码；已占用用户名、错误验证码均刷新验证码；确认密码不一致、未勾选协议分别提示；成功后回到登录卡片、保留用户名、清空密码、显示成功提示；新账号通过登录卡片真实进入读者主窗口 |
| `readerProfilePageAndDialogs` | 真实 SQLite + 管理员会话创建 `MainWindow`；读者表 7 列、表头、资料与“未填写”/“停用”展示、按证号/姓名/无结果搜索、刷新与计数；通过真实弹窗新增读者（四项资料、初始密码、确认密码）；编辑读者资料（院系、联系方式、类型），新密码留空时保留原哈希；再次仅填写新密码后新密码哈希生效且四项资料不变；刷新后模型与仓储一致 |
| `legacyDatabaseMigrationAndSqliteRegistration` | 构造旧版六列 `users` 库并插入管理员/读者；`LibraryDatabase::open` 后四个新列、部分唯一索引齐备；旧密码仍可登录；旧读者资料默认为空/普通读者；通过迁移后的库自助注册新读者成功；读者会话不能改资料，管理员可补全旧读者资料并持久化；再次打开幂等且数据保留；其他读者不能占用已存在证号 |
| `previousReleaseGainsReaderCardIndexAfterBackup` | 集成时补充的回归：模拟上一版 `main` 已有四列资料在用但缺少 `idx_users_reader_card_no`。打开后先生成 `.pre-upgrade.bak`，备份保留旧结构（缺索引）和读者资料；升级后的库补齐唯一索引并保留四项资料，数据库直接插入重复证号被 UNIQUE 约束拒绝；再次打开不生成新备份、不丢资料。 |

### 4.3 其余组

作者分支阶段的其余六组 `catalog_service`、`catalog_ui`、`reader`、`demo_catalog`、`circulation_rollback`、`library_integration` 全部保持通过，确认扩展没有破坏馆藏、借还、读者端和千册演示数据。`library_integration` 中管理员初始创建、读者借还与管理员查看记录流程通过。最终集成另有 `circulation_due_statistics` 8 条与 `admin_circulation` 6 条通过，全部 10 组、90 条记录的结果见 [最终测试记录](final-test-record.md) 第 2 节。

## 5. 界面截图证据

以下图片由 `accounts_ui` 用例创建真实控件并应用生产 `applicationStyleSheet()` 后，通过 Qt 离屏渲染保存；字体目录指向 Windows Fonts，因此中文正常显示。它们是控件级渲染，不是带 Windows 标题栏的整窗截图。

| 文件 | 场景 |
| --- | --- |
| [01-login.png](screenshots/01-login.png) | 扩展后的登录卡片：立即注册、忘记密码 / 账号问题 |
| [02-admin-reader-management.png](screenshots/02-admin-reader-management.png) | 管理员读者管理页：七列资料与搜索 |
| [03-reader-editor.png](screenshots/03-reader-editor.png) | 新增读者弹窗：初始密码与四项扩展资料 |
| [05-register.png](screenshots/05-register.png) | 独立注册卡片 |
| [06-register-validation.png](screenshots/06-register-validation.png) | 非法用户名错误提示、验证码刷新、焦点回到用户名字段 |
| [07-register-success.png](screenshots/07-register-success.png) | 注册成功返回登录、保留用户名、成功提示 |
| [08-login-forgot-notice.png](screenshots/08-login-forgot-notice.png) | 忘记密码/账号问题说明 |

已检查登录、注册、注册错误、注册成功、忘记密码提示、管理员列表、新增读者弹窗七张图的渲染效果。

## 6. 已知边界与未在本次完成的事项

- 图形验证码是桌面端进程内挑战，用于提升普通注册表单的填写质量，不等同于服务端防自动化攻击；程序没有账号锁定或频率限制，也不保存“记住我/免密登录”（现有预览中的“下次免密登录”未实现，不在补全要求的五项内）。
- “忘记密码 / 账号问题”只提供联系图书馆服务台的提示，不修改密码、不泄露账号是否存在。
- 本轮自动化验证在离屏 Qt 平台完成；没有在实体桌面上人工点击，也没有形成带系统标题栏的新整窗截图。
- **阶段发布状态（`2a9969e`，学号账号重构前，现已归档）**：作者阶段最后一条待办已关闭，账号扩展当时已合入应用基线 `2a9969e`。该历史包为 **28,713,811 字节**、SHA256 `F60340204D224F3FAE24D3BD098279F1F9B32A7CD83D33F32A881DD7DE75C6BD`，`VERSION.txt` 为 `2a9969e`、Qt 6.9.3、Release、Windows x64。当时真实桌面整窗验收证据为 [历史登录页](images/accounts-release-01-login.png)、[历史注册页](images/accounts-release-02-register.png)、[历史填写待提交](images/accounts-release-03-register-filled.png)、[历史注册成功](images/accounts-release-04-register-success.png)、[历史新读者主窗口](images/accounts-release-05-registered-reader.png)、[历史管理员读者列表](images/accounts-release-06-admin-reader-list.png)。它们证明当时账号扩展的注册链路，旧 `demo-admin` 等默认身份不再用于最新演示库。旧 `93860a8`、`bcbad2d` 与 `2a9969e` 均只作历史；当前发布口径是 `8c6ca49`、ZIP **28,715,392 字节**、SHA256 `376381EB5811C4B146596BF6A7D4A3C2726DF66D56FABE56FD417D421F8630B1`，以 [最终测试记录](final-test-record.md) 与 [Windows 打包验收](windows-packaging.md) 为准。
