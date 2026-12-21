# 最终测试记录（2026-12-21 收口）

本记录汇总最终 `main` 上的标准构建、完整 CTest、各模块测试报告以及最终交付包的真实界面验收。测试对象为最终合并提交 `93860a86ff2e1d1811b3afb68460d6f39465ad9f`；本次收口只补充文档、截图和提交资料，不改业务代码。

## 1. 最终验证环境

| 项目 | 版本 / 说明 |
| --- | --- |
| 系统 | Windows 11 Home China x64，10.0.26300 |
| Qt | 6.9.3 `mingw_64`，`C:\Qt\6.9.3\mingw_64` |
| 编译器 | MinGW GCC 13.1.0，`C:\Qt\Tools\mingw1310_64` |
| 构建 | CMake 4.3.1-msvc1 + Ninja 1.13.2，Release |
| 测试 | Qt Test 6.9.3，CTest 全量运行 |
| 命令行 | Windows PowerShell 5.1.26100.10248 |
| 数据库 | SQLite，Qt `QSQLITE` 驱动 |

各模块报告中若出现 Qt 6.12.0、CMake 3.30.5 等，是作者阶段在各自开发环境完成返工时的记录；最终合并结果的回归以本页第 2、3 节和交付包验收为准。

## 2. 标准构建与完整 CTest

从最终 `main` 的 Release 构建目录执行：

```powershell
cmake --build build
ctest --test-dir build --output-on-failure -V
```

最终 `main` 共 7 组测试，全部通过，0 失败：

| CTest 组 | 范围 | 结果 | Qt Test Totals | CTest 用时 |
| --- | --- | --- | --- | --- |
| `catalog_service` | 馆藏书目、搜索、库存规则 | Passed | 18 passed, 0 failed | 0.60 s |
| `catalog_ui` | 馆藏界面、统计与真实千册数据 | Passed | 13 passed, 0 failed | 1.02 s |
| `accounts` | 登录、密码哈希、角色与读者管理 | Passed | 6 passed, 0 failed | 0.10 s |
| `library_integration` | 账号、馆藏与借还联调 | Passed | 3 passed, 0 failed | 0.18 s |
| `reader` | 读者端检索、借还与界面刷新 | Passed | 19 passed, 0 failed | 0.65 s |
| `demo_catalog` | 千册演示数据、双语检索与持久化 | Passed | 4 passed, 0 failed | 0.22 s |
| `circulation_rollback` | 借书、还书事务回滚 | Passed | 4 passed, 0 failed | 0.08 s |

CTest 汇总输出：

```text
100% tests passed, 0 tests failed out of 7
Total Test time (real) = 2.87 sec
```

上表 Qt Test `Totals` 合计 67 passed，包含 `initTestCase` / `cleanupTestCase` 等生命周期记录，不等同于 67 个业务场景。例如 `reader` 的 19 条记录中有 2 个钩子、17 个业务用例；馆藏两组共 31 条记录中有 4 个钩子、27 个业务用例。业务断言见各模块报告的用例表。

## 3. 模块报告与截图

| 模块 | 最终测试结果 | 报告与证据 |
| --- | --- | --- |
| 1 号：管理员馆藏与借阅记录 | `catalog_service`、`catalog_ui` 均通过；27 个业务用例 + 4 个生命周期钩子 | [1 号模块测试记录](test-report-1.md)；真实千册统计截图见 [默认在架统计](images/catalog-app-default.png)、[含已下架 68 种/1,000 册](images/catalog-app.png)、[关键字筛选 15 种/240 册](images/catalog-app-filter.png) |
| 2 号：读者查询、借还与我的借阅 | `reader` 通过；17 个业务用例 + 2 个钩子，并使用最终交付包完成真实数据与借还全流程验收 | [2 号模块测试记录](test-report-2.md)；6 张由最终交付包截取的整窗图见该报告第 10 节 |
| 3 号：SQLite 与借还一致性 | `demo_catalog`、`circulation_rollback`、`library_integration` 均通过 | [数据库与借还模块验收记录](database-test-report.md) |
| 4 号：账号、登录与读者管理 | `accounts` 通过；Windows 打包、隔离启动、初始管理员流程通过 | [账号接口](accounts-interface.md)、[Windows 打包与启动验收](windows-packaging.md) |

所有报告均为原生 Markdown，图片使用仓库相对路径引用，可随最终提交资料一起携带。

## 4. 最终交付包与真实界面验收

- 构建来源：最终 `main` `93860a8`，Qt 6.9.3，Release，Windows x64。
- 交付压缩包：`qt-library-management-windows.zip`，28,639,829 字节，SHA256 `048505BBC72918E463D60C3420C8B9028B2EA5EF874219956466166719FD22AA`。
- 标准构建、`windeployqt`、独立临时目录精简 `PATH` 烟雾测试与打包均通过：演示模式打开“登录 - 图书管理系统”并创建 36,864 字节演示库；正常模式显示“创建初始管理员”，完成初始管理员创建与登录，并创建 28,672 字节正常库。详见 [Windows 打包与启动验收](windows-packaging.md)。
- 2026-12-21 23:39–23:48（Asia/Shanghai），在 Windows 11 桌面上直接运行最终提交资料中的解压版 `qt-library-management.exe --demo --database <全新验收库>`，由 DeepSeek Harness（AI 助手按收口要求操作）完成读者端验收。解压版 EXE 与最终 `main` 构建产物的 SHA256 一致（`58B0F3F66B76D4D7B742052EA32720BA55654EFB149E2C9601B9CF703DDB3A7C`）。
- 真实验收覆盖：中英文书名、中英文作者四次检索同一本书；无结果提示；无库存禁用；已借图书重复借阅被拒且库存不变；成功借出后库存 15→14、“我的借阅”同步；归还后库存 14→15、记录显示已归还且借出时间保留；已归还记录不能二次归还；切换读者乙后只看到自己的记录。逐项实际结果、数据库核对值与截图见 [2 号模块测试记录第 9 节](test-report-2.md)。
- 原有两张离屏读者截图已由最终交付包的真实整窗截屏替换；新增截图也保持标题栏、背景、控件完整，不再透底或错位。

## 5. 尚待人工完成的范围

- Windows 打包报告中的“第二台电脑人工验收”7 项仍需在另一台干净的实体 Windows 10/11 x64 电脑上逐项勾选；本机隔离启动和本机真实界面验收不能替代该步骤，issue #9 保持打开直到记录补齐。
- 续借、预约、并发压力测试以及尚未自动化覆盖的个别交互属于已知边界，详见各模块报告的“已知限制”，本记录不将其声称为已完成或已自动验证。
