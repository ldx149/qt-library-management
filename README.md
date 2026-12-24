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
- 2 号：读者查书、借阅、归还和我的借阅页面；`tests/tst_reader.cpp` 17 个用例覆盖中英文检索、无库存、重复借还、越权归还、读者间隔离与两页刷新。接口见 [interface-reader.md](docs/interface-reader.md)，测试记录见 [test-report-2.md](docs/test-report-2.md)。
- 3 号：SQLite 建表脚本、演示数据、借还事务和借阅记录查询。见 [数据库与借阅接口](docs/database-contract.md)。
- 4 号：登录、PBKDF2-SHA256 密码哈希、角色分流、管理员读者管理（含读者证号、院系/部门、联系方式、读者类型）、读者自助注册与图形验证码、验证码/账号规则、忘记密码提示、旧账号库迁移、SQLite 账号仓储适配和账号测试。

四号模块接口见 [accounts-interface.md](docs/accounts-interface.md)，测试记录见 [accounts-test-report.md](docs/accounts-test-report.md)，界面截图见 [docs/screenshots](docs/screenshots/README.md)。

扩展前最终 `main` 上的标准构建、7 组 CTest、各模块报告和最终交付包真实验收汇总在 [最终测试记录](docs/final-test-record.md)；本分支合入注册与读者资料扩展后为 **8 组 CTest、73 条 Qt Test 记录全部通过**，详见 [四号模块测试记录](docs/accounts-test-report.md)。旧交付包来自扩展前提交，合并后需重新构建、打包并更新验收记录。

注册、验证码和资料扩展已经接入，预览图保留在 [docs/mockups](docs/mockups/README.md)；预览中的“下次免密登录”仍不在当前实现范围，登录页没有该选项。

## 构建

完整工程（含 8 组测试，其中 `accounts_ui` 为真实控件界面测试）使用 Qt Creator 打开 `CMakeLists.txt`，选择 Qt 6 Kit 后构建。命令行示例（按本机 Qt 安装位置调整 `CMAKE_PREFIX_PATH`）：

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

空白演示库初始化后共有 68 种书、1,000 册，包含 15 种金庸作品和 50 种世界名著。新增书目可按中英文书名或作者搜索。已有的演示库继续保留馆藏和借阅记录。要体验千册演示数据，可指定一个新文件。

```powershell
.\build\qt_library_management.exe --demo --database .\library-demo-1000.sqlite3
```

| 身份 | 用户名 | 演示密码 |
| --- | --- | --- |
| 管理员 | `demo-admin` | `Admin123` |
| 读者甲 | `demo-reader-a` | `Reader123` |
| 读者乙 | `demo-reader-b` | `Reader123` |
| 已停用读者 | `demo-reader-disabled` | `Reader123`（登录会被拦截） |

用读者乙登录，搜索 `DEMO-001` 并借出剩余一册。在「我的借阅」归还后，可借数量恢复为 1。退出并切到管理员账号后，可以在「借阅记录」看到对应的已归还记录。此时重启程序，SQLite 会保留借阅历史和库存。

### 演示注册与读者资料

1. 在登录页点击「立即注册」，填写用户名（3–32 位字母、数字、点、横线或下划线，例如 `new_reader`）、密码与确认密码（6–72 个字符），按图形验证码输入 4 位字符，勾选「我已阅读并同意账号使用规则」后点击「提交注册」。错误输入留在注册页并提示；成功后返回登录页，用户名已保留，输入密码即可作为普通读者登录。
2. 点击「忘记密码 / 账号问题」只显示联系图书馆服务台的提示，不会改库或泄露账号是否存在。
3. 用 `demo-admin` 登录，进入「读者管理」：列表有用户名、姓名、读者证号、院系/部门、联系方式、读者类型、状态七列；可按用户名、姓名或读者证号搜索。演示读者甲、乙已带证号和院系；旧账号或自助注册账号的空资料显示「未填写」，读者类型为「普通读者」。
4. 点击「新增读者」填写初始密码、确认密码和资料；编辑已有读者时密码留空表示不修改密码。非空读者证号按原样区分大小写且不能与其他读者重复。
5. 用旧版本（只有六列 `users`）创建的数据库直接启动本版本，打开时会自动补齐四个资料列和部分唯一索引，原账号密码、停用状态和借阅记录保持不变。
