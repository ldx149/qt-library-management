# 历史归档：2a9969e 回归的最终测试记录（2026-12-26）

> 本页是重构学号演示账号之前、基线 `2a9969e` 的完整回归记录，保留为历史证据。当前最新交付与验收见 [最终测试记录](final-test-record.md)。

本记录以 2026-12-26 从集成了读者注册、读者资料扩展与既有借还功能的 `main` 应用基线重建的 Windows 交付包为最终口径。应用代码测试对象为 `2a9969e4917c8fe6e40f6713482c73109ad6b422`，包含三号分支的到期、超期、统计与迁移、管理员借还办理、四号分支的读者自助注册/图形验证码/读者资料扩展，以及集成时补充的回归测试。本轮重新构建、全量测试、打包和真实新包验收，并同步更新文档、截图和提交资料。

2026-12-26 上午的 `bcbad2d` 回归包、2026-12-21 的 `93860a8` 收口记录、作者阶段报告和旧交付包验收保留为历史证据，具体口径见第 5 节。

## 1. 最新验证环境

| 项目 | 版本 / 说明 |
| --- | --- |
| 系统 | Windows 11 Home China x64，10.0.26300 |
| Qt | 6.9.3 `mingw_64`，`C:\Qt\6.9.3\mingw_64` |
| 编译器 | MinGW GCC 13.1.0，`C:\Qt\Tools\mingw1310_64` |
| 构建 | CMake 4.3.1-msvc1 + Ninja 1.13.2，Release |
| 测试 | Qt Test 6.9.3，CTest 全量运行 |
| 命令行 | Windows PowerShell 5.1 |
| 数据库 | SQLite，Qt `QSQLITE` 驱动 |

各模块报告中仍保留作者阶段的 Qt 6.12.0、CMake 3.30.5 等环境记录；它们不等于最终合并验证环境。最新合并结果的回归以第 2–4 节为准。

## 2. 标准构建与完整 CTest

从 `2a9969e` 的 Windows 11 + Qt 6.9.3 Release 构建目录执行：

```powershell
cmake --build build
ctest --test-dir build --output-on-failure -V
```

**CTest 10/10 全部通过，0 失败；90 条 Qt Test 记录通过（包含生命周期钩子，不等同于 90 个业务场景）。**

| CTest 组 | 范围 | 结果 | Qt Test Totals | CTest 用时 |
| --- | --- | --- | --- | --- |
| `catalog_service` | 馆藏书目、搜索、库存规则 | Passed | 18 passed, 0 failed | 0.52 s |
| `catalog_ui` | 馆藏界面、统计与真实千册数据 | Passed | 13 passed, 0 failed | 1.05 s |
| `accounts` | 登录、密码哈希、角色、读者管理、注册与验证码、SQLite 账号仓储 | Passed | 7 passed, 0 failed | 0.14 s |
| `accounts_ui` | 登录/注册控件交互、管理员读者资料界面、旧库迁移与备份 | Passed | 6 passed, 0 failed | 0.75 s |
| `library_integration` | 账号、馆藏与借还联调 | Passed | 3 passed, 0 failed | 0.22 s |
| `reader` | 读者端检索、借还与界面刷新 | Passed | 19 passed, 0 failed | 0.64 s |
| `demo_catalog` | 千册演示数据、双语检索与持久化 | Passed | 4 passed, 0 failed | 0.17 s |
| `circulation_rollback` | 借书、还书、管理员代办的失败回滚 | Passed | 6 passed, 0 failed | 0.08 s |
| `circulation_due_statistics` | 30 天到期、超期、统计与旧库迁移 | Passed | 8 passed, 0 failed | 0.27 s |
| `admin_circulation` | 管理员代办权限、校验与页面刷新 | Passed | 6 passed, 0 failed | 0.20 s |

CTest 汇总为 `100% tests passed, 0 tests failed out of 10`，`Total Test time (real) = 4.04 sec`。循环口径、边界、失败回滚和迁移场景见 [数据库与借还模块验收记录](database-test-report.md)；账号扩展的用例和规则见 [四号模块测试记录](accounts-test-report.md) 与 [账号与会话接口说明](accounts-interface.md)。

## 3. 报告与证据索引

| 范围 | 最新验证结果 | 报告与截图 |
| --- | --- | --- |
| 管理员馆藏与借阅记录 | `catalog_service`、`catalog_ui` 共 31 条记录通过（27 个业务用例 + 4 个生命周期钩子） | [1 号模块测试记录](test-report-1.md)；千册统计截图见 [默认在架](images/catalog-app-default.png)、[含下架 68 种/1,000 册](images/catalog-app.png)、[关键字筛选](images/catalog-app-filter.png) |
| 读者查询、借还与我的借阅 | `reader` 19 条记录通过（17 个业务用例 + 2 个钩子）；本轮未重新执行读者端全流程手工脚本 | [2 号模块测试记录](test-report-2.md)；其第 9–10 节是 `93860a8` 历史交付包的真实读者验收 |
| 到期、超期、统计、迁移与事务一致性 | `circulation_rollback`、`circulation_due_statistics`、`demo_catalog`、`library_integration` 全部通过 | [数据库与借还模块验收记录](database-test-report.md) |
| 管理员借还办理 | `admin_circulation` 6 条记录通过；`bcbad2d` 回归包曾用真实界面核对代借、代还及数据库审计 | 第 5.1 节保留了该历史回归包的结论；最新包未重复这条手工脚本 |
| 账号、注册与读者资料 | `accounts` 7 条、`accounts_ui` 6 条记录通过；本章第 4 节用**最新真实交付包**完成新读者注册、登录、管理员列表及 SQLite 核对 | [四号模块测试记录](accounts-test-report.md)、[账号与会话接口说明](accounts-interface.md)、[最新新包整窗截图](images/accounts-release-01-login.png) |
| Windows 交付 | 标准构建、10/10 CTest、隔离烟雾测试、新包桌面验收与 ZIP 校验通过 | [Windows 打包与启动验收](windows-packaging.md) |

所有报告均为原生 Markdown，图片使用仓库相对路径引用，随提交资料一起携带。管理员借还页存在独立统计与超期查询接口，但没有单独的统计仪表盘页面；本记录不把服务测试说成已有统计界面。

## 4. 最新交付包与真实界面验收

### 4.1 最新构建产物

- 构建来源：应用集成基线 `2a9969e4917c8fe6e40f6713482c73109ad6b422`，Qt 6.9.3，Release，Windows x64。
- 交付压缩包：`dist/qt-library-management-windows.zip`，**28,713,811 字节**，SHA256 `F60340204D224F3FAE24D3BD098279F1F9B32A7CD83D33F32A881DD7DE75C6BD`。
- 解压运行目录 32 个文件、解压后 68,251,592 字节；包内 `qt-library-management.exe` 3,746,201 字节，SHA256 `703CA7889C827E7F62B8392061B519306418F40A490102D86351588258F09648`。
- `VERSION.txt`：`Application: Qt Library Management`、`Git commit: 2a9969e`、`Qt version: 6.9.3`、`Build configuration: Release`、`Architecture: Windows x64`。
- 标准 Release 构建、全量 CTest、`windeployqt`、独立临时目录精简 `PATH` 烟雾测试与 ZIP 生成全部通过。隔离烟雾测试结果为 `Result: Passed`：演示模式打开“登录 - 图书管理系统”，创建 53,248 字节演示库；正常模式显示“创建初始管理员”，自动完成初始管理员创建与登录（`InitialAdminFlow: Passed`），创建 45,056 字节正常库。仅有 `windeployqt` 的非致命可选组件提示，不阻止运行。

### 4.2 新包真实桌面验收：注册 → 新读者登录 → 管理员可见

- 时间与执行人：2026-12-26 11:51–11:53（Asia/Shanghai），DeepSeek Harness（AI 助手按用户“整合进来重新打包”的请求构建、打包并验收）。
- 验收对象：把上面**最新的 2a9969e ZIP**解压到独立目录，直接运行解压出的 `qt-library-management.exe --demo --database <全新验收库>`；不是源码构建目录中的程序，也没有沿用 `bcbad2d` 的旧库。桌面整窗截图由自动化工具抓取，登录/注册阶段 1182×792、登录后主窗口 1382×872，保留系统标题栏。
- 登录页与注册入口：新包首次打开显示统一的“账号登录”页，包含用户名、密码、“立即注册”“忘记密码 / 账号问题”和退出入口。见 [新包登录页](images/accounts-release-01-login.png)。
- 注册卡片：点击“立即注册”后切换到独立卡片，含用户名、密码、确认密码、图形验证码和“我已阅读并同意账号使用规则”复选框，支持返回登录。见 [新包注册页](images/accounts-release-02-register.png)。
- 实际提交注册：`accept_new_reader` 按规则填写两次密码；看到一次随机 4 位验证码 `VV67`，输入小写 `vv67`（服务不区分大小写）；勾选协议后点击“提交注册”。此时的真实界面见 [已填写、待同意并提交](images/accounts-release-03-register-filled.png)。
- 注册成功反馈：页面返回登录卡片，保留用户名 `accept_new_reader`、清空密码与注册资料，并显示“注册成功，请使用新账号登录”。见 [注册成功后的登录页](images/accounts-release-04-register-success.png)。
- 新读者实际登录：用刚注册的账号和密码通过登录卡片进入“图书管理系统 - 读者服务”，默认展示图书查询页，右上角显示用户名 `accept_new_reader` 和“读者”身份。新账号不是管理员，资料显示和权限分流生效。见 [新读者登录后的主窗口](images/accounts-release-05-registered-reader.png)。
- 管理员真实可见性：退出读者端，使用演示管理员 `demo-admin` 登录，进入馆员工作台“读者管理 → 读者账号”。列表七列为“用户名、姓名、读者证号、院系/部门、联系方式、读者类型、状态”，底部显示“共 4 位读者”。首行即刚自助注册的读者：用户名 `accept_new_reader`、姓名 `accept_new_reader`、证号/院系/联系方式 `未填写`、类型 `普通读者`、状态 `正常`。见 [管理员读者管理页](images/accounts-release-06-admin-reader-list.png)。
- SQLite 交叉核对：新包在全新演示库 `acceptance.sqlite3` 中的 `users` 表注册前 4 人、注册后 5 人；新行 `id=5`，`username=display_name=accept_new_reader`，`role=reader`，`is_active=1`，`reader_card_no` / `department` / `contact` 均为空串，`reader_type=普通读者`；`password_hash` 为长度 90 的 PBKDF2-SHA256 带盐哈希串而非明文。该验收库 SHA256 为 `96F5FC454CAAB34F50809A4B90F29C275D1674B77DC500ACADAD2381038B424E`。
- 结论：最新交付包中的注册入口、验证码输入、协议勾选、成功反馈、新读者登录、角色分流，以及管理员读者列表与数据库资料落盘均真实生效。该真实验收聚焦新合入的注册链路；管理员编辑资料和多种旧库备份迁移场景由 `accounts_ui` 自动化用例覆盖，本轮桌面验收未声称手工编辑过资料。

## 5. 历史交付记录（不代表最新包）

### 5.1 2026-12-26 上午回归：`bcbad2d`

- 应用代码基线 `bcbad2de2675b1c54b23f1345b004e0b68ce05eb`，包含三号分支和管理员借还办理，不含本轮的读者自助注册/资料扩展。
- 当时构建的 Windows 包为 **28,682,034 字节**，SHA256 `3FA1F3E4604100D00E6C2B7C4149B115389361B569168830B44AE827CA8CBBCA`；EXE 3,639,373 字节，SHA256 `59B90A724C2FD58FD8F075DC6F6271989D9886DECFD8978381A33C9468C7181C`。CTest 9/9、83 条 Qt Test 记录通过，CTest 用时 4.31 s；隔离烟雾为演示库 49,152 字节、正常库 40,960 字节。
- 该历史包用真实桌面完成了管理员 `demo-admin` 为演示读者甲代借 `CLASSIC-026`（可借 15→14、新增未还记录 4）、代还（14→15、未还记录移除）以及 SQLite 的 `due_at`、`operator_id/borrowed_by`、`return_operator_id/returned_by` 审计核对；证据图保留为 [初始页](images/admin-circulation-bcbad2d.png)、[代借后](images/admin-circulation-borrowed-bcbad2d.png)、[代还后](images/admin-circulation-returned-bcbad2d.png)。该记录证明的是 `bcbad2d` 特征包，不能声称其中已有注册功能。

### 5.2 2026-12-21 收口：`93860a8`

- 应用测试对象：`93860a86ff2e1d1811b3afb68460d6f39465ad9f`，当时只补文档、截图和提交资料。
- 标准构建为 Windows 11 + Qt 6.9.3 Release，CTest **7/7**、67 条 Qt Test 记录（含钩子）通过：`catalog_service` 18、`catalog_ui` 13、`accounts` 6、`library_integration` 3、`reader` 19、`demo_catalog` 4、`circulation_rollback` 4；合计 CTest 用时 2.87 s。
- 旧 Windows 包 28,639,829 字节，SHA256 `048505BBC72918E463D60C3420C8B9028B2EA5EF874219956466166719FD22AA`；旧 EXE SHA256 `58B0F3F66B76D4D7B742052EA32720BA55654EFB149E2C9601B9CF703DDB3A7C`。旧隔离烟雾为演示库 36,864 字节、正常库 28,672 字节。
- 旧包上的读者端验收于 2026-12-21 23:39–23:48 完成，逐步操作和截图完整保留在 [2 号模块测试记录第 9–10 节](test-report-2.md)。其中 `reader-*.png` 九张图是旧包证据，**不是**最新包的截图。

### 5.3 作者阶段与计划报告

- [1 号模块测试记录](test-report-1.md) 第 10 节的管理员借还办理是 2026-12-25 作者阶段 Qt 6.12.0 记录，原图 `images/admin-circulation.png` 保留不动。
- [四号模块测试记录](accounts-test-report.md) 第 2–5 节的 Qt 6.9.3 8/8、73 条记录和离屏控件截图是 2026-12-24 作者分支阶段证据；其第 6 节所述“合并后必须重建”的待办已由本页第 2、4 节完成。离屏截图仍保留为控件级渲染，最新真实桌面整窗截图以第 4.2 节为准。
- `docs/功能补全报告.docx` 是 2026-12-23 V1.1、基线 `3f86dca` 的补全计划，保留原报告的历史口径；实际合入与验证状态以本页为准。

## 6. 尚待人工完成的范围

- “第二台电脑人工验收”7 项仍需在另一台干净的实体 Windows 10/11 x64 电脑上逐项勾选；本机隔离启动和本机真实界面验收不能替代该步骤，issue #9 保持打开直到记录补齐。
- “记住我/下次免密登录”、续借、预约、并发压力测试以及尚未自动化覆盖的个别交互属于已知边界；账号图形验证码是本地进程内挑战，不等同于服务端防自动化。详见各模块报告“已知限制”，本记录不将其声称为已完成或已自动验证。
- 本轮只重建并验证最新应用的提交资料；课堂演示、最终提交状态确认以及第二台电脑验收仍由人工完成。
