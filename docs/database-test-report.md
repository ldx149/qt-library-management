# 数据库与借还模块验收记录

## 模块设计

系统使用本地 SQLite 持久化保存书目、账号和借阅记录。`books` 记录馆藏总量、可借数量和在架状态，`loans` 通过图书 ID 与读者 ID 关联 `books` 和 `users`。归还时间为空表示尚未归还。任一书目的馆藏总量与可借量之差应等于该书的未归还笔数。

借书在同一写事务中扣减库存、插入借阅记录。还书在同一写事务中写入归还时间、恢复库存。任一写入失败时整笔事务回滚。SQLite 外键保护记录关联，部分唯一索引阻止同一读者同时借出同一种书两次。

## 演示数据

用 `--demo --database <新文件路径>` 启动后，新库包含 68 种、1,000 册图书。其中原有 3 种书用于演示库存不足、借还与下架后查历史，新增书目为 15 种金庸作品和 50 种世界名著。馆藏总数包括 1 册已下架图书，初始另有 2 册未归还。新增条目的中英文书名与作者共存于书目字段中。

## 测试结果

最终 `main` `93860a8` 的验证环境为 Windows 11 x64、Qt 6.9.3、MinGW GCC 13.1.0、CMake + Ninja Release、Qt SQLite 驱动。构建成功，完整 CTest 7/7 全部通过；与本模块直接相关的 `demo_catalog`、`circulation_rollback`、`library_integration` 均通过（Qt Test Totals 分别为 4、4、3 passed，含各组生命周期钩子）。环境与全量结果见 [最终测试记录](final-test-record.md)。

| 场景 | 操作 | 实测结果 |
| --- | --- | --- |
| 双语查书 | 对新增 65 种书分别搜索中文书名、英文书名、中文作者及英文作者 | 260 次检索均返回对应书目 |
| 重启与重复初始化 | 从千册演示库借出一本书，关闭连接后重新打开库，并再次调用演示初始化 | 仍有 68 种书；该笔借阅、扣减后的库存及原历史记录保留 |
| 借书失败回滚 | 模拟扣减库存后插入借阅记录失败 | 可借量保持 1，当前读者无新增记录；解除故障后重试成功，可借量降到 0 |
| 还书失败回滚 | 模拟写入归还时间后恢复库存失败 | 可借量保持 0，归还时间仍为空；解除故障后重试成功，可借量回到 1 |

## 复测

```powershell
cmake --build build
ctest --test-dir build -R 'demo_catalog|circulation_rollback|library_integration' --output-on-failure
```

测试源文件见 [演示数据测试](../tests/integration/tst_demo_catalog.cpp)和[借还回滚测试](../tests/circulation/tst_circulation_rollback.cpp)。
