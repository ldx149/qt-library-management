# 1 号模块测试记录

日期：2026-12-21　|　分支：`feature/1-catalog-stats`（已 rebase 到含 PR #10 千册数据的基线）　|　模块：`src/catalog/`

> 本文第 1–6 节保留作者开发环境（Qt 6.12.0）中的原始返工验收记录；其中“最终回归”是 2026-12-21 `93860a8` 的历史 7 组结果。最新应用集成基线 `8c6ca49` 在 Windows 11 + Qt 6.9.3 Release 重建后为 10 组 CTest、93 条 Qt Test 记录全部通过，`catalog_service` 18 条、`catalog_ui` 13 条记录保持通过，并新增学号演示账号迁移回归。`bcbad2d` 管理员代办验收、`2a9969e` 注册链路与四账号登录均为各轮历史证据；当前最终包用真实桌面逐一核对张永昌、廖达雄两位管理员和洪祥、梁健飞两位读者，详见 [最终测试记录](final-test-record.md)。

## 1. 环境

| 项目 | 版本 / 路径 |
| --- | --- |
| 系统 | Windows 10/11 x64 |
| Qt | 6.12.0 `mingw_64`，`C:\Qt\6.12.0\mingw_64` |
| 编译器 | MinGW GCC 13.1.0（`C:\Qt\Tools\mingw1310_64`） |
| 构建 | CMake 3.30.5 + Ninja；另有 `tools/build-local.ps1` 直连 g++ 方案 |
| 数据库 | SQLite（Qt `QSQLITE` 驱动，随 Qt 安装） |
| 测试框架 | Qt Test 6.12.0 |

## 2. 构建与运行

推荐方式（普通 PowerShell）：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build build
ctest --test-dir build --output-on-failure
```

在 DSH 沙箱终端里，CMake 的 `try_compile` 子进程会卡在 ABI 检测，因此本次验收使用直连脚本：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\build-local.ps1 -Run
.\build-local\catalog_demo.exe            # 本地演示窗口
.\build-local\catalog_demo.exe --screenshot out.png --tab 1
```

脚本产物在 `build-local/`，数据库文件在 `.test-work/`，均不入库。

## 3. 结果汇总

```
18 passed, 0 failed   (tst_catalog      书目服务与库存规则)
13 passed, 0 failed   (tst_catalog_ui   界面装配、统计、长文本与真实千册数据)
```

合计 27 个业务用例 + 4 个生命周期钩子，全部通过。测试与演示脚本直接加载 3 号维护的
正式建表脚本 `db/schema.sql`（含触发器）与 `db/demo-data.sql`（千册演示库）。

## 4. 服务层用例（`tests/tst_catalog.cpp`）

| 用例 | 验证点 | 结果 |
| --- | --- | --- |
| `addBookMakesItSearchable` | 新增后总量 = 可借量，读者可查到 | 通过 |
| `addBookRejectsDuplicateCodeIgnoringCase` | `B-2001` 与 `b-2001` 视为重复，提示可见 | 通过 |
| `addBookRequiresAdmin` | 读者 / 无效会话被拒绝（`PermissionDenied` / `NotAuthenticated`） | 通过 |
| `addBookValidatesFields` | 空书名、空编号、总量 0 被拒绝且不落库 | 通过 |
| `searchMatchesTitleAuthorAndCode` | 书名 / 作者 / 编号三路匹配，空关键字返回全部 | 通过 |
| `searchEscapesLikeWildcards` | `%`、`_` 按字面量匹配，不会误命中 | 通过 |
| `readerCannotSeeInactiveBooks` | 下架后读者查询、按 id 取书均不可见 | 通过 |
| `adminCanListInactiveBooks` | 管理员勾选"显示已下架"可看到，状态正确 | 通过 |
| `editingProfileKeepsStock` | 改书名 / 作者不影响库存 | 通过 |
| `raisingTotalKeepsBorrowedCount` | 总量 2→5 时已借 1 不变，可借 1→4；再降到 1 后可借 0 | 通过 |
| `totalBelowBorrowedIsRejected` | 已借 1 册时把总量改成 0 被拒绝，数据未变 | 通过 |
| `deactivateBlockedWhileLoanOpen` | 有未归还记录时下架返回 `HasActiveLoans` | 通过 |
| `deactivateAfterReturnKeepsHistory` | 归还后可下架，`loans` 行仍在，管理员仍可查到该书 | 通过 |
| `reactivateMakesBookVisibleAgain` | 恢复上架后读者重新可查 | 通过 |
| `failedInsertRollsBack` | 用触发器注入写入失败，返回 `DatabaseError` 且无脏数据 | 通过 |
| `invalidSessionIsRejected` | 有 id 无角色视为未登录 | 通过 |

## 5. 界面用例（`tests/tst_catalog_ui.cpp`）

| 用例 | 验证点 | 结果 |
| --- | --- | --- |
| `pageListsBooksWithStock` | 7 列齐全，馆藏 / 可借 / 借出 / 状态与库一致，默认隐藏已下架 | 通过 |
| `searchFiltersRows` | 搜索命中 1 行；无结果显示 0 行；清空恢复 | 通过 |
| `inactiveBooksHiddenUntilToggled` | 勾选后多出下架书目且状态为"已下架" | 通过 |
| `selectionDrivesButtons` | 未选中时三个按钮禁用；选中在架 / 下架行时按钮状态正确 | 通过 |
| `loanPageRendersRecords` | 借阅记录 5 列渲染，未归还显示"—"，汇总数字正确 | 通过 |
| `statsLabelReflectsFilters` | 统计标签显示种数 / 册数并标明是否受筛选影响：勾选已下架后变为 3 种 6 册，关键字筛选后变为 1 种 3 册 | 通过 |
| `thousandCopyDatasetShows68Kinds1000Copies` | 合成 68 种 / 1,000 册边界用例（含 3 种下架）显示"68 种书目 / 1,000 册馆藏 / 未受筛选影响" | 通过 |
| `realDemoCatalogShowsThousandCopyStats` | 加载真实 `db/demo-data.sql`：默认 67 种 / 999 册且受筛选影响；勾选下架后 68 种 / 1,000 册且未受筛选影响；关键字"金庸"为 15 种 / 240 册；清空与来回切换统计正确；真实双语长标题 tooltip 完整 | 通过 |
| `longTextExposesFullContentInTooltip` | 长书名、长作者、编号的 tooltip 为完整内容，单元格可用（不验证双击编辑行为） | 通过 |
| `loanPageExposesFullContentInTooltip` | 借阅记录中的长编号、长书名、读者名在 tooltip 中可查看完整内容 | 通过 |
| `loanPageShowsFailureMessage` | 接口失败时清空表格并显示业务提示 | 通过 |

## 6. 真实千册数据界面验收

验收日期：2026-12-21；环境：Windows 11 x64、Qt 6.12.0 `mingw_64`、MinGW GCC 13.1.0、CMake 3.30.5 + Ninja；
基线：PR #10 千册数据（`3be8d8a`）；验收代码提交：`f337f97`。

步骤与结果（真实联调程序 `qt_library_management.exe --demo --database .test-work/app-demo.sqlite3`，
用 `demo-admin / Admin123` 登录）：

| 步骤 | 预期 | 实际 |
| --- | --- | --- |
| 进入「图书管理」，默认不勾选“显示已下架”、关键字为空 | 在架范围 67 种 / 999 册，统计受筛选影响 | `在架书目（不含已下架）：67 种书目，999 册馆藏 · 统计受筛选影响` |
| 勾选“显示已下架” | 68 种 / 1,000 册，统计未受筛选影响 | `全馆（含已下架）：68 种书目，1,000 册馆藏 · 统计未受筛选影响` |
| 关键字输入“金庸”并搜索 | 15 种 / 240 册，统计受筛选影响 | `当前筛选结果（关键字）：15 种书目，240 册馆藏 · 统计受筛选影响` |
| 清空关键字 | 回到 68 种 / 1,000 册（勾选状态） | 通过（由 `realDemoCatalogShowsThousandCopyStats` 覆盖） |
| 取消勾选 | 回到 67 种 / 999 册 | 通过（同上） |

真实程序截图（Aero 窗口截图，整机 2070×1260 视图）：

默认（67 种 / 999 册）：

![真实程序-默认](images/catalog-app-default.png)

勾选“显示已下架”（68 种 / 1,000 册）：

![真实程序-含已下架](images/catalog-app.png)

关键字“金庸”（15 种 / 240 册）：

![真实程序-关键字筛选](images/catalog-app-filter.png)

1 号独立演示程序截图（同一 `db/demo-data.sql`，`catalog_demo --demo-data db/demo-data.sql --show-inactive`）：

![演示程序-含已下架](images/catalog.png)

全馆借阅记录页（数据来自 `ILoanQuery` 契约）：

![全馆借阅记录页](images/loans.png)

说明：`catalog.png` / `loans.png` 为 1 号独立演示程序渲染；`catalog-app*.png` 为真实联调程序
`qt_library_management.exe` 在千册演示库上的窗口截图。

## 7. 对应验收标准

| 规划中的验收点 | 覆盖用例 |
| --- | --- |
| 新增后可查询 | `addBookMakesItSearchable`、`pageListsBooksWithStock` |
| 重复编号有提示 | `addBookRejectsDuplicateCodeIgnoringCase` |
| 库存调整符合规则 | `raisingTotalKeepsBorrowedCount`、`totalBelowBorrowedIsRejected` |
| 下架后读者查不到该书 | `readerCannotSeeInactiveBooks`、`inactiveBooksHiddenUntilToggled` |
| 历史借阅仍可查 | `deactivateAfterReturnKeepsHistory` |

## 8. 已知限制

1. 已改用 3 号的正式 `db/schema.sql`：测试与演示脚本内置语句切分器，能完整执行其中的触发器。
   千册演示库（#10）已合入并完成真实数据验收（见第 6 节）。
2. 会话类型已采用 4 号的 `src/common/session.h`（含 `username` 字段）；错误码枚举仍为共享草案。
3. 正式程序的借阅页通过 3 号的 `CirculationService` 提供数据；仅 1 号独立演示程序仍使用
   `DemoTemporaryLoanQuery` 替身。
4. 暂无分页、排序切换、批量导入导出；书目列表按书名排序，中文按码位排序，
   未做拼音排序。长文本通过悬停 tooltip 查看完整内容，未做独立详情窗口；双击编辑对话框的行为
   目前只有代码路径验证（`onRowActivated`），自动化用例未覆盖，本报告不声称已自动验证。
5. 未做并发压力测试；库存并发只依赖条件 `UPDATE` 与事务保护。
6. 界面文案是硬编码中文，未接 Qt 翻译文件。
7. 作者阶段在开发沙箱中运行时，`library_integration` / `demo_catalog` 曾因新建临时目录的 ACL 限制失败
   （`QTemporaryDir` 创建后 SQLite 无法写入），其余 4 组通过。收口时最终 `main` `93860a8` 已在完整
   Windows + Qt 6.9.3 环境用标准 CMake + Ninja 重新构建并运行全部 CTest，7/7 全部通过，
   `catalog_service`、`catalog_ui`、`accounts`、`library_integration`、`reader`、`demo_catalog`、
   `circulation_rollback` 均无失败，详见 [最终测试记录](final-test-record.md)。上列沙箱限制只属于作者阶段环境，不代表最终集成状态。

## 9. Issue #7 验收对照

| Issue 要求 | 实现 / 证据 |
| --- | --- |
| 明确显示书目种数与馆藏册数，并标明是否受筛选影响 | 图书管理页顶部 `statsLabel`，四段文案（范围 · 种数 · 册数 · 筛选影响），含已下架且无关键字时为"全馆 · N 种 · M 册 · 统计未受筛选影响"；真实程序验收见第 6 节 |
| 包含下架书目时千册库显示 68 种、1,000 册 | `realDemoCatalogShowsThousandCopyStats` 用例；真实程序截图 `docs/images/catalog-app.png` |
| 长书名 / 作者 / 借阅编号可查看完整内容 | 所有书名、作者、编号单元格 tooltip 为完整文本；借阅记录编号、书名、读者、时间均有 tooltip；`realDemoCatalogShowsThousandCopyStats` 断言真实双语长标题 tooltip |
| 重复编号、总量低于已借、有未还记录下架均有明确反馈 | 服务层用例 `addBookRejectsDuplicateCodeIgnoringCase`、`totalBelowBorrowedIsRejected`、`deactivateBlockedWhileLoanOpen`；界面状态栏 + 弹窗 |
| 下架后历史借阅仍可查 | `deactivateAfterReturnKeepsHistory`（loans 行保留、管理员仍可取书）；借阅页数据源为 `listLoans` |

## 10. 第三轮补全 A：管理员借还办理（2026-12-25）

对应《功能补全报告》A 项：管理员端新增“借还办理”工作区（与只读借阅记录并列），代读者借出与归还，
并在 `loans` 中记录经办人 `borrowed_by` / `returned_by`；旧库打开时自动补列。

新增/修改：

- `src/circulation/circulation_service.*`：新增 `adminBorrowBook(admin, readerId, bookId)`、
  `adminReturnBook(admin, loanId)`；读者自助接口保持原语义，借还时写入经办人。
- `src/catalog/admin_circulation_page.*`：管理员借还办理页（读者下拉、图书搜索、借出、未还记录、
  全部未还记录勾选、归还确认）；读者列表经 `ReaderChoice` 适配器由 4 号 `ReaderAccountService` 提供。
- `src/app/main_window.cpp`：管理员导航增加“借还办理”页签与快捷入口，切换页面时刷新（该轮快捷入口属于历史实现；`17fc93c` 已删除与主标签栏重复的顶部和底部入口）。
- `db/schema.sql` + `src/app/library_database.cpp`：`loans.borrowed_by/returned_by` 字段与旧库迁移。
- `tests/circulation/tst_admin_circulation.cpp`：新增 4 个用例。

用例：

| 用例 | 验证点 | 结果 |
| --- | --- | --- |
| `adminCanBorrowAndReturnForReader` | 管理员为读者代借扣库存、`borrowed_by=管理员`；读者可见记录；代还恢复库存、`returned_by=管理员`；重复归还被拒 | 通过 |
| `readerCannotUseAdminApi` | 读者调用 `adminBorrowBook` / `adminReturnBook` 返回 `PermissionDenied` | 通过 |
| `rejectsInvalidTargets` | 停用读者、非读者目标、不存在读者/图书、下架图书、同读者重复在借均被拒 | 通过 |
| `pageBorrowsAndRefreshes` | 页面只列启用读者；搜索并借出后图书可借量 16→15、未还记录 +1、状态提示“借出” | 通过 |

真实程序截图（`--demo` 千册库，`demo-admin` 登录后进入“借还办理”）：

![管理员借还办理](images/admin-circulation.png)

本机结果（Windows 11 x64、Qt 6.12.0 mingw_64、MinGW GCC 13.1.0、CMake 3.30.5 + Ninja）：
`tst_admin_circulation` 全部通过；CTest 中 `catalog_service`、`catalog_ui`、`accounts`、`reader`、
`circulation_rollback`、`admin_circulation` 通过，`library_integration` / `demo_catalog` 因开发沙箱临时目录
ACL 限制失败（与代码无关，见第 8 节第 7 条）。

后续交付说明（2026-12-26）：上面的第 10 节和 `images/admin-circulation.png` 是作者阶段 Qt 6.12.0 的原始记录，保留不改。该页面与三号分支合并到 `main` `bcbad2d` 后，已在当时 Windows 11 + Qt 6.9.3 Release 包用真实桌面核对管理员代借、代还、库存/列表刷新、SQLite 到期与审计字段并留存三张整窗截图。随后四号账号扩展合入 `2a9969e`；当前 `8c6ca49` 将默认演示身份改为四个学号账号并保留全部既有功能，重新构建为 CTest 10/10、93 条 Qt Test 记录通过。`8c6ca49` 最终 ZIP 的真实桌面验收、迁移回归和全部证据见 [当前最终测试记录](final-test-record.md)；`bcbad2d` 与 `2a9969e` 的界面记录已分别归档于该页历史索引与 [2a9969e 归档报告](final-test-record-2a9969e.md)。
