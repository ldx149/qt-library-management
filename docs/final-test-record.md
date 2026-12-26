# 最终测试记录（2026-12-26 更新）

本记录以 2026-12-26 从最新 `main` 重建的 Windows 交付包为最终口径。应用代码测试对象为 `bcbad2de2675b1c54b23f1345b004e0b68ce05eb`，包含三号分支的到期、超期、统计与迁移，以及管理员借还办理。本轮重新构建、全量测试、打包和真实新包验收，并同步更新文档、截图和提交资料，不改业务代码。

2026-12-21 的 `93860a8` 收口记录、作者阶段报告和旧交付包验收保留为历史证据，具体口径见第 5 节。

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

从 `bcbad2d` 的 Windows 11 + Qt 6.9.3 Release 构建目录执行：

```powershell
cmake --build build
ctest --test-dir build --output-on-failure -V
```

**CTest 9/9 全部通过，0 失败；83 条 Qt Test 记录通过（包含生命周期钩子，不等同于 83 个业务场景）。**

| CTest 组 | 范围 | 结果 | Qt Test Totals | CTest 用时 |
| --- | --- | --- | --- | --- |
| `catalog_service` | 馆藏书目、搜索、库存规则 | Passed | 18 passed, 0 failed | 0.73 s |
| `catalog_ui` | 馆藏界面、统计与真实千册数据 | Passed | 13 passed, 0 failed | 1.05 s |
| `accounts` | 登录、密码哈希、角色与读者管理 | Passed | 6 passed, 0 failed | 0.20 s |
| `library_integration` | 账号、馆藏与借还联调 | Passed | 3 passed, 0 failed | 0.31 s |
| `reader` | 读者端检索、借还与界面刷新 | Passed | 19 passed, 0 failed | 0.83 s |
| `demo_catalog` | 千册演示数据、双语检索与持久化 | Passed | 4 passed, 0 failed | 0.28 s |
| `circulation_rollback` | 借书、还书、管理员代办的失败回滚 | Passed | 6 passed, 0 failed | 0.22 s |
| `circulation_due_statistics` | 30 天到期、超期、统计与旧库迁移 | Passed | 8 passed, 0 failed | 0.42 s |
| `admin_circulation` | 管理员代办权限、校验与页面刷新 | Passed | 6 passed, 0 failed | 0.25 s |

CTest 汇总为 `100% tests passed, 0 tests failed out of 9`，`Total Test time (real) = 4.31 sec`。循环口径、边界、失败回滚和迁移场景见 [数据库与借还模块验收记录](database-test-report.md)。

## 3. 报告与证据索引

| 范围 | 最新验证结果 | 报告与截图 |
| --- | --- | --- |
| 管理员馆藏与借阅记录 | `catalog_service`、`catalog_ui` 共 31 条记录通过（27 个业务用例 + 4 个生命周期钩子） | [1 号模块测试记录](test-report-1.md)；千册统计截图见 [默认在架](images/catalog-app-default.png)、[含下架 68 种/1,000 册](images/catalog-app.png)、[关键字筛选](images/catalog-app-filter.png) |
| 读者查询、借还与我的借阅 | `reader` 19 条记录通过（17 个业务用例 + 2 个钩子）；本轮未重新执行旧包的读者端手工脚本 | [2 号模块测试记录](test-report-2.md)；其第 9–10 节是 `93860a8` 历史交付包的真实读者验收 |
| 到期、超期、统计、迁移与事务一致性 | `circulation_rollback`、`circulation_due_statistics`、`demo_catalog`、`library_integration` 全部通过 | [数据库与借还模块验收记录](database-test-report.md) |
| 管理员借还办理 | `admin_circulation` 6 条记录通过；本节新交付包真实界面完成代借、代还及数据库审计核对 | [1 号报告作者阶段说明](test-report-1.md)（第 10 节）；下文第 4 节为新包最终证据 |
| 账号与 Windows 交付 | `accounts` 通过；标准构建、隔离烟雾测试、初始管理员流程与 ZIP 校验通过 | [账号接口](accounts-interface.md)、[Windows 打包与启动验收](windows-packaging.md) |

所有报告均为原生 Markdown，图片使用仓库相对路径引用，随提交资料一起携带。管理员借还页存在独立统计与超期查询服务接口，但没有单独的统计仪表盘页面；本记录不把服务测试说成已有统计界面。

## 4. 最新交付包与真实界面验收

### 4.1 最新构建产物

- 构建来源：最新 `main` `bcbad2de2675b1c54b23f1345b004e0b68ce05eb`，Qt 6.9.3，Release，Windows x64。
- 交付压缩包：`qt-library-management-windows.zip`，**28,682,034 字节**，SHA256 `3FA1F3E4604100D00E6C2B7C4149B115389361B569168830B44AE827CA8CBBCA`。
- 解压运行目录 32 个文件、解压后 68,144,764 字节；包内 `qt-library-management.exe` 3,639,373 字节，SHA256 `59B90A724C2FD58FD8F075DC6F6271989D9886DECFD8978381A33C9468C7181C`。
- `VERSION.txt`：`Application: Qt Library Management`、`Git commit: bcbad2d`、`Qt version: 6.9.3`、`Build configuration: Release`、`Architecture: Windows x64`。
- 标准 Release 构建、全量 CTest、`windeployqt`、独立临时目录精简 `PATH` 烟雾测试与 ZIP 生成全部通过。隔离烟雾测试：演示模式打开“登录 - 图书管理系统”，创建 49,152 字节演示库；正常模式显示“创建初始管理员”，自动完成初始管理员创建与登录，创建 40,960 字节正常库。详见 [Windows 打包与启动验收](windows-packaging.md)。

### 4.2 新包真实管理员借还验收

- 时间与执行人：2026-12-26 11:17–11:18（Asia/Shanghai），DeepSeek Harness（AI 助手按用户“更新提交资料和 Windows 安装包”的要求构建并验收）。
- 验收对象：把上面的**新 ZIP**解压到独立目录，直接运行解压出的 `qt-library-management.exe --demo --database <全新验收库>`；桌面真实整窗截图 1382×872。
- 初始界面：演示管理员 `demo-admin` 登录后进入“图书管理 → 借还办理”；读者下拉为“演示读者甲（demo-reader-a）”，未还列表只有记录 1 `DEMO-001`。搜索 `CLASSIC-026` 唯一命中《老人与海（The Old Man and the Sea）》，馆藏 15 / 可借 15。见 [管理员借还办理初始页](images/admin-circulation-bcbad2d.png)。
- 实际代借：选中 `CLASSIC-026` 并点击“借出所选图书”。界面即时显示“已办理借出，库存与借阅记录已更新。”，可借数 **15→14**，未还列表新增记录 **4**：`CLASSIC-026`《老人与海（The Old Man and the Sea）》、读者“演示读者甲”、借出时间 `2026-12-26T11:17:29`。见 [管理员代借后的界面](images/admin-circulation-borrowed-bcbad2d.png)。
- 代借后的 SQLite 核对：`books` 中 `CLASSIC-026`（id 44）`total_count=15`、`available_count=14`；`loans` 新增 id 4，`book_id=44`、`reader_id=2`（`demo-reader-a`）、`borrowed_at=2026-12-26T03:17:29Z`、`due_at=2027-01-25T03:17:29Z`（恰为借出后 30 天）、`returned_at=NULL`、`operator_id=1`、`return_operator_id=NULL`、`borrowed_by=1`、`returned_by=NULL`。用户 id 1 为 `demo-admin`。
- 实际代还：在新包未还列表选中记录 4，点击“归还所选记录”，在独立确认框“确定为所选借阅记录办理归还吗？”选择 `Yes`。界面显示“已办理归还，库存与借阅记录已更新。”，可借数 **14→15**，记录 4 从未还列表移除，只余原演示记录 1。见 [管理员代还后的界面](images/admin-circulation-returned-bcbad2d.png)。
- 代还后的 SQLite 核对：`CLASSIC-026` 的 `available_count` 恢复为 15，`total_count` 保持 15；借阅记录 4 的 `borrowed_at` 保持 `2026-12-26T03:17:29Z`，`returned_at=2026-12-26T03:18:33Z`（本地 11:18:33），`operator_id=1`、`return_operator_id=1`、`borrowed_by=1`、`returned_by=1`。未还记录只余演示数据原有的记录 1（`DEMO-001`）和记录 2（`DEMO-002`）。
- 结论：最新交付包中管理员代借、代还的按钮、确认框、库存刷新、未还列表刷新都实际生效，管理员代办审计字段和通用经办字段均写入 SQLite；库存扣减与恢复一致。该真实验收聚焦本次新增的管理员借还链路；读者端全流程的旧包真实验收仍按历史记录引用，本轮回归证据为 9/9 CTest。

## 5. 历史交付记录（不代表最新包）

### 5.1 2026-12-21 收口：`93860a8`

- 应用测试对象：`93860a86ff2e1d1811b3afb68460d6f39465ad9f`，当时只补文档、截图和提交资料。
- 标准构建为 Windows 11 + Qt 6.9.3 Release，CTest **7/7**、67 条 Qt Test 记录（含钩子）通过：`catalog_service` 18、`catalog_ui` 13、`accounts` 6、`library_integration` 3、`reader` 19、`demo_catalog` 4、`circulation_rollback` 4；合计 CTest 用时 2.87 s。
- 旧 Windows 包 28,639,829 字节，SHA256 `048505BBC72918E463D60C3420C8B9028B2EA5EF874219956466166719FD22AA`；旧 EXE SHA256 `58B0F3F66B76D4D7B742052EA32720BA55654EFB149E2C9601B9CF703DDB3A7C`。旧隔离烟雾为演示库 36,864 字节、正常库 28,672 字节。
- 旧包上的读者端验收于 2026-12-21 23:39–23:48 完成，逐步操作和截图完整保留在 [2 号模块测试记录第 9–10 节](test-report-2.md)。其中 `reader-*.png` 九张图是旧包证据，**不是** `bcbad2d` 新包的截图。

### 5.2 作者阶段与计划报告

- [1 号模块测试记录](test-report-1.md) 第 10 节的管理员借还办理是 2026-12-25 作者阶段 Qt 6.12.0 记录，原图 `images/admin-circulation.png` 保留不动；合并后标准构建、新包界面和审计结果以本页第 2、4 节为准。
- `docs/功能补全报告.docx` 是 2026-12-23 V1.1、基线 `3f86dca` 的补全计划，保留原报告的历史口径；实际合入与验证状态以本页为准。

## 6. 尚待人工完成的范围

- “第二台电脑人工验收”7 项仍需在另一台干净的实体 Windows 10/11 x64 电脑上逐项勾选；本机隔离启动和本机真实界面验收不能替代该步骤，issue #9 保持打开直到记录补齐。
- 续借、预约、并发压力测试以及尚未自动化覆盖的个别交互属于已知边界，详见各模块报告的“已知限制”，本记录不将其声称为已完成或已自动验证。
- 本轮只重建并验证最新 `main` 的提交资料；课堂演示、最终提交状态确认以及第二台电脑验收仍由人工完成。
