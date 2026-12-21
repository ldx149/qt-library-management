# 2 号模块测试记录

日期：2026-12-21　|　分支：`feature/reader-rework`（基于含 PR #10 的 `main`）　|　模块：`src/reader/`

## 1. 环境

| 项目 | 版本 / 路径 |
| --- | --- |
| 系统 | Windows 11 x64 |
| Qt | 6.12.0 `mingw_64`，`C:\Qt\6.12.0\mingw_64` |
| 编译器 | MinGW GCC 13.1.0（`C:\Qt\Tools\mingw1310_64`） |
| 数据库 | SQLite（Qt `QSQLITE` 驱动） |
| 测试框架 | Qt Test 6.12.0 |
| 代码基线 | `main` 884e621 + PR #10（`codex/demo-catalog-1000`，3be8d8a）合并后的工作树；本分支提交 SHA 见 PR |

合并 #10 后，演示库为 68 种书、1,000 册（其中下架 `DEMO-003` 1 册，在架 67 种、999 册）。

## 2. 构建与运行

标准方式（普通 PowerShell，构建机已验证环境）：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build build
ctest --test-dir build --output-on-failure -R reader
```

预期：`1/1 Test #5: reader ... Passed`（完整套件为 7 组）。

本次在受限终端中的复测使用 moc + g++ 直接编译同一批源文件并运行：

```powershell
$env:QT_QPA_PLATFORM = "offscreen"
.\tst_reader.exe
```

结果：

```
Totals: 19 passed, 0 failed, 0 skipped, 0 blacklisted  (903 ms)
```

> 说明：受限终端里 CMake 的进程探测/子进程调用被沙箱拦截，因此上面是 moc + g++
> 直连构建的实测输出；标准 CMake + CTest 结果请在构建机执行后补录到 PR 描述。

## 3. 结果汇总

```
19 passed, 0 failed   （含 initTestCase / cleanupTestCase 两个钩子，业务用例 17 个）
```

- 服务层 12 例：检索 5 例 + 借还异常 7 例
- 界面层 5 例：提示、按钮状态、两页刷新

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
| `emptyKeywordShowsHint` | 空关键字：表格 0 行，状态栏出现"请输入关键字" | 通过 |
| `noStockRowDisablesBorrowButton` | 选中可借为 0 的行后"借阅选中图书"禁用 | 通过 |
| `borrowRefreshesBothPages` | 借出后查书页可借 2→1，我的借阅多出一条"未归还" | 通过 |
| `returnUpdatesStatusAndRestoresStock` | 归还后状态变为"已归还"、按钮禁用、查书页可借恢复 1 | 通过 |
| `failureIsReportedAndStockStillRefreshes` | 绕过界面把库存改为 0 后点借阅：捕获"借阅失败"提示、`QSignalSpy` 计数 1、界面可借变为 0、按钮禁用 | 通过 |

## 6. 验收标准对照

| 验收点 | 覆盖用例 |
| --- | --- |
| 中文和英文分别搜索同一本书，并用作者中英文名检索 | `searchesChineseTitleAndAuthor`、`searchesEnglishTitleAndAuthorIgnoringCase`；千册数据人工验收见第 9 节 |
| 核对馆藏量、可借量和借还状态 | 上述检索用例 + `borrowRefreshesBothPages`、`returnUpdatesStatusAndRestoresStock` |
| 无结果有提示 | `emptyResultIsOk`（服务层）、`emptyKeywordShowsHint` |
| 无库存提示与按钮状态 | `borrowRejectsNoStock`、`noStockRowDisablesBorrowButton` |
| 重复借同一本书被拒 | `borrowRejectsDuplicateBorrow` |
| 重复归还被拒 | `returnRejectsAlreadyReturned` |
| 借还成功后两页显示同步更新 | `borrowRefreshesBothPages`、`returnUpdatesStatusAndRestoresStock` |
| 两个演示读者的「我的借阅」互相隔离 | `returnRejectsForeignLoan` + 读者甲只看到自己的 1 条记录 |
| 操作失败有反馈且库存回到真实值 | `failureIsReportedAndStockStillRefreshes` |

## 7. 关键设计说明

1. **失败提示可测**：`src/reader/uinotifier.*` 把 `QMessageBox` 收口到可注入的
   `readerui::reportFailure`；未注入时行为不变，测试注入记录器后不会阻塞模态循环。
2. **检索测试不绑死偶合数据**：自建书目使用演示库中不存在的唯一英文书名和作者，
   千册数据调整也不会误报；断言仍严格校验"精确命中 1 条且编号正确"。
3. **在架数量从同一测试库独立读取**：`hidesInactiveBooks` 用 SQL 查在架计数作为期望，
   并保留 `>= 67` 与已知代码（DEMO-001/002 在、DEMO-003 不在）的独立断言，避免测试自证。
4. **"失败也刷新"被锁定**：`failureIsReportedAndStockStillRefreshes` 用 `QSignalSpy` 断言
   `libraryDataChanged` 确实发射，界面随后显示真实库存 0。

## 8. 已知限制

1. 首版范围外：续借、预约、并发压力测试；
2. 标准 CMake + CTest 的完整输出需在构建机执行后补录到 PR 描述（受限终端只能跑 moc + g++ 直连构建）。

## 9. 手工验收步骤（`--demo`，真实千册演示数据）

用新的演示库文件（避免用到旧的 3 种书目库）：

```powershell
.\build\qt_library_management.exe --demo --database .\library-demo-1000.sqlite3
```

1. 用 `demo-reader-a` / `Reader123` 登录；
2. 查 `老人与海` 或 `Old Man` → 命中 `CLASSIC-026`，馆藏 15 / 可借 15；
3. 再用作者中文 `海明威` 或英文 `Hemingway` 检索 → 同样命中 `CLASSIC-026`；
4. 搜 `DEMO-001`，可借 1 → 选中后点"借阅选中图书"，可借变 0；
5. 进「我的借阅」看到一条"未归还"；
6. 选中后点"归还选中记录"，状态变为"已归还"，回查书页可借恢复为 1；
7. 搜 `DEMO-002`（可借 0）：该行灰色、借阅按钮禁用；
8. 搜不存在的书名：状态栏显示"没有找到匹配的图书"；
9. 退出后用 `demo-reader-b` / `Reader123` 登录，确认「我的借阅」看不到读者甲的记录。

## 10. 界面截图

以下截图由真实 `MainWindow`（读者身份 `demo-reader-a`，千册演示数据：`main` + PR #10）渲染：

![读者查书页：搜索"老人与海"命中 CLASSIC-026，馆藏 15 / 可借 15](images/reader-search.png)

![我的借阅页：读者甲当前 1 条未归还记录（DEMO-001）](images/reader-loans.png)
