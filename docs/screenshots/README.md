# 界面截图

当前四号模块的界面截图由 `tests/accounts/tst_accounts_ui.cpp` 创建真实控件、加载生产样式表后用 Qt 离屏渲染生成（`QT_QPA_PLATFORM=offscreen`、`QT_QPA_FONTDIR=C:/Windows/Fonts`、`ACCOUNTS_SCREENSHOT_DIR=<目录>`）。因此图片是实际控件的渲染结果，但没有 Windows 原生标题栏；真实桌面窗口操作仍以 Qt Creator 运行或 CTest 的界面交互用例为准。

**最新清理后界面（`17fc93c`，2026-12-26）**的真实解压包整窗截图带系统标题栏，存于 `docs/images/`：[管理员读者管理页](../images/ui-clean-17fc93c-admin.png)仅保留主标签栏、右上身份与退出，[读者图书查询页](../images/ui-clean-17fc93c-reader.png)同样已删除重复快捷入口；逐项核对见 [最新测试与界面清理验收记录第 4 节](../final-test-record.md)。顶部、底部重复导航已从两角色界面删除。

**读者端展示优化增补**的真实桌面截图：[图书查询默认浏览、分类/可借筛选与分页](../images/reader-optimized-search.png)、[分类下拉框浅色候选列表](../images/reader-optimized-search-filter.png)、[我的借阅期限高亮、统计与超期筛选](../images/reader-optimized-loans.png)。截图使用最新学号读者账号洪祥（`25334044`）和全新演示库；后者在验收库中把一条未还记录设为过去应还时间以核对红色超期高亮。

**学号演示账号历史验证包（`8c6ca49`，2026-12-26）**另有四张从真实桌面抓取的整窗截图：张永昌管理员的[馆员工作台与两位读者](../images/demo-accounts-8c6ca49-admin-zhang.png)、廖达雄管理员的[馆员工作台与两位读者](../images/demo-accounts-8c6ca49-admin-liao.png)、洪祥的[读者服务主窗口](../images/demo-accounts-8c6ca49-reader-hong.png)、梁健飞的[读者服务主窗口](../images/demo-accounts-8c6ca49-reader-liang.png)。它们证明该轮四学号账号登录、姓名、角色和分流；截图保留当时尚未清理的重复入口，仅作历史，当前界面以 `17fc93c` 两张截图为准。

**历史集成包（`2a9969e`，2026-12-26，学号账号重构前）**的整窗截图存档为 [登录页](../images/accounts-release-01-login.png)、[注册卡片](../images/accounts-release-02-register.png)、[已填写表单](../images/accounts-release-03-register-filled.png)、[注册成功反馈](../images/accounts-release-04-register-success.png)、[新读者登录后的主窗口](../images/accounts-release-05-registered-reader.png)、[管理员读者列表](../images/accounts-release-06-admin-reader-list.png)。它们用于证明该历史包的实际注册和登录链路，其中旧演示身份已不用于当前演示库，详见 [2a9969e 归档报告](../final-test-record-2a9969e.md)。下面不带标题栏的图片仍是作者阶段控件级证据，并保留原样。

| 文件 | 内容 |
| --- | --- |
| `01-login.png` | 登录卡片：立即注册、忘记密码 / 账号问题、退出入口 |
| `02-admin-reader-management.png` | 管理员读者管理页：七列表格、搜索、新增/编辑/停用 |
| `03-reader-editor.png` | 管理员新增读者弹窗：四项扩展资料与密码字段 |
| `04-reader-home-pending.png` | 读者端主框架（历史截图，读者业务内容由二号模块提供） |
| `05-register.png` | 独立读者注册卡片：用户名、密码、确认密码、图形验证码、规则勾选、提交注册、返回登录 |
| `06-register-validation.png` | 注册校验失败：字段级中文提示、验证码刷新、焦点回到用户名 |
| `07-register-success.png` | 注册成功返回登录：保留用户名、成功提示、密码与资料输入清空 |
| `08-login-forgot-notice.png` | “忘记密码 / 账号问题”的非修改性提示 |

扩展前的界面预览仍保留在 [docs/mockups](../mockups/README.md)，它们只是需求确认稿，不代表最终实现。
