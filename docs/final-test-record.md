# 最终测试记录（2026-12-26，学号演示账号）

本记录以 2026-12-26 更新学号演示账号后的 `main` 应用基线重建 Windows 交付包为最终口径。应用代码测试对象为 `8c6ca49fb802f91aea049813d5146cca8d837ca0`，包含此前已合并的到期与借还办理、读者注册与资料扩展，以及本轮两张管理员和两张读者演示身份的修改、旧演示库迁移和回归测试。本轮重新构建、执行全量测试、打包、隔离启动，并用最终 ZIP 的真实界面逐一验证四个账号。

上一轮 `2a9969e`（读者注册/资料集成）的完整报告已归档为 [2a9969e 最终测试记录](final-test-record-2a9969e.md)；更早的 `bcbad2d`、`93860a8` 等记录均只作历史证据，不代表本轮凭据或最新包。

## 1. 最新验证环境

| 项目 | 版本 / 说明 |
| --- | --- |
| 系统 | Windows 11 Home China x64，10.0.26300 |
| Qt | 6.9.3 `mingw_64`，`C:\Qt\6.9.3\mingw_64` |
| 编译器 | MinGW GCC 13.1.0，`C:\Qt\Tools\mingw1310_64` |
| 构建 | CMake 4.3.1-msvc1 + Ninja 1.13.2，Release |
| 测试 | Qt Test 6.9.3，CTest 全量运行 |
| 命令行 | Windows PowerShell 5.1（打包脚本）与 PowerShell 7（核验） |
| 数据库 | SQLite，Qt `QSQLITE` 驱动 |

各模块报告中作者阶段的 Qt 6.12.0、CMake 3.30.5 和旧演示账号属于历史，不是本轮环境或凭据。

## 2. 标准构建与完整 CTest

从 `8c6ca49` 在全新的 Release 构建目录执行 `tools/build-windows-package.ps1`，脚本完成配置、构建、全量 CTest、部署、隔离烟雾测试与 ZIP 生成。另用同一构建目录执行 `ctest -V` 核对分组记录数。

**CTest 10/10 全部通过，0 失败；93 条 Qt Test 记录通过（包含生命周期钩子，不等同于 93 个业务场景）。** 打包流程中的汇总为 `100% tests passed, 0 tests failed out of 10`，`Total Test time (real) = 4.71 sec`。

| CTest 组 | 范围 | 结果 | Qt Test Totals | CTest 用时 |
| --- | --- | --- | --- | --- |
| `catalog_service` | 馆藏书目、搜索、库存规则 | Passed | 18 passed, 0 failed | 0.66 s |
| `catalog_ui` | 馆藏界面、统计与真实千册数据 | Passed | 13 passed, 0 failed | 0.93 s |
| `accounts` | 登录、密码哈希、角色、读者管理、注册与验证码、SQLite 账号仓储 | Passed | 7 passed, 0 failed | 0.21 s |
| `accounts_ui` | 登录/注册控件交互、管理员读者资料界面、旧库迁移与备份 | Passed | 6 passed, 0 failed | 0.72 s |
| `library_integration` | 四个学号账号身份与密码认证、账号/馆藏/借还联调 | Passed | 3 passed, 0 failed | 0.27 s |
| `reader` | 读者端检索、借还与界面刷新 | Passed | 19 passed, 0 failed | 0.68 s |
| `demo_catalog` | 千册演示数据、双语检索、学生演示账号及旧演示库原子升级 | Passed | 7 passed, 0 failed | 0.45 s |
| `circulation_rollback` | 借书、还书、管理员代办的失败回滚 | Passed | 6 passed, 0 failed | 0.18 s |
| `circulation_due_statistics` | 30 天到期、超期、统计与旧库迁移 | Passed | 8 passed, 0 failed | 0.36 s |
| `admin_circulation` | 管理员代办权限、校验与页面刷新 | Passed | 6 passed, 0 failed | 0.22 s |

本轮重点回归口径：

- 全新演示库四账号的学号、姓名、管理员/读者角色、启用状态、普通读者类型、空资料列及学号密码认证；核验数据库存储的是加盐哈希。
- 旧演示库升级后保留 68 种 / 1,000 册馆藏与两笔未还、一笔已归还历史；四账号换成新学号和新显示名，额外用户及其密码保留；历史归还记录从原停用测试读者归到仍为读者的 2 号并保持经办人追溯一致。
- 目标学号已被其他账号占用时，迁移报错且事务回滚，四个旧身份、旧资料与借阅关系均保持原样；删除冲突账号后重试成功。
- 升级成功后再次用演示模式启动为无操作，不覆盖用户后来修改的密码。原停用账号拦截由自动化测试的临时库夹具覆盖，不再给默认演示库添加额外测试账号。

## 3. 报告与证据索引

| 范围 | 本轮验证结果 | 报告与截图 |
| --- | --- | --- |
| 管理员馆藏与借阅记录 | `catalog_service`、`catalog_ui` 共 31 条记录通过（27 个业务用例 + 4 个生命周期钩子） | [1 号模块测试记录](test-report-1.md)；文中旧账号是当时证据，不用于当前演示库 |
| 读者查询、借还与我的借阅 | `reader` 19 条记录通过；洪祥的初始“我的借阅”含 1 条未还与 1 条已还历史 | [2 号模块测试记录](test-report-2.md)；正文旧包验收是 `93860a8` 历史证据 |
| 到期、超期、统计、迁移与事务一致性 | `circulation_rollback`、`circulation_due_statistics`、`demo_catalog`、`library_integration`、`admin_circulation` 全部通过 | [数据库与借还模块验收记录](database-test-report.md)；当前默认演示身份与迁移契约见 [数据库契约](database-contract.md#演示数据) |
| 账号、注册与读者资料 | `accounts` 7 条、`accounts_ui` 6 条记录通过；上一轮真实包注册链路记录仍属于 `2a9969e` | [四号模块测试记录](accounts-test-report.md)、[账号与会话接口说明](accounts-interface.md)、[上一轮完整报告](final-test-record-2a9969e.md) |
| 学号演示账号与 Windows 交付 | 本轮全量 10/10 通过；最终 ZIP 隔离烟雾通过；四账号在真实解压包逐一登录成功 | 第 4 节与 [Windows 打包与启动验收](windows-packaging.md) |

## 4. 最新交付包与真实桌面验收

### 4.1 最终构建产物

- 构建来源：`8c6ca49fb802f91aea049813d5146cca8d837ca0`，Qt 6.9.3，Release，Windows x64。
- 交付压缩包：`dist/qt-library-management-windows.zip`，**28,715,392 字节**，SHA256 `376381EB5811C4B146596BF6A7D4A3C2726DF66D56FABE56FD417D421F8630B1`。
- 解压运行目录 32 个文件、解压后 68,257,196 字节；包内 `qt-library-management.exe` 3,751,805 字节，SHA256 `7F0E49F7DFF579A8381F1B23A68FA8133FD70990D7E60B7BB8D9C6E645AD124A`。
- `VERSION.txt`：`Application: Qt Library Management`、`Git commit: 8c6ca49`、`Qt version: 6.9.3`、`Build configuration: Release`、`Architecture: Windows x64`。
- `windeployqt` 部署、精简 `PATH` 的独立临时目录烟雾测试和 ZIP 生成全部通过。烟雾结果 `Result: Passed`：演示模式打开“登录 - 图书管理系统”，创建 53,248 字节演示库；正常模式显示“创建初始管理员”，自动完成初始管理员创建、登录并创建 45,056 字节正常库（`InitialAdminFlow: Passed`）。部署只出现非致命的可选图形组件提示，不阻止运行。

### 4.2 最终解压包真实桌面验收：四个学号账号逐一登录

- 验收对象：把上面的**最终 ZIP**解压到独立目录，直接运行解压出的 `qt-library-management.exe --demo --database <全新验收库>`。使用全新的最终验收库，不清空、不复用任何用户个人库；进程环境不引用仓库构建目录或单独安装的 Qt 插件。桌面整窗截图由自动化工具抓取，1382×872，保留系统标题栏，副本保存在仓库图片目录。
- 张永昌（`25334162`，管理员）：在登录页输入学号和同一学号密码，进入“图书管理系统 - 馆员工作台”，右上角显示姓名张永昌和“管理员”标识；馆员默认展示“读者管理”，两行读者学号 `25334044`、`25334063`，姓名洪祥、梁健飞，资料列“未填写”，类型“普通读者”，状态“正常”，底部“共 2 位读者”。见 [张永昌登录最终包后的馆员页](images/demo-accounts-8c6ca49-admin-zhang.png)。
- 廖达雄（`24322075`，管理员）：退出并重新启动同一最终解压包，以学号作为用户名和密码登录成功，同样进入馆员工作台，右上角显示廖达雄和“管理员”，读者管理列出洪祥、梁健飞两位读者及“共 2 位读者”。见 [廖达雄登录最终包后的馆员页](images/demo-accounts-8c6ca49-admin-liao.png)。
- 洪祥（`25334044`，读者）：重新启动最终包后登录成功，进入“图书管理系统 - 读者服务”，右上角显示洪祥及“读者”标识，不是馆员工作台。见 [洪祥登录最终包后的读者页](images/demo-accounts-8c6ca49-reader-hong.png)。
- 梁健飞（`25334063`，读者）：重新启动最终包后登录成功，进入读者服务，右上角显示梁健飞及“读者”标识。见 [梁健飞登录最终包后的读者页](images/demo-accounts-8c6ca49-reader-liang.png)。
- SQLite 交叉核对最终验收库（53,248 字节）：`users` 恰有四行，`id=1..4` 的 `username/display_name/role/is_active` 分别为 `25334162/张永昌/admin/1`、`25334044/洪祥/reader/1`、`25334063/梁健飞/reader/1`、`24322075/廖达雄/admin/1`；四人读者证号、院系、联系方式均为空串，读者类型均为普通读者。四个 `password_hash` 都是 PBKDF2-SHA256 带盐哈希（长度 90，以 `pbkdf2_sha256$` 开头），不是学号或其他明文；真实界面逐一认证成功证明学号密码可用。
- 迁移后的初始业务数据核对：`loans` 中 `DEMO-001` 由 `reader_id=2` 洪祥借出且未归还，经办/借出方为 1 张永昌；`DEMO-002` 由 `reader_id=3` 梁健飞借出且未归还；`DEMO-003` 已归还历史归 `reader_id=2`，`returned_at=2026-12-01T05:00:00Z`，借出/归还经办字段为 `returned_by=1`、`return_operator_id=1`，历史 `borrowed_by=2`。馆藏仍为 68 种（67 种在架、1 种下架），在架可借合计 997 册，与初始两册借出状态一致。
- 结论：最终 ZIP 无需安装 Qt 即可启动；四张真实界面截图、四次独立登录与 SQLite 查询相互印证，两个管理员姓名/角色与两个读者姓名/角色均正确。此轮真实界面验收针对新演示账号；管理员借还、注册及资料编辑的完整流程由全量自动化用例覆盖，上文未把自动化测试说成重新手工操作。

## 5. 历史记录与边界

- [2a9969e 最终测试记录（本轮变更前归档）](final-test-record-2a9969e.md)：基线 `2a9969e` 的 CTest 10/10、90 条 Qt Test 记录、旧 Windows 包指纹及真实注册→新读者登录→管理员可见验收。该轮 ZIP 和旧账号仅作历史证据，不能替代本轮包。
- [Windows 打包与启动验收](windows-packaging.md) 保留各轮生产构建的包大小、SHA256、烟雾结果和验收摘要；其历史节的旧账号均按其所属包理解。
- “第二台电脑人工验收”7 项仍需在另一台干净的实体 Windows 10/11 x64 电脑上逐项完成，本机隔离启动和真实界面验收不能替代，issue #9 保持打开。
- 续借、预约、并发压力测试、“记住我/下次免密登录”和服务端验证码等仍是已知边界。演示账号使用统一学号口令仅为本课程演示授权，不是生产安全配置；数据库仍只存加盐哈希。课堂演示答辩、最终提交状态确认和第二台电脑验收由人工完成。
