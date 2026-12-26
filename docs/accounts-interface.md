# 账号与会话接口说明

## 已实现范围

- 登录校验：用户名、PBKDF2-SHA256 带盐密码、停用账号拦截。
- 统一会话 `UserSession`：`userId`、`username`、`displayName`、`role`。
- 角色分流：管理员进入管理端导航，读者进入读者端导航。
- 管理员读者管理：查询、新增、编辑、停用、启用；新增/编辑时可维护读者证号、院系/部门、联系方式、读者类型。
- 读者自助注册：图形验证码、两次密码确认、账号使用规则勾选；注册结果只能是普通读者账号，不能自选管理员角色或启用状态。
- 有未归还图书的读者不允许停用，具体借阅判断通过回调注入。
- SQLite 账号仓储适配，使用 `users` 字段和参数绑定；旧版六列 `users` 表在打开数据库时自动补齐资料列。

## 账号规则

规则集中在 `src/accounts/account_rules.h`，管理员维护读者与读者自助注册共用同一套校验。

| 项目 | 规则 |
| --- | --- |
| 用户名 | 去除首尾空白后 3–32 位，仅允许英文字母、数字、点、横线、下划线；大小写敏感且全局唯一 |
| 密码 | 6–72 个字符；只保存 `PasswordHasher::hashPassword()` 的完整哈希串，不保存明文 |
| 姓名（管理员填写） | 必填，最多 50 个字符 |
| 读者证号 | 可空，最多 32 个字符；非空值全局唯一，空值不参与唯一约束 |
| 院系/部门 | 可空，最多 50 个字符 |
| 联系方式 | 可空，最多 64 个字符 |
| 读者类型 | 可空输入统一落为 `普通读者`，最多 20 个字符 |

读者端和读者管理页把空资料显示为“未填写”，这样空字符串与“未填写”不会混为实际资料。

## 读者自助注册

入口在 `LoginDialog`：登录卡片提供“立即注册”和“忘记密码 / 账号问题”。后者只显示联系图书馆服务台的提示，不会修改账号、密码或角色。

注册卡片 `RegisterCard` 的字段依次为用户名、密码、确认密码、验证码和“我已阅读并同意账号使用规则”，支持返回登录。页面对象名（`RegisterUsernameEdit`、`RegisterPasswordEdit`、`RegisterConfirmPasswordEdit`、`RegisterCaptchaEdit`、`AgreementCheckBox`、`RegisterSubmitButton`、`RefreshCaptchaButton`、`RegisterBackButton`、`RegisterErrorLabel`、`RegisterCaptchaWidget`）供 Qt Test 无侵入定位。

### 验证码

`RegistrationCaptcha` 是桌面端本地挑战，不依赖网络：

- 4 位字符，字母表为 `ABCDEFGHJKLMNPQRSTUVWXYZ23456789`，去掉容易与数字混淆的 `I`、`O`、`0`、`1`。
- 有效期 5 分钟（`kDefaultValiditySeconds = 300`）；过期判断为 `now() > issuedAt + validity`，边界时间仍有效。
- 输入先去除首尾空白并转换为大写，因此不区分大小写。
- 一次验证后即消费：无论答案正确、错误还是过期，旧码都失效；调用方会立即刷新到新码。已消费的旧码再次提交会得到“错误或已失效”。
- 空输入不消费当前验证码。
- 点击“刷新”会换到与上一码不同的新码。
- 时钟通过构造函数注入，测试可精确覆盖 5 分钟边界。

### RegistrationService

```cpp
RegistrationService registrationService(accountRepository, passwordHasher);
LoginDialog loginDialog(authService, registrationService);
```

```cpp
struct RegistrationInput {
    QString username;
    QString password;
    QString confirmPassword;
    QString captcha;
    bool agreedToTerms = false;
};

struct RegistrationResult {
    bool ok = false;
    AccountError error = AccountError::None;
    QString message;
    RegistrationField field = RegistrationField::None; // None/Username/Password/ConfirmPassword/Captcha/Agreement/General
};

class RegistrationService {
public:
    QString refreshCaptcha();
    QString currentCaptchaCode() const; // 已消费时返回空串
    RegistrationResult registerReader(const RegistrationInput &input);
};
```

`registerReader()` 按以下顺序校验，第一个失败项写入 `message` 和 `field`，界面据此把焦点放回对应输入框：

1. 用户名非空且符合账号规则；不合法提示“用户名需为 3-32 位字母、数字、点、横线或下划线”。
2. 密码非空且 6–72 个字符；否则提示“密码长度需为 6-72 个字符”。
3. 确认密码非空且与密码一致；不一致提示“两次输入的密码不一致”。
4. 验证码非空、未过期、大小写不敏感匹配且未被消费；错误时立即换新码并提示“验证码错误或已失效，请点击刷新后重试”，过期提示“验证码已过期，请点击刷新后重试”。
5. 必须勾选账号使用规则，否则消费验证码、换新码并提示“请阅读并同意账号使用规则”。
6. 用户名已存在时提示“该用户名已被使用”并换新码；仓储层唯一约束冲突也会映射为 `AccountError::UsernameTaken`。
7. 全部通过后以用户名作为显示名称，创建 `role = reader`、`is_active = 1`、资料列留空、`reader_type = 普通读者` 的账号；密码经哈希后写入，最后换新码并返回成功。

服务不接受界面传入的角色或启用状态；管理员账号不能通过注册流程产生。注册成功后登录卡片保留用户名、清空密码，并提示“注册成功，请使用新账号登录”。

## 管理员读者资料

`AccountRecord`（仓储层）与 `ReaderAccount`（管理员列表 DTO）新增四个字段：

```cpp
QString readerCardNo;
QString department;
QString contact;
QString readerType;
```

```cpp
struct ReaderProfileInput {
    QString readerCardNo;
    QString department;
    QString contact;
    QString readerType;
};
```

`ReaderAccountService`：

- `createReader(operatorSession, username, displayName, initialPassword, profile)`：仅管理员可调用；四个资料字段去除首尾空白后按账号规则校验，读者类型为空时使用 `普通读者`；证号被其他账号占用返回 `AccountError::ReaderCardTaken`。
- `updateReader(operatorSession, update)`：`ReaderUpdateInput` 在原有 `id/username/displayName/newPassword` 基础上增加上述四个资料字段；`newPassword` 为空时保留原密码哈希，修改密码时同样执行 6–72 位规则。证号冲突返回 `ReaderCardTaken`，用户名冲突返回 `UsernameTaken`。
- `listReaders()` 只返回 `role = 'reader'` 的账号并按用户名排序；`ReaderManagementPage` 的表格为“用户名、姓名、读者证号、院系/部门、联系方式、读者类型、状态”七列，搜索框同时匹配用户名、姓名和读者证号（去首尾空白，不区分大小写）。空资料列显示“未填写”，停用账号状态列显示“停用”，停用读者仍可被管理员检索和重新启用。
- 管理员界面对象名：`ReaderManagementPage`、`ReaderTable`、`ReaderSearchEdit`、`ReaderSearchButton`、`ReaderRefreshButton`、`CreateReaderButton`、`ReaderCountLabel`、`EditReaderButton`、`ToggleReaderButton`。新增/编辑弹窗 `ReaderEditorDialog` 的字段对象名为 `ReaderUsernameEdit`、`ReaderDisplayNameEdit`、`ReaderCardNoEdit`、`ReaderDepartmentEdit`、`ReaderContactEdit`、`ReaderTypeEdit`、`ReaderPasswordEdit`、`ReaderConfirmPasswordEdit`。

## SQLite 约定与旧库迁移

- `users.username` 唯一。
- `users.password_hash` 保存 `PasswordHasher::hashPassword()` 的完整字符串，不保存明文。
- `listReaders()` 只返回 `role = 'reader'` 的账号。
- `updateReader()` 在 `replacePassword = false` 时保留原密码哈希。
- 停用只修改 `is_active`，不删除账号和历史借阅记录。

`users` 新增字段（全部 `NOT NULL`）：

```sql
reader_card_no TEXT NOT NULL DEFAULT '' CHECK (length(reader_card_no) <= 32),
department     TEXT NOT NULL DEFAULT '' CHECK (length(department) <= 50),
contact        TEXT NOT NULL DEFAULT '' CHECK (length(contact) <= 64),
reader_type    TEXT NOT NULL DEFAULT '普通读者' CHECK (length(reader_type) <= 20)
```

读者证号唯一性由部分唯一索引保证，空字符串不参与唯一约束，因此未填写证号的读者可以有多个：

```sql
CREATE UNIQUE INDEX IF NOT EXISTS idx_users_reader_card_no
    ON users (reader_card_no) WHERE reader_card_no <> '';
```

建表脚本 `db/schema.sql` 只负责基础表结构，索引由 `LibraryDatabase` 的 `ensureReaderProfileColumns()` 统一创建。`LibraryDatabase::open()` 先执行完整的 `db/schema.sql`，再在同一个写事务中检查 `PRAGMA table_info(users)`，用 `ALTER TABLE users ADD COLUMN ...` 补齐旧库缺少的资料列，最后执行上面的 `CREATE UNIQUE INDEX IF NOT EXISTS`。这样：

- 新建库得到四个资料列和部分唯一索引；
- 旧版六列 `users` 库自动升级，原用户名、密码哈希、角色、启用状态和借阅记录保持不变；
- 重复打开同一数据库是幂等的；
- 对旧库不会在补列前贸然创建引用新列的索引。

升级前会生成 `<数据库名>.pre-upgrade.bak` 备份，保留升级前的结构和数据。集成时还专门覆盖了“上一版已有四列读者资料但尚无读者证号唯一索引”的数据库：首次打开先生成备份，再补齐部分唯一索引并保留资料；已有重复证号数据会被唯一索引拒绝写入，再次打开不产生新备份。详见 [四号模块测试记录](accounts-test-report.md) 的 `previousReleaseGainsReaderCardIndexAfterBackup`。

`SqliteAccountRepository` 不创建数据库、不执行建表语句，也不管理全局连接生命周期，避免与三号的数据库初始化重复。Qt SQLite 把空 `QString` 按 SQL `NULL` 绑定，仓储在写入前统一把空资料转换为非空空串，以满足 `NOT NULL` 和 CHECK 约束。

## 主程序接线

主程序初始化共享的 `QSqlDatabase` 后，将 `SqliteAccountRepository` 注入账号服务：

```cpp
SqliteAccountRepository accountRepository(database);
AuthService authService(accountRepository, passwordHasher);
ReaderAccountService readerService(accountRepository, passwordHasher, activeLoanChecker);
RegistrationService registrationService(accountRepository, passwordHasher);
LoginDialog loginDialog(authService, registrationService);
```

`ReaderAccountService` 的 `ActiveLoanChecker` 由借还业务模块注入，例如查询：

```sql
SELECT 1 FROM loans
WHERE reader_id = ? AND returned_at IS NULL
LIMIT 1;
```

业务接口接收 `UserSession`，至少检查 `session.isValid()`、`session.role` 和记录归属。界面不应自行拼接角色权限判断；读者服务层也再次检查管理员会话。

## 测试与截图

```powershell
# 在本仓库根目录，Qt 6.9.3 MinGW 环境
cmake --build <build> --target tst_accounts tst_accounts_ui
ctest --test-dir <build> -R "accounts" --output-on-failure
```

- `tests/accounts/tst_accounts.cpp`：账号规则、登录、管理员读者管理、注册流程与验证码边界、SQLite 仓储集成。
- `tests/accounts/tst_accounts_ui.cpp`：登录/注册卡片真实点击、验证码刷新、错误提示与焦点、管理员读者页七列展示/搜索、新增/编辑/重置密码弹窗、旧库迁移、重复证号；设置环境变量 `ACCOUNTS_SCREENSHOT_DIR` 时保存真实控件截图（需同时设置 `QT_QPA_PLATFORM=offscreen`、`QT_QPA_FONTDIR=C:/Windows/Fonts` 以获得中文字形）。
- 用例表、命令输出和限制见 [四号模块测试记录](accounts-test-report.md)，截图见 [docs/screenshots](screenshots/README.md)。

## 演示数据

以 `--demo` 启动时，应用在独立 SQLite 演示库中创建两个管理员和两个读者的课程演示账号，用户名和密码均为本人学号，姓名、账号和初始借阅见 [启动与联调](../README.md#启动与联调)。四人的读者证号、院系、联系方式初始为空，「读者类型」为普通读者；读者证号唯一性在演示库中同样生效，管理员可在「读者管理」继续补全资料。停用拦截由自动化测试的临时库夹具验证，默认演示库不再预置停用账号。旧演示库启动时自动迁移账号并保留借阅记录，详见 [数据库契约](database-contract.md#演示数据)。
