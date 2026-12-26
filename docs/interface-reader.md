# 2 号模块接口说明（读者端）

适用范围：`src/reader/`。本文档是 2 号与其他三人联调时的契约说明，字段与接口名以
[project-plan.md](project-plan.md) 第 2、3 节为准。

## 1. 模块边界

| 做 | 不做 |
| --- | --- |
| 查书页、我的借阅页与两个只读表格模型 | 不写任何 SQL、不直接开数据库连接 |
| 通过 `ReaderService` 接口调用业务层 | 不修改库存、不写借阅记录 |
| 只传递登录会话、图书内部 ID、借阅记录 ID | 不传递 `readerId`，读者身份一律由业务层从会话取 |
| 按固定错误码分支并显示业务提示 | 不通过解析提示文字判断操作结果 |

## 2. 文件

```
src/reader/searchbookpage.*   查书页：搜索、借阅、无库存禁用、无结果提示
src/reader/myloanspage.*      我的借阅页：筛选、归还、状态显示
src/reader/booktablemodel.*   书目表格模型（QAbstractTableModel）
src/reader/loantablemodel.*   借阅记录表格模型
src/reader/readerservice.h    读者端唯一依赖的业务接口
src/reader/uinotifier.*       失败提示出口（可注入，便于自动化测试）
```

主窗口与页面装配由 `src/app/main_window.cpp` 负责（4 号 / 联调部分），读者端页面随角色进入后被直接挂载。

## 3. 接口：`ReaderService`

```cpp
class ReaderService {
public:
    virtual lib::Result<QList<lib::BookInfo>>
    searchBooks(const lib::UserSession &session, const QString &keyword) = 0;

    virtual lib::VoidResult
    borrowBook(const lib::UserSession &session, int bookId) = 0;

    virtual lib::VoidResult
    returnBook(const lib::UserSession &session, int loanId) = 0;

    virtual lib::Result<QList<lib::LoanInfo>>
    listLoans(const lib::UserSession &session) = 0;
};
```

- `borrowBook` 只接收内部 `bookId`，不接收读者编号；
- `returnBook` 只接收借阅记录 `loanId`，归属和状态由业务层校验；
- `listLoans` 由业务层按会话收敛：读者视角只返回自己的记录；
- `searchBooks` 的读者视角只返回在架图书。

## 4. 与 1 号 / 3 号的对接：`ReaderServiceAdapter`

适配器位于 `src/app/reader_service_adapter.*`，由联调方提供，把读者端接口转成业务层调用：

| ReaderService 方法 | 实际调用 |
| --- | --- |
| `searchBooks(session, keyword)` | `CatalogService::searchBooks(session, keyword)`（1 号） |
| `borrowBook(session, bookId)` | `CirculationService::borrowBook(session, bookId)`（3 号） |
| `returnBook(session, loanId)` | `CirculationService::returnBook(session, loanId)`（3 号） |
| `listLoans(session)` | `CirculationService::listLoans(session)`（3 号） |

错误码映射（`BusinessError` → `lib::ErrorCode`）：

| BusinessError | lib::ErrorCode |
| --- | --- |
| `None` | `Ok` |
| `NotAuthenticated` / `PermissionDenied` | `NoPermission` |
| `AccountDisabled` | `AccountInactive` |
| `InvalidArgument` | `InvalidArgument` |
| `NotFound` | `NotFound` |
| `BookInactive` | `BookInactive` |
| `NoStock` | `NoStock` |
| `DuplicateLoan` | `AlreadyBorrowed` |
| `LoanNotOwned` | `NotOwner` |
| `AlreadyReturned` | `AlreadyReturned` |
| `DuplicateCode` / `StockBelowBorrowed` / `HasActiveLoans` / `DatabaseError` | `DbError` |

界面只 `switch` 错误码，`message` 仅用于显示。

## 5. 数据结构

| 结构 | 字段 | 用途 |
| --- | --- | --- |
| `lib::UserSession` | `userId`、`username`、`displayName`、`role` | 读者身份；`isValid()` 要求 `userId > 0` |
| `lib::BookInfo` | `id`、`code`、`title`、`author`、`totalCount`、`availableCount`、`isActive`、`categoryId`、`categoryName` | 查书页显示、分类筛选与借书 |
| `lib::LoanInfo` | `id`、`bookId`、`bookCode`、`bookTitle`、`borrowedAt`、`returnedAt`、`dueAt`、`isOverdue`、`overdueDays` | 我的借阅页期限显示、超期筛选与还书 |

## 6. 界面规则

### 查书页

- 进入页面或关键字为空：调用 `searchBooks(session, "")` 默认展示全部在架图书；
- 条件：关键字、分类、仅看可借三者可组合；分类选项来自当前读者可见书目；
- 分页：每页 10 条，上一页/下一页与“第 p / n 页”提示同步更新；
- 排序：点击表头后对完整筛选结果排序，再切分当前页，不只在当前页内排序；
- 命中：状态栏显示筛选后的总数和可借种数（`canBorrow()` 为真的条数）；
- 无结果：状态栏"没有找到匹配的图书"（不弹窗）；
- 可借数量为 0 或已下架的行：文字变灰，选中后"借阅选中图书"按钮禁用；
- 双击行与点击按钮等价，仅在按钮可用时触发；
- 借阅成功：状态栏"借阅成功：《书名》，已加入“我的借阅”"；
- 借阅失败：状态栏显示业务提示，并弹出"借阅失败"提示框（默认模态）。

### 我的借阅页

- 顶部统计：当前在借、当前超期、总记录；
- 筛选：全部记录 / 仅未归还 / 仅超期 / 仅已归还；
- 默认排序：超期未还、普通未还、已归还依次排列；仍可按编号、书名、日期排序；
- 显示列：借出时间、应还时间、期限/归还状态；
- 状态列：未归还且未到期显示“距离到期还有 N 天”，已超期显示“已超期 N 天”，已归还保留归还时间；
- 超期未还记录整行红色高亮，已归还行文字变灰；
- 归还按钮仅对未归还记录可用；
- 归还成功：状态栏"归还成功：《书名》，可借库存已恢复"；
- 归还失败：状态栏显示业务提示，并弹出"归还失败"提示框。

## 7. 刷新时序

- 借书 / 还书**无论成功失败**都发射 `libraryDataChanged()`；
- `MainWindow` 把两个页面的该信号接到刷新函数，同时调用 `searchPage->reload()` 与 `loanPage->reload()`；
- `reload()` 保留当前关键字、分类、可借筛选、页码和列排序重新查询；
- 失败也刷新：失败往往说明界面上的库存是旧数据，刷新后以数据库真实值为准。

## 8. 失败提示的可测性

`src/reader/uinotifier.h` 提供注入点：

```cpp
readerui::setFailureHandler([](QWidget *, const QString &title, const QString &message) {
    // 记录标题与内容
});
readerui::reportFailure(parent, QStringLiteral("借阅失败"), message);
```

- 未注入处理器时行为与原实现一致（`QMessageBox::warning`）；
- 自动化测试注入记录器后不会弹出模态框，失败提示本身成为可断言对象。

## 9. 已知边界

1. 读者端不写 SQL、不本地修改库存；所有写入都由业务层的事务完成；
2. 分类来自 `books.category_id` 对应的 `categories.name`；空值或旧数据默认“未分类”；
3. 续借与预约不在首版范围（见项目规划"后续可扩展"）；
4. 千册双语演示库合入后，已在最终 `main` 的真实交付包中复核中英文书名、中英文作者检索以及借还全流程，记录见 [2 号模块测试记录](test-report-2.md) 第 9 节。
