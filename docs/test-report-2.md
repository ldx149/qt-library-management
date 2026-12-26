# 2 号模块测试记录

日期：2026-12-21　|　模块：`src/reader/`　|　最终收口基线：`main` `93860a8`

> 历史口径（2026-12-21）：本文的构建结果与读者端真实交付包验收属于 `93860a8`。最新应用集成基线 `8c6ca49` 已重建并通过 10 组 CTest、93 条 Qt Test 记录，`reader` 19 条记录全部通过；最终 ZIP 的真实桌面验收逐一确认了洪祥（`25334044`）和梁健飞（`25334063`）两位读者用学号登录后的姓名与读者服务分流，并核对初始两笔未还、一笔已还历史迁移后的读者归属。`bcbad2d` 管理员借还、`2a9969e` 注册链路保留为历史，统一记录见 [最终测试记录](final-test-record.md)。

## 0. 读者端展示优化增补

基线：`main` `c251091`。本轮按《图书管理系统展示优化清单》完成读者端展示优化：

- 图书查询进入页面即默认展示在架图书，不再要求先输入关键字。
- 新增“全部分类 / 武侠 / 世界名著 / 科幻文学 / 文学 / 历史”分类筛选、“仅看可借”筛选，并可与关键字组合。
- 查询结果按每页 10 条分页，保留列排序、重置、无结果提示和借阅按钮禁用规则。
- 书目模型新增分类字段；读者服务适配器从 `books/categories` 读取分类。
- 我的借阅新增应还时间、剩余天数、超期天数；“当前超期”记录整行红色高亮，已归还记录保持灰色。
- 我的借阅顶部显示“当前在借 / 当前超期 / 总记录”，筛选增加“仅超期”，默认按超期、未还、已还顺序排列。
- 借阅成功与归还成功提示补充“已加入我的借阅”“可借库存已恢复”等下一步信息。
- 演示数据新增 5 个业务分类并写入既有千册书目；旧演示库以原 `category_id = 1` 的记录为限做幂等补充分类，不覆盖手工分类。

本轮在 Qt 6.12.0 + MinGW GCC 13.1.0 下执行完整 CTest：**10/10 通过**；`tst_reader` 为 **21 passed, 0 failed**（19 个业务用例 + 2 个生命周期钩子）。

真实桌面截图：

- [默认浏览、分类/可借筛选与分页](images/reader-optimized-search.png)
- [分类下拉框打开状态：浅色候选列表，无深色系统面板](images/reader-optimized-search-filter.png)
- [应还/超期、统计栏、红色高亮与超期筛选](images/reader-optimized-loans.png)

截图使用最新学号读者账号洪祥（`25334044`）和全新演示库；为展示超期状态，在截图库中将一条未还记录的应还时间设为过去日期。

## 1. 环境与验证阶段

| 项目 | 最终收口验证（本报告主结果） | 作者返工阶段 |
| --- | --- | --- |
| 系统 | Windows 11 Home China x64，10.0.26300 | Windows 11 x64 |
| Qt | 6.9.3 `mingw_64`，`C:\Qt\6.9.3\mingw_64` | 6.12.0 `C:\Qt\6.12.0\mingw_64` |
| 编译器 | MinGW GCC 13.1.0 | MinGW GCC 13.1.0 |
| 构建 | CMake 4.3.1-msvc1 + Ninja 1.13.2，Release | 标准 CMake + Ninja，另有早期受限终端直连校验 |
| 测试框架 | Qt Test 6.9.3，CTest | Qt Test 6.12.0 |
| 代码 | 最终 `main` `93860a86ff2e1d1811b3afb68460d6f39465ad9f` | `feature/reader-rework`，合并 PR #10 后的工作树 |

合并 #10 后，演示库为 68 种书、1,000 册（其中下架 `DEMO-003` 1 册，在架 67 种、999 册）。最终 `main` 上的完整测试见 [最终测试记录](final-test-record.md)。

## 2. 构建与运行

最终 `main` 使用标准 CMake + Ninja 构建，并在完整 Qt 环境中运行 CTest：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.9.3/mingw_64
cmake --build build
ctest --test-dir build --output-on-failure -V -R reader
```

本轮展示优化后同时运行了 10 组全量测试。其中读者端输出：

```text
6/10 Test #6: reader ...........................   Passed 0.91 sec
Totals: 21 passed, 0 failed, 0 skipped, 0 blacklisted
```

较早返工阶段在 Qt 6.9.3 下的 `19 passed` 与 `7/7` 结果保留为历史证据；本轮 Qt 6.12.0 标准 CMake + CTest 结果以 `21 passed` 和 `10/10` 为准。

## 3. 结果汇总

```text
Qt Test Totals: 21 passed, 0 failed, 0 skipped, 0 blacklisted
CTest: reader Passed；全量 10/10 通过
```

21 条 Qt Test 记录含 `initTestCase` / `cleanupTestCase` 两个钩子，业务用例 19 个：

- 服务层 12 例：检索 5 例 + 借还异常 7 例；
- 界面层 7 例：默认浏览、分类/可借/分页、按钮状态、两页刷新、应还超期与统计。

## 4. 服务层用例（`tests/tst_reader.cpp`）

| 用例 | 验证点 | 结果 |
| --- | --- | --- |
| `searchesChineseTitleAndAuthor` | 中文书名"星港"、中文作者"顾小舟"命中 DEMO-001，馆藏 2 / 可借 1 | 通过 |
| `searchesEnglishTitleAndAuthorIgnoringCase` | 自建唯一英文书目 `ENG-001`《The Quiet Orchard》/ `Mirabel Thornton`（与 `db/demo-data.sql` 无重名），`Quiet Orchard`、`thornton`、`THORNTON` 均精确命中 1 条 | 通过 |
| `searchesByCodeIgnoringCase` | `DEMO-001` 与 `demo-001` 均命中 | 通过 |
| `emptyResultIsOk` | 搜不存在的书名：`ok == true` 且列表为空 | 通过 |
| `hidesInactiveBooks` | 已下架 DEMO-003 搜不到；空关键字结果数等于同库在架计数（含千册数据为 67 种，且独立断言 `>= 67`），含 DEMO-001/DEMO-002、不含 DEMO-003 | 通过 |
| `borrowRejectsNoStock` | DEMO-002 可借 0 时借书被拒绝，错误码 `NoStock` | 通过 |
| `borrowRejectsDuplicateBorrow` | 读者甲已借 DEMO-001，重复借返回 `AlreadyBorrowed` | 通过 |
| `borrowRejectsInactiveBook` | 借已下架图书被拒绝（`BookInactive` 或 `NotFound`） | 通过 |
| `returnRejectsAlreadyReturned` | 同一记录还两次，第二次返回 `AlreadyReturned` | 通过 |
| `returnRejectsForeignLoan` | 读者甲归还读者乙的借阅记录被拒绝，错误码 `NotOwner` | 通过 |
| `disabledReaderIsRejected` | 停用读者借书被拒绝（`AccountInactive` 或 `NoPermission`） | 通过 |
| `invalidSessionIsRejected` | 空会话调用 search / borrow / listLoans 均被拒绝，错误码 `NoPermission` | 通过 |

## 5. 界面层用例

| 用例 | 验证点 | 结果 |
| --- | --- | --- |
| `defaultBrowseShowsActiveBooksByPage` | 不输入关键字：默认展示 10 条在架图书，状态显示在架总数，分页为第 1 页且“下一页”可用 | 通过 |
| `searchSupportsCategoryAvailabilityAndPaging` | “武侠”15 条分 2 页；分类与“仅看可借”组合；关键字与分类组合；重置与无结果提示 | 通过 |
| `noStockRowDisablesBorrowButton` | 选中可借为 0 的行后"借阅选中图书"禁用 | 通过 |
| `borrowRefreshesBothPages` | 借出后查书页可借 2→1，我的借阅多出一条"未归还" | 通过 |
| `returnUpdatesStatusAndRestoresStock` | 归还后状态变为"已归还"、按钮禁用、查书页可借恢复 1 | 通过 |
| `failureIsReportedAndStockStillRefreshes` | 绕过界面把库存改为 0 后点借阅：捕获"借阅失败"提示、`QSignalSpy` 计数 1、界面可借变为 0、按钮禁用 | 通过 |
| `loanTermsSummaryAndOverdueFilter` | 固定正常在借、确定超期、历史已归还三条记录；统计栏、应还时间、超期文字、红色高亮、默认排序和“仅超期”筛选 | 通过 |

## 6. 验收标准对照

| 验收点 | 覆盖方式 |
| --- | --- |
| 中文和英文分别搜索同一本书，并用作者中英文名检索 | 自动化覆盖中文检索与唯一英文书目的书名/作者检索；最终千册真实数据四种输入的人工实测见第 9 节 |
| 核对馆藏量、可借量和借还状态 | 检索用例 + `borrowRefreshesBothPages`、`returnUpdatesStatusAndRestoresStock` + 第 9 节真实数据核对 |
| 无结果有提示 | `emptyResultIsOk`、`searchSupportsCategoryAvailabilityAndPaging` + 第 9 节真实数据无结果验证 |
| 无库存提示与按钮状态 | `borrowRejectsNoStock`、`noStockRowDisablesBorrowButton` + 第 9 节 DEMO-002 界面验证 |
| 重复借同一本书被拒 | `borrowRejectsDuplicateBorrow` + 第 9 节读者甲重复借 DEMO-001 的弹窗与库存核对 |
| 重复归还被拒 | `returnRejectsAlreadyReturned` + 第 9 节已归还记录禁用按钮 |
| 借还成功后两页显示同步更新 | `borrowRefreshesBothPages`、`returnUpdatesStatusAndRestoresStock` + 第 9 节借出、归还后的界面与 SQLite 核对 |
| 两个演示读者的「我的借阅」互相隔离 | `returnRejectsForeignLoan` + 第 9 节切到读者乙核对仅显示其本人记录 |
| 操作失败有反馈且库存回到真实值 | `failureIsReportedAndStockStillRefreshes` + 第 9 节重复借失败后库存保持 2 / 1 |

## 7. 关键设计说明

1. **失败提示可测**：`src/reader/uinotifier.*` 把 `QMessageBox` 收口到可注入的 `readerui::reportFailure`；未注入时行为不变，测试注入记录器后不会阻塞模态循环。
2. **检索测试不绑死偶合数据**：自建书目使用演示库中不存在的唯一英文书名和作者，千册数据调整也不会误报；断言仍严格校验"精确命中 1 条且编号正确"。
3. **在架数量从同一测试库独立读取**：`hidesInactiveBooks` 用 SQL 查在架计数作为期望，并保留 `>= 67` 与已知代码（DEMO-001/002 在、DEMO-003 不在）的独立断言，避免测试自证。
4. **"失败也刷新"被锁定**：`failureIsReportedAndStockStillRefreshes` 用 `QSignalSpy` 断言 `libraryDataChanged` 确实发射，界面随后显示真实库存 0。

## 8. 已知限制

1. 首版范围外：续借、预约、并发压力测试。
2. 第二台干净实体电脑上的 Windows 打包验收尚未完成，本机真实交付包验收和本机隔离烟雾测试不能替代该步骤，详见 [Windows 打包与启动验收](windows-packaging.md)。
3. 自动化套件没有覆盖所有界面交互；本报告将自动化结果与第 9 节人工实测分开记录，不用离屏渲染或单元测试代替真实窗口验收。

## 9. 最终 main 真实交付包验收记录

### 9.1 验收信息

- 日期与时间：2026-12-21 23:39–23:48（Asia/Shanghai）。
- 验收人 / 执行人：DeepSeek Harness（AI 助手按用户"收口"要求直接操作最终交付包）。
- 系统与环境：Windows 11 Home China x64，10.0.26300；最终交付压缩包内的 Qt 6.9.3 Release 运行目录。
- 验收对象：`qt-library-management-windows.zip`（最终 `main` `93860a8` 构建，28,639,829 字节，SHA256 `048505BBC72918E463D60C3420C8B9028B2EA5EF874219956466166719FD22AA`）。解压后的 `qt-library-management.exe` 与最终 `main` 构建产物哈希一致。
- 启动方式：`qt-library-management.exe --demo --database <全新验收库 reader-acceptance.sqlite3>`。全新演示库初始化为 68 种书、36,864 字节 SQLite 文件；证据文件未提交到仓库。
- 说明：新库初始已有两笔未还借阅：读者甲（`demo-reader-a`）借出 `DEMO-001`（馆藏 2 / 可借 1），读者乙（`demo-reader-b`）借出 `DEMO-002`（馆藏 1 / 可借 0）；另有读者甲的已归还历史。因此成功借还流程使用读者甲新借 `CLASSIC-026`，重复借阅拒绝使用读者甲已借的 `DEMO-001`。

### 9.2 逐项实测结果

| 验收项 | 操作 | 实际结果 | 对应截图 |
| --- | --- | --- | --- |
| 读者登录 | 读者甲账号登录新演示库 | 主窗口右上角显示"演示读者甲 / 读者"，进入图书查询页 | 见查书截图 |
| 中文书名检索 | 关键字 `老人与海` | 命中 1 条：`CLASSIC-026`《老人与海（The Old Man and the Sea）》，欧内斯特·海明威（Ernest Hemingway），馆藏 15 / 可借 15，状态栏"共 1 条结果，其中 1 本可借" | [reader-search.png](images/reader-search.png) |
| 英文书名检索 | 关键字 `Old Man` | 同样命中 `CLASSIC-026`，馆藏 15 / 可借 15，共 1 条 | 四种输入均实测；仓库保留代表图 |
| 中文作者检索 | 关键字 `海明威` | 同样命中 `CLASSIC-026`，馆藏 15 / 可借 15，共 1 条 | 四种输入均实测；仓库保留代表图 |
| 英文作者检索 | 关键字 `Hemingway` | 同样命中 `CLASSIC-026`，馆藏 15 / 可借 15，共 1 条 | 四种输入均实测；仓库保留代表图 |
| 无结果 | 关键字 `zzzz-no-such-book` | 表格 0 行，状态栏"没有找到匹配的图书"，借阅按钮禁用 | [reader-search-none.png](images/reader-search-none.png) |
| 无库存 | 关键字 `DEMO-002` | 1 条：`DEMO-002`《松风拾页》/ 陆青禾，馆藏 1 / 可借 0，状态栏"共 1 条结果，其中 0 本可借"，未选中及选中时借阅按钮均禁用 | [reader-no-stock.png](images/reader-no-stock.png) |
| 重复借阅被拒 | 读者甲搜索已持有的 `DEMO-001` 并点借阅 | 行显示馆藏 2 / 可借 1；弹出标题"借阅失败"、正文"该图书已有未归还的借阅记录"；关闭后状态栏也显示该错误，可借仍为 1，数据库没有新增借阅记录 | [未归还记录已存在时的错误提示](images/reader-borrow-duplicate.png) |
| 成功借出与库存扣减 | 搜索 `CLASSIC-026`，选中唯一行并点"借阅选中图书" | 状态栏即时显示"借阅成功：《老人与海（The Old Man and the Sea）》"；界面可借从 15 变 14，按钮禁用。SQLite：`loans` 新增读者甲借 `CLASSIC-026` 的记录，借出时间 `2026-12-21T15:45:24Z`（本地 23:45:24），`returned_at` 为空；`books.available` 为 14 | 借出后的记录见 [reader-loans-borrowed.png](images/reader-loans-borrowed.png) |
| 借出后「我的借阅」同步 | 点击顶部"我的借阅" | 共 2 条未归还记录，按借出时间新在前：`CLASSIC-026`《老人与海（The Old Man and the Sea）》借出 2026-12-21 23:45 / 未归还；`DEMO-001`《星港图书馆》借出 2026-12-01 13:10 / 未归还。状态栏"共 2 条记录，其中未归还 2 本" | [reader-loans-borrowed.png](images/reader-loans-borrowed.png) |
| 成功归还与两页同步 | 选中 `CLASSIC-026` 借阅行，点"归还选中记录" | 状态栏"归还成功：《老人与海（The Old Man and the Sea）》"；该行显示"已归还 2026-12-21 23:46"，原借出时间 23:45 保留；`DEMO-001` 仍未归还；底部"共 2 条记录，其中未归还 1 本"，归还按钮禁用。SQLite：该记录 `returned_at = 2026-12-21T15:46:12Z`（本地 23:46:12），`CLASSIC-026` 可借恢复 15。切回图书查询页后同一关键字仍为 1 条，馆藏 15 / 可借 15，按钮禁用 | [reader-loans-borrowed.png](images/reader-loans-borrowed.png)、[reader-loans.png](images/reader-loans.png)、[reader-stock-restored.png](images/reader-stock-restored.png) |
| 已归还记录不能再次归还 | 在「我的借阅」点击已归还的 `CLASSIC-026` 行 | 该行不进入选中状态，归还按钮保持禁用，不能二次归还；数据库该借阅记录仍只有一条且归还时间不变。另由自动化 `returnRejectsAlreadyReturned` 在服务层验证重复归还返回 `AlreadyReturned` | 界面状态实测；仓库代表图为 reader-loans.png |
| 读者间借阅记录隔离 | 退出登录，改用读者乙 `demo-reader-b / Reader123` 登录并打开「我的借阅」 | 右上角显示"演示读者乙"；仅 1 条：`DEMO-002`《松风拾页》借出 2026-12-01 13:15 / 未归还；底部"共 1 条记录，其中未归还 1 本"；看不到读者甲的 `DEMO-001`、`CLASSIC-026` 或任何历史记录；数据库记录未因切换新增 | [reader-b-loans-isolated.png](images/reader-b-loans-isolated.png) |

### 9.3 截图口径

第 10 节图片全部来自当时 `93860a8` 最终交付包在 Windows 11 桌面上的真实整窗截图（1382×872，含标题栏、应用背景、顶部身份和当时版本的底部导航），不是离屏渲染，也未使用旧版透底或控件错位的图片。后续 `17fc93c` 已按用户要求删除重复的底部导航与顶部快捷按钮，旧截图仅作该轮历史证据；最新界面见 [界面清理验收记录](final-test-record.md)。表中列出的已复制截图随仓库 `docs/images/` 和最终提交资料归档；其他检索输入与中间状态的原始截图仅作验收过程留档，不逐张放入报告。

## 10. 界面截图

![读者查书页：中文书名“老人与海”命中 CLASSIC-026，馆藏 15 / 可借 15，共 1 条结果](images/reader-search.png)

![无结果提示：关键字 zzzz-no-such-book，表格无记录，借阅按钮禁用](images/reader-search-none.png)

![无库存：DEMO-002 馆藏 1 / 可借 0，借阅按钮禁用](images/reader-no-stock.png)

![重复借阅错误：读者甲已持有 DEMO-001，弹窗提示已有未归还记录，库存仍为 2 / 1](images/reader-borrow-duplicate.png)

![借出后我的借阅：读者甲共 2 条未归还记录，新增 CLASSIC-026，借出时间为 2026-12-21 23:45](images/reader-loans-borrowed.png)

![归还后我的借阅：CLASSIC-026 已归还 2026-12-21 23:46，借出时间保留，共 2 条其中未归还 1 本](images/reader-loans.png)

![归还后查书页：CLASSIC-026 馆藏 15 / 可借 15 已恢复，共 1 条其中 1 本可借](images/reader-stock-restored.png)

![读者乙的我的借阅：只显示本人的 DEMO-002 一条未归还记录](images/reader-b-loans-isolated.png)

交付口径说明（2026-12-26）：第 9–10 节的真实读者验收和 `reader-*.png` 截图属于 `93860a8` 历史交付包，保留作读者端检索、借还、归还全流程证据，不描述为最新 `8c6ca49` 包的手工复测。最新应用集成基线已重新构建并通过 CTest 10/10、93 条 Qt Test 记录；最新包用真实桌面验证了洪祥、梁健飞两位读者以学号登录后的身份与分流，读者借还业务由自动化回归和更早的 `93860a8` 界面证据覆盖。`2a9969e` 注册链路与 `bcbad2d` 管理员借还分别归档于 [2a9969e 报告](final-test-record-2a9969e.md) 及 [当前记录的更新说明](final-test-record.md)。
