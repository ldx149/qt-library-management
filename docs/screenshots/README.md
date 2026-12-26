# 界面截图

当前四号模块的界面截图由 `tests/accounts/tst_accounts_ui.cpp` 创建真实控件、加载生产样式表后用 Qt 离屏渲染生成（`QT_QPA_PLATFORM=offscreen`、`QT_QPA_FONTDIR=C:/Windows/Fonts`、`ACCOUNTS_SCREENSHOT_DIR=<目录>`）。因此图片是实际控件的渲染结果，但没有 Windows 原生标题栏；真实桌面窗口操作仍以 Qt Creator 运行或 CTest 的界面交互用例为准。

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
