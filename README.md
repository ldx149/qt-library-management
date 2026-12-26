# Qt 图书馆管理系统

软件工程初级实训课程项目。四人协作完成一个 Windows 桌面程序，覆盖图书管理、读者查询、借书和还书。

## 四人分工

| 成员 | 负责模块 |
| --- | --- |
| 1 号 | 管理员图书管理、全馆借阅记录页面 |
| 2 号 | 读者端查书、借还操作、个人借阅记录页面 |
| 3 号 | SQLite 表结构、借还业务、库存一致性 |
| 4 号 | 登录、角色分流、管理员读者管理 |

完整边界见 [项目规划](docs/project-plan.md)。

## 当前进度

- 1 号：图书列表、搜索、新增、编辑、下架和全馆借阅记录页，测试报告列出的 27 个业务用例通过（Qt Test Totals 共 31 条，含 4 个生命周期钩子）。接口见 [interface-catalog.md](docs/interface-catalog.md)。
- 2 号：读者查书、借阅、归还和我的借阅页面；已支持默认浏览、关键字/分类/仅看可借组合筛选、分页排序，以及我的借阅应还时间、剩余/超期天数、超期红色高亮、统计栏和仅超期筛选。`tests/tst_reader.cpp` 19 个业务用例覆盖检索、无库存、重复借还、越权、读者隔离、两页刷新和期限展示。接口见 [interface-reader.md](docs/interface-reader.md)，测试记录见 [test-report-2.md](docs/test-report-2.md)。
- 3 号：SQLite 建表脚本、演示数据、借还事务和借阅记录查询；三号分支补齐 30 天应还时间、超期查询、借阅统计和旧库备份迁移，并在合并后保留管理员代办审计。见 [数据库与借阅接口](docs/database-contract.md)。
- 4 号：登录、PBKDF2-SHA256 密码哈希、角色分流、管理员读者管理、读者自助注册与图形验证码、读者资料扩展、旧库迁移、SQLite 账号仓储适配和账号测试。
- 集成交付：管理员端新增「借还办理」，可代读者借出、归还并记录经办管理员；库存、未还列表和读者记录同步更新。三号分支、管理员借还办理、四号账号扩展与学号演示账号均已合并到 `main`，当前应用基线为 `17fc93c`；解决了重复的借还记录实现，补齐旧库应还时间、管理员代办审计字段和读者资料列/证号唯一索引的迁移，并移除了管理员端和读者端顶部、底部与主标签栏重复的快捷入口。

四号模块接口见 [accounts-interface.md](docs/accounts-interface.md)，界面截图见 [docs/screenshots](docs/screenshots)。

应用基线 `17fc93c` 已用 Windows 11 + Qt 6.9.3 Release 重新构建，CTest **10 组全部通过**，93 条 Qt Test 记录（含生命周期钩子）无失败；新 Windows 包通过隔离烟雾测试，并用最终 ZIP 解压后的真实程序核对管理员与读者界面已删除重复按钮、原有身份显示与内容正常。此前已完成“读者注册 → 新账号登录 → 管理员读者列表与 SQLite 核对”。环境、逐组结果、截图和历史口径见 [最新测试与界面清理验收记录](docs/final-test-record.md) 与 [Windows 打包与启动验收](docs/windows-packaging.md)。

登录页现已提供读者自助注册：本地四位图形验证码、两次密码确认、账号使用规则勾选和重复用户名校验均已接入运行代码；管理员可以为读者补全读者证号、院系/部门、联系方式和读者类型。“记住我/下次免密登录”未实现，早期范围草案仅作历史资料保留在 [PR_DESCRIPTION.md](PR_DESCRIPTION.md)。

## 构建

完整工程（含 10 组测试）使用 Qt Creator 打开 `CMakeLists.txt`，选择 Qt 6 Kit 后构建。命令行示例（按本机 Qt 安装位置调整 `CMAKE_PREFIX_PATH`）：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.9.3/mingw_64
cmake --build build
ctest --test-dir build --output-on-failure
```

只构建并运行主程序也可以在 Qt Creator 中直接打开 `qt-library-management.pro`。命令行使用同一 Qt Kit 的 qmake 和 MinGW：

```powershell
$env:PATH = "C:\Qt\6.9.3\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;$env:PATH"
qmake qt-library-management.pro
mingw32-make
```

Qt 6 MinGW 的 qmake/rcc 对中文源码路径兼容性不佳；如遇到 `File does not exist` 或路径乱码，请把工程复制到纯 ASCII 路径（例如 `C:\Users\34868\Desktop\qt-library-management`）再打开。qmake 构建生成 `release\qt-library-management.exe`；在 Qt Creator 中运行时套件会自动配置 Qt 运行库路径，命令行直接运行则需把 Qt 的 `bin` 目录加入 `PATH`。

Windows 一键打包、运行包结构和第二台电脑验收清单见 [windows-packaging.md](docs/windows-packaging.md)。

## 启动与联调

正常启动时应用使用本机应用数据目录下的 `library.sqlite3`。空白库在首次启动时提示创建管理员。用 qmake 构建并部署后可双击 `run-app.cmd` 启动。

构建后可用 `--demo` 启动带虚构账号和书目的独立演示库。演示库默认保存在同一应用数据目录下的 `library-demo.sqlite3`。如需指定文件，可传入 `--database <路径>`。

```powershell
.\build\qt_library_management.exe --demo
```

空白演示库初始化后共有 68 种书、1,000 册，包含 15 种金庸作品和 50 种世界名著，并创建下表的两名管理员、两名读者。新增书目可按中英文书名或作者搜索。已有的演示库继续保留馆藏和借阅记录；旧版演示库首次用此版本启动时会自动更新演示账号，若目标学号已被其他账号占用，则拒绝迁移且不改动旧库，并给出冲突提示。要体验千册演示数据，可指定一个新文件。

```powershell
.\build\qt_library_management.exe --demo --database .\library-demo-1000.sqlite3
```

| 身份 | 姓名 | 用户名 | 演示密码 |
| --- | --- | --- | --- |
| 管理员 | 张永昌 | `25334162` | `25334162` |
| 管理员 | 廖达雄 | `24322075` | `24322075` |
| 读者 | 洪祥 | `25334044` | `25334044` |
| 读者 | 梁健飞 | `25334063` | `25334063` |

演示账号的用户名和密码均统一为本人学号，仅供课程演示，请勿用于真实系统。数据库保存的是加盐密码哈希，不保存明文密码。

用读者梁健飞（`25334063`）登录，搜索 `DEMO-001` 并借出剩余一册。在「我的借阅」归还后，可借数量恢复为 1。退出并切到任一管理员账号（`25334162` 或 `24322075`）后，可以在「借阅记录」看到对应的已归还记录。此时重启程序，SQLite 会保留借阅历史和库存。
