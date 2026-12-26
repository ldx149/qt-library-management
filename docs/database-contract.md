# 数据库与借还接口说明

本文描述数据库持久化、借还业务和数据统计。界面通过 `CirculationService` 调用，不直接拼接借还相关的 SQL。`loans` 同时保留管理员代办审计字段和每次借还的经办人字段。

## 数据表约定

完整建表脚本见 [schema.sql](../db/schema.sql)。程序启动时执行建表脚本，并对已有数据库做幂等补列与数据回填。

| 表 | 关键字段 | 说明 |
| --- | --- | --- |
| `categories` | `id`、`name` | 图书分类字典，默认分类为 `1 = 未分类` |
| `books` | `total_count`、`available_count`、`is_active` | 馆藏量与可借量；可借量不能为负，也不能超过馆藏量 |
| `books` | `category_id`、`isbn`、`publisher`、`publish_year`、`location` | 分类、ISBN、出版社、出版年、馆藏位置；默认值分别为未分类、空、空、`NULL`、空 |
| `users` | `reader_card_no`、`department`、`contact`、`reader_type` | 读者证号、院系部门、联系方式、读者类型；默认值分别为空、空、空、`普通读者` |
| `loans` | `book_id`、`reader_id`、`borrowed_at`、`returned_at` | 借阅记录；`returned_at` 为空表示未归还 |
| `loans` | `due_at`、`operator_id`、`return_operator_id` | 应还时间；管理员代借或代还时分别记录经办管理员，读者自助借还时留空。`due_at` 为空时按借出时间加 30 天计算 |
| `loans` | `borrowed_by`、`returned_by` | 每次借出、归还的经办人：读者自助时是本人，管理员代办时是管理员；尚未归还时 `returned_by` 为空 |

约束与规则：

- `loans.book_id` 关联 `books(id)`、`loans.reader_id` 关联 `users(id)`。`operator_id`、`return_operator_id` 也关联 `users(id)` 并限制删除；`borrowed_by`、`returned_by` 关联 `users(id)`，被引用用户删除后置空，历史借阅仍保留。
- 管理员代办时，`operator_id` 与 `borrowed_by`（归还时为 `return_operator_id` 与 `returned_by`）都记录该管理员；读者自助时 `operator_id` 类字段为 `NULL`，`borrowed_by` 或 `returned_by` 记录读者本人。
- 外键开启。部分唯一索引阻止同一读者同时借出同一种书两次。
- 删除采用软删除：`books.is_active = 0` 表示下架，停用账号只改 `users.is_active = 0`，历史借阅记录保留。
- 时间统一用 UTC ISO 8601 文本保存，界面展示时转为本地时间。
- 任一书目馆藏总量与可借量之差，等于该书未归还笔数；该不变量由借还事务维护。

## 已有数据库升级

`LibraryDatabase::open()` 在同一个初始化过程里执行建表脚本和 `migrateSchema()`：

1. 通过 `PRAGMA table_info` 检查是否需要升级。需要升级的文件数据库先使用 SQLite `VACUUM INTO` 生成一致性备份 `<数据库文件>.pre-upgrade.bak`；若该文件已存在则依次使用 `.2`、`.3` 等后缀，不覆盖更早的备份。全新空库不需要备份。
2. 通过 `PRAGMA table_info` 检查缺失列并在同一事务内执行 `ALTER TABLE ... ADD COLUMN`，因此迁移失败会整体回滚、成功后的再次打开可以重复执行而不重复备份。
3. 为旧书目的 `category_id` 回填 `1`；旧用户资料列取默认值，其中旧读者 `reader_type` 为 `普通读者`。
4. 旧借阅记录（包括已归还的历史记录）回填 `due_at = borrowed_at + 30 天`；`borrowed_by` 优先保留已有值，否则依次取 `operator_id`、`reader_id`；已归还记录的 `returned_by` 优先保留已有值，否则依次取 `return_operator_id`、`reader_id`。
5. 对已有通用经办列的旧库，若 `operator_id`、`return_operator_id` 为空且对应经办人不是读者本人，则分别用 `borrowed_by`、`returned_by` 回填，保留管理员代办的审计信息。完全早期的库没有经办信息时，`operator_id`、`return_operator_id` 保持 `NULL`，通用经办列回填为读者本人。
6. 创建部分索引 `loans_due_open` 加速未归还记录的到期查询。

升级不修改已有的借出时间、归还时间和库存数量，不删除任何记录。旧库升级后可以直接继续借书、还书、查询超期和统计。

本次 `open()` 生成的备份路径可通过 `LibraryDatabase::lastBackupPath()` 取得（未升级时为空）。需要恢复升级前数据时，关闭程序，将数据库文件替换为对应的 `.pre-upgrade.bak` 文件后重新启动即可；备份文件本身仍是旧结构，重新打开时会再次走升级流程。备份失败时本次打开会报错并停止，不会在无备份的情况下修改旧库结构。

## 借还服务

入口为 [CirculationService](../src/circulation/circulation_service.h)。登录模块提供带 `userId`、`username`、`role`、`displayName` 的 `UserSession`。所有方法返回 `OperationResult`、`LoanListResult` 或 `StatisticsResult`，包含成功标志与业务错误码，界面按错误码或消息提示。

| 方法 | 调用方 | 行为 |
| --- | --- | --- |
| `borrowBook(session, bookId)` | 读者端 | 读者给自己借书。图书在架且可借量大于 0、读者没有同书的未还记录时，扣 1 册并写入借阅记录；应还时间为当前 UTC 时间加 30 天，`borrowed_by = session.userId`，`operator_id` 为空。 |
| `returnBook(session, loanId)` | 读者端 | 读者归还自己的未还记录。写入归还时间、`returned_by = session.userId` 并恢复 1 册库存，`return_operator_id` 为空；归还更新与库存恢复在同一写事务提交。 |
| `listLoans(session)` | 读者端 / 管理端 | 读者只看到自己的记录；管理员看到全部记录（按借出时间倒序、同时间按编号倒序）。每条记录含书目、读者、借还时间、应还时间、超期状态和管理员代办经办人姓名。 |
| `hasOutstandingLoans(session)` | 读者管理 | 判断该读者是否存在未归还记录，用于停用前检查。 |
| `adminBorrowBook(session, readerId, bookId)` | 管理端 | 管理员为启用状态的读者代办借书。`session` 必须是管理员；记录 `operator_id = borrowed_by = session.userId`；校验读者存在、角色为读者且未停用。 |
| `adminReturnBook(session, loanId)` | 管理端 | 管理员代还任意未还记录，记录 `return_operator_id = returned_by = session.userId`，不限制是否超期，不要求记录属于当前操作者。 |
| `listOverdueLoans(session)` | 管理端 | 返回当前未归还且已过应还时间的记录，含 `isOverdue` 与 `overdueDays`。 |
| `listOutstandingLoans(session, readerId = 0)` | 管理端 | 返回全部未归还记录；`readerId > 0` 时只返回该读者的未归还记录；`readerId < 0` 返回参数错误。 |
| `getStatistics(session)` | 管理端 | 返回宏观统计，定义见下节。 |

### 权限与事务

- 借还写操作使用 `BEGIN IMMEDIATE` 事务，任一步失败整笔回滚，不会出现“库存已扣但无记录”或“已归还未回库存”的中间状态。
- 读者接口会重新读取数据库中的账号，既检查会话角色，也检查账号仍存在、未停用且角色未变化。账号被停用后，旧会话立即失效。
- 管理员专属接口拒绝读者会话；读者专属的借还接口拒绝管理员会话，管理员必须走代借代还接口，避免经办信息丢失。
- 写操作只接受启用读者；读者不存在、读者已停用、图书下架、无库存、重复借同书均有独立错误码，不会误报成功。
- 读者只能归还自己的记录，不能归还已归还记录；管理员重复代还同一记录也返回“已归还”。归还时间取当前时间与借出时间中的较晚者，避免时间异常造成负数时长。

## 到期、超期与统计口径

- **应还时间**：借出时写入 `borrowed_at + 30 天`。旧记录 `due_at` 为空时，读取时按同一规则回退计算，并在升级时回填。
- **已归还记录**：不计入当前未还、超期和超期天数；归还后 `isOverdue = false`、`overdueDays = 0`。
- **当前超期**：未归还且 `due_at < 当前 UTC 时间`。恰好到期不算超期。
- **超期天数**：从应还时间到当前时间按天向上取整，不足一天按一天计；刚刚超过应还时间也为 1 天。
- **借阅数量**：`totalBorrowCount` 为历史借阅记录总笔数，含已还和未还；`outstandingCount` 为当前未还笔数；`overdueCount` 为当前超期笔数。
- **热门图书**：按借阅次数降序取前 5 本，次数相同按图书编号升序；每项含图书内部 ID、图书编号、书名、借阅次数。
- **月度趋势**：按 UTC 借出月份分组；每行含月份 `YYYY-MM`、当月借出笔数和当月归还笔数（按 `returned_at` 所在月份统计）。没有活动的月份不补零，查询结果按月份升序。

## 命令行复测示例

PowerShell 中可以对演示库执行查询，检查借阅与应还时间：

```powershell
sqlite3 demo.sqlite3 "SELECT l.id, b.code, l.reader_id, l.borrowed_at, COALESCE(l.due_at, strftime('%Y-%m-%dT%H:%M:%SZ', l.borrowed_at, '+30 days')) AS due, l.returned_at, l.operator_id, l.return_operator_id, l.borrowed_by, l.returned_by FROM loans l JOIN books b ON b.id = l.book_id ORDER BY l.id;"
```

SQLite 命令行不可用时，可用 Python 标准库读取：

```powershell
python -c "import sqlite3; c=sqlite3.connect('demo.sqlite3'); print(*c.execute('SELECT id, book_id, reader_id, borrowed_at, due_at, returned_at FROM loans ORDER BY id'), sep='\n')"
```

## 演示数据

以 `--demo --database <新文件路径>` 启动时，初始库包含 68 种、1,000 册图书（含 1 种已下架）和 4 个课程演示账号，初始有 2 册未归还、1 笔已归还历史记录。演示账号的姓名、角色及初始借阅见下表，借阅应还时间及经办人见 [demo-data.sql](../db/demo-data.sql)。用户名和密码统一为本人学号，登录步骤见 [启动与联调](../README.md#启动与联调)。

| 学号（用户名 / 密码） | 姓名 | 角色 | 初始借阅 |
| --- | --- | --- | --- |
| `25334162` | 张永昌 | 管理员 | 作为经办人办理 `DEMO-001`，并登记 `DEMO-003` 的归还 |
| `25334044` | 洪祥 | 读者 | 借出 `DEMO-001`，未还；另有 `DEMO-003` 已归还历史 |
| `25334063` | 梁健飞 | 读者 | 借出 `DEMO-002`，未还 |
| `24322075` | 廖达雄 | 管理员 | — |

四个账号初始均启用，读者证号、院系、联系方式为空，「读者类型」均为普通读者。用户密码只存储加盐哈希，不存储明文。旧版演示库首次由新版启动时会自动更新这四个账号，保留既有借阅、库存、其他用户及其密码；旧名与学号按固定账号映射，不按任意姓名匹配。若目标学号已被其他账号占用，迁移会在写入前失败并提示，事务回滚后旧库保持不变；应先处理账号冲突。迁移后再次启动不会重复改写账号或覆盖用户后来修改的密码，停用拦截由测试临时库覆盖。
