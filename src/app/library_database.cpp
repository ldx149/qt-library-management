#include "library_database.h"

#include "accounts/password_hasher.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QUuid>
#include <QVariant>

#include <iterator>

namespace {
constexpr int demoApplicationId = 0x5154444d; // QTDM

bool fail(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
    return false;
}

bool execute(const QSqlDatabase &database, const QString &statement, QString *error)
{
    QSqlQuery query(database);
    return query.exec(statement)
        || fail(error, QStringLiteral("数据库操作失败：%1").arg(query.lastError().text()));
}

bool hasColumn(const QSqlDatabase &database, const QString &table, const QString &column)
{
    QSqlQuery query(database);
    if (!query.exec(QStringLiteral("PRAGMA table_info(%1)").arg(table)))
        return false;
    while (query.next()) {
        if (query.value(1).toString().compare(column, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

// 旧库升级：schema.sql 使用 CREATE TABLE IF NOT EXISTS，不会给已有表补列。
bool ensureColumn(const QSqlDatabase &database, const QString &table, const QString &column,
                  const QString &definition, QString *error)
{
    if (hasColumn(database, table, column))
        return true;
    return execute(database,
                   QStringLiteral("ALTER TABLE %1 ADD COLUMN %2 %3")
                       .arg(table, column, definition),
                   error);
}

template <typename Write>
bool writeTransaction(const QSqlDatabase &database, QString *error, Write write)
{
    if (!execute(database, QStringLiteral("BEGIN IMMEDIATE"), error)) {
        return false;
    }
    if (write() && execute(database, QStringLiteral("COMMIT"), error)) {
        return true;
    }
    execute(database, QStringLiteral("ROLLBACK"), nullptr);
    return false;
}

std::optional<int> readInteger(const QSqlDatabase &database, const QString &sql, QString *error)
{
    QSqlQuery query(database);
    if (!query.exec(sql) || !query.next()) {
        fail(error, QStringLiteral("无法读取数据库状态：%1").arg(query.lastError().text()));
        return std::nullopt;
    }
    return query.value(0).toInt();
}

// Bundled scripts end each statement on its own line. A trigger extends through its END; line.
// The caller controls the transaction so that additional provisioning succeeds or rolls back with it.
std::optional<QStringList> readProvisioningScript(const QString &path, const QString &begin,
                                                  QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        fail(error, QStringLiteral("无法读取数据库脚本：%1").arg(path));
        return std::nullopt;
    }

    QStringList statements;
    QString statement;
    bool inTrigger = false;
    for (const QString &line : QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QStringLiteral("--"))) {
            continue;
        }
        if (statement.isEmpty()) {
            inTrigger = trimmed.startsWith(QStringLiteral("CREATE TRIGGER "), Qt::CaseInsensitive);
        }
        statement += trimmed + QLatin1Char('\n');
        const bool finished = inTrigger
            ? trimmed.compare(QStringLiteral("END;"), Qt::CaseInsensitive) == 0
            : trimmed.endsWith(QLatin1Char(';'));
        if (finished) {
            statements.append(statement.trimmed());
            statement.clear();
        }
    }
    if (!statement.isEmpty() || statements.size() < 4
        || statements.at(0) != QStringLiteral("PRAGMA foreign_keys = ON;")
        || statements.at(1) != begin + QLatin1Char(';')
        || statements.last() != QStringLiteral("COMMIT;")) {
        fail(error, QStringLiteral("数据库脚本的事务格式无效：%1").arg(path));
        return std::nullopt;
    }
    return statements.mid(2, statements.size() - 3);
}

bool executeScript(const QSqlDatabase &database, const QStringList &statements, QString *error)
{
    for (const QString &statement : statements) {
        if (!execute(database, statement, error)) {
            return false;
        }
    }
    return true;
}

// 建表脚本只负责空白库；旧库在这里补齐字段并回填数据。每个步骤均可在同一事务内重复执行。
bool migrateSchema(const QSqlDatabase &database, QString *error)
{
    const struct ColumnUpgrade {
        const char *table;
        const char *column;
        const char *definition;
    } upgrades[] = {
        {"books", "category_id", "INTEGER REFERENCES categories (id) ON DELETE RESTRICT"},
        {"books", "isbn", "TEXT NOT NULL DEFAULT '' CHECK (length(isbn) <= 32)"},
        {"books", "publisher", "TEXT NOT NULL DEFAULT '' CHECK (length(publisher) <= 100)"},
        {"books", "publish_year", "INTEGER CHECK (publish_year IS NULL OR (typeof(publish_year) = 'integer' AND publish_year BETWEEN 1000 AND 2100))"},
        {"books", "location", "TEXT NOT NULL DEFAULT '' CHECK (length(location) <= 64)"},
        {"users", "reader_card_no", "TEXT NOT NULL DEFAULT '' CHECK (length(reader_card_no) <= 32)"},
        {"users", "department", "TEXT NOT NULL DEFAULT '' CHECK (length(department) <= 50)"},
        {"users", "contact", "TEXT NOT NULL DEFAULT '' CHECK (length(contact) <= 64)"},
        {"users", "reader_type", "TEXT NOT NULL DEFAULT '普通读者' CHECK (length(reader_type) <= 20)"},
        {"loans", "due_at", "TEXT"},
        {"loans", "operator_id", "INTEGER REFERENCES users (id) ON DELETE RESTRICT"},
        {"loans", "return_operator_id", "INTEGER REFERENCES users (id) ON DELETE RESTRICT"},
        {"loans", "borrowed_by", "INTEGER REFERENCES users (id) ON DELETE SET NULL"},
        {"loans", "returned_by", "INTEGER REFERENCES users (id) ON DELETE SET NULL"},
    };
    for (const auto &upgrade : upgrades) {
        if (!ensureColumn(database, QString::fromLatin1(upgrade.table),
                          QString::fromLatin1(upgrade.column),
                          QString::fromUtf8(upgrade.definition), error)) {
            return false;
        }
    }
    return execute(database, QStringLiteral(
                       "UPDATE books SET category_id = 1 WHERE category_id IS NULL"), error)
        && execute(database, QStringLiteral(
                       "UPDATE loans SET due_at = strftime('%Y-%m-%dT%H:%M:%SZ', borrowed_at, '+30 days') "
                       "WHERE due_at IS NULL"), error)
        && execute(database, QStringLiteral(
                       "UPDATE loans SET borrowed_by = COALESCE(borrowed_by, operator_id, reader_id) "
                       "WHERE borrowed_by IS NULL"), error)
        && execute(database, QStringLiteral(
                       "UPDATE loans SET returned_by = COALESCE(returned_by, return_operator_id, reader_id) "
                       "WHERE returned_at IS NOT NULL AND returned_by IS NULL"), error)
        && execute(database, QStringLiteral(
                       "UPDATE loans SET operator_id = borrowed_by "
                       "WHERE operator_id IS NULL AND borrowed_by IS NOT NULL "
                       "AND borrowed_by <> reader_id"), error)
        && execute(database, QStringLiteral(
                       "UPDATE loans SET return_operator_id = returned_by "
                       "WHERE return_operator_id IS NULL AND returned_at IS NOT NULL "
                       "AND returned_by IS NOT NULL AND returned_by <> reader_id"), error)
        && execute(database, QStringLiteral(
                       "CREATE INDEX IF NOT EXISTS loans_due_open ON loans (due_at) "
                       "WHERE returned_at IS NULL"), error)
        // 非空读者证号唯一；空字符串表示资料未填写，不占用证号。
        && execute(database, QStringLiteral(
                       "CREATE UNIQUE INDEX IF NOT EXISTS idx_users_reader_card_no "
                       "ON users (reader_card_no) WHERE reader_card_no <> ''"), error);
}

bool needsSchemaUpgrade(const QSqlDatabase &database, bool *needed, QString *error)
{
    *needed = false;
    QSqlQuery tables(database);
    if (!tables.exec(QStringLiteral("SELECT name FROM sqlite_master WHERE type = 'table'"))) {
        return fail(error, QStringLiteral("无法检查数据库版本：%1").arg(tables.lastError().text()));
    }
    QSet<QString> existing;
    while (tables.next()) {
        existing.insert(tables.value(0).toString());
    }
    const bool hasCoreTable = existing.contains(QStringLiteral("books"))
        || existing.contains(QStringLiteral("users")) || existing.contains(QStringLiteral("loans"));
    if (!hasCoreTable) {
        return true; // 全新数据库只建表，不需要备份。
    }
    if (!existing.contains(QStringLiteral("categories"))) {
        *needed = true;
        return true;
    }
    const struct RequiredColumn {
        const char *table;
        const char *column;
    } required[] = {
        {"books", "category_id"}, {"books", "isbn"}, {"books", "publisher"},
        {"books", "publish_year"}, {"books", "location"},
        {"users", "reader_card_no"}, {"users", "department"}, {"users", "contact"},
        {"users", "reader_type"},
        {"loans", "due_at"}, {"loans", "operator_id"}, {"loans", "return_operator_id"},
        {"loans", "borrowed_by"}, {"loans", "returned_by"},
    };
    for (const auto &entry : required) {
        const QString table = QString::fromLatin1(entry.table);
        if (!existing.contains(table)) {
            continue;
        }
        QSqlQuery info(database);
        if (!info.exec(QStringLiteral("PRAGMA table_info(%1)").arg(table))) {
            return fail(error, QStringLiteral("无法检查数据库版本：%1").arg(info.lastError().text()));
        }
        bool found = false;
        const QString column = QString::fromLatin1(entry.column);
        while (info.next()) {
            if (info.value(1).toString() == column) {
                found = true;
                break;
            }
        }
        if (!found) {
            *needed = true;
            return true;
        }
    }
    // 已有库可能包含全部资料列，却还没有读者证号部分唯一索引。
    QSqlQuery readerCardIndex(database);
    if (!readerCardIndex.exec(QStringLiteral(
            "SELECT 1 FROM sqlite_master WHERE type = 'index' "
            "AND name = 'idx_users_reader_card_no'"))) {
        return fail(error, QStringLiteral("无法检查数据库版本：%1")
                                .arg(readerCardIndex.lastError().text()));
    }
    if (!readerCardIndex.next()) {
        *needed = true;
    }
    return true;
}

QString nextBackupPath(const QString &databasePath)
{
    const QString base = QFileInfo(databasePath).absoluteFilePath()
        + QStringLiteral(".pre-upgrade.bak");
    if (!QFileInfo::exists(base)) {
        return base;
    }
    for (int suffix = 2;; ++suffix) {
        const QString candidate = base + QStringLiteral(".%1").arg(suffix);
        if (!QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
}

bool createSqliteBackup(const QSqlDatabase &database, const QString &targetPath, QString *error)
{
    QString escaped = targetPath;
    escaped.replace(QLatin1Char('\''), QStringLiteral("''"));
    QSqlQuery query(database);
    if (!query.exec(QStringLiteral("VACUUM INTO '%1'").arg(escaped))) {
        return fail(error, QStringLiteral("数据库升级前备份失败：%1").arg(query.lastError().text()));
    }
    const QFileInfo backup(targetPath);
    if (!backup.exists() || backup.size() <= 0) {
        return fail(error, QStringLiteral("数据库升级前备份失败：未生成备份文件。"));
    }
    return true;
}

bool setDemoPassword(const QSqlDatabase &database, const QString &username, const QString &hash,
                     QString *error)
{
    QSqlQuery query(database);
    if (!query.prepare(QStringLiteral(
            "UPDATE users SET password_hash = ? WHERE username = ? AND password_hash = ?"))) {
        return fail(error, QStringLiteral("无法设置演示账号密码：%1").arg(query.lastError().text()));
    }
    query.addBindValue(hash);
    query.addBindValue(username);
    query.addBindValue(QStringLiteral("!demo-login-unconfigured!"));
    if (!query.exec() || query.numRowsAffected() != 1) {
        return fail(error, QStringLiteral("无法设置演示账号密码：%1").arg(username));
    }
    return true;
}

struct DemoAccountUpgrade {
    int id;
    const char *legacyUsername;
    const char *username;
    const char *displayName;
    const char *role;
    int isActive;
};

constexpr DemoAccountUpgrade demoAccountUpgrades[] = {
    {1, "demo-admin", "25334162", "张永昌", "admin", 1},
    {2, "demo-reader-a", "25334044", "洪祥", "reader", 1},
    {3, "demo-reader-b", "25334063", "梁健飞", "reader", 1},
    {4, "demo-reader-disabled", "24322075", "廖达雄", "admin", 1},
};

// 旧版演示库已经写入 application_id，但仍使用旧的四个演示身份。升级时保留
// 原有 id 与业务数据，让外键和借阅历史继续有效；完成后旧用户名不再存在，
// 因此重复启动只会返回成功，不会覆盖之后修改的密码或资料。
bool upgradeLegacyDemoAccounts(const QSqlDatabase &database, const PasswordHasher &passwordHasher,
                               QString *error)
{
    int legacyAccounts = 0;
    for (const auto &account : demoAccountUpgrades) {
        QSqlQuery check(database);
        if (!check.prepare(QStringLiteral(
                "SELECT 1 FROM users WHERE id = ? AND username = ?"))) {
            return fail(error, QStringLiteral("无法检查演示账号：%1")
                                   .arg(check.lastError().text()));
        }
        check.addBindValue(account.id);
        check.addBindValue(QString::fromUtf8(account.legacyUsername));
        if (!check.exec()) {
            return fail(error, QStringLiteral("无法检查演示账号：%1")
                                   .arg(check.lastError().text()));
        }
        if (check.next()) {
            ++legacyAccounts;
        }
    }
    if (legacyAccounts == 0) {
        return true; // 已是当前演示账号，或由调用方自行维护的其他演示库。
    }
    if (legacyAccounts != static_cast<int>(std::size(demoAccountUpgrades))) {
        return fail(error, QStringLiteral("旧版演示账号不完整，无法自动更新演示身份。"));
    }

    for (const auto &account : demoAccountUpgrades) {
        const QString username = QString::fromUtf8(account.username);
        QSqlQuery collision(database);
        if (!collision.prepare(QStringLiteral(
                "SELECT 1 FROM users WHERE username = ? AND id <> ?"))) {
            return fail(error, QStringLiteral("无法检查演示用户名：%1")
                                   .arg(collision.lastError().text()));
        }
        collision.addBindValue(username);
        collision.addBindValue(account.id);
        if (!collision.exec()) {
            return fail(error, QStringLiteral("无法检查演示用户名：%1")
                                   .arg(collision.lastError().text()));
        }
        if (collision.next()) {
            return fail(error, QStringLiteral("无法更新演示账号：用户名 %1 已被其他账号占用。")
                                   .arg(username));
        }
    }

    // 原 4 号是停用读者，只可能持有已归还的历史记录。新 4 号将是管理员，
    // 因此把这段借阅历史归到仍为读者的 2 号，并同步自助借还的经办人字段。
    QSqlQuery reassign(database);
    if (!reassign.exec(QStringLiteral(
            "UPDATE loans SET reader_id = 2, "
            "borrowed_by = CASE WHEN borrowed_by = 4 THEN 2 ELSE borrowed_by END, "
            "returned_by = CASE WHEN returned_by = 4 THEN 2 ELSE returned_by END "
            "WHERE reader_id = 4"))) {
        return fail(error, QStringLiteral("无法迁移旧演示借阅历史：%1")
                               .arg(reassign.lastError().text()));
    }

    for (const auto &account : demoAccountUpgrades) {
        const QString username = QString::fromUtf8(account.username);
        QSqlQuery update(database);
        if (!update.prepare(QStringLiteral(
                "UPDATE users SET username = ?, display_name = ?, password_hash = ?, "
                "role = ?, is_active = ?, reader_card_no = '', department = '', contact = '', "
                "reader_type = '普通读者' WHERE id = ? AND username = ?"))) {
            return fail(error, QStringLiteral("无法更新演示账号：%1")
                                   .arg(update.lastError().text()));
        }
        update.addBindValue(username);
        update.addBindValue(QString::fromUtf8(account.displayName));
        update.addBindValue(passwordHasher.hashPassword(username));
        update.addBindValue(QString::fromUtf8(account.role));
        update.addBindValue(account.isActive);
        update.addBindValue(account.id);
        update.addBindValue(QString::fromUtf8(account.legacyUsername));
        if (!update.exec() || update.numRowsAffected() != 1) {
            return fail(error, QStringLiteral("无法更新演示账号：%1").arg(username));
        }
    }
    return true;
}

bool upgradeDemoBookCategories(const QSqlDatabase &database, QString *error)
{
    const QStringList statements = {
        QStringLiteral(
            "INSERT OR IGNORE INTO categories (id, name) VALUES "
            "(2, '武侠'), (3, '世界名著'), (4, '科幻文学'), (5, '文学'), (6, '历史')"),
        QStringLiteral("UPDATE books SET category_id = 4 "
                       "WHERE code = 'DEMO-001' AND category_id = 1"),
        QStringLiteral("UPDATE books SET category_id = 5 "
                       "WHERE code = 'DEMO-002' AND category_id = 1"),
        QStringLiteral("UPDATE books SET category_id = 6 "
                       "WHERE code = 'DEMO-003' AND category_id = 1"),
        QStringLiteral("UPDATE books SET category_id = 2 "
                       "WHERE code LIKE 'JINYONG-%' AND category_id = 1"),
        QStringLiteral("UPDATE books SET category_id = 3 "
                       "WHERE code LIKE 'CLASSIC-%' AND category_id = 1"),
    };
    for (const QString &statement : statements) {
        if (!execute(database, statement, error)) {
            return false;
        }
    }
    return true;
}
} // namespace

LibraryDatabase::~LibraryDatabase()
{
    close();
}

bool LibraryDatabase::open(const QString &databasePath, QString *error)
{
    m_lastBackupPath.clear();
    if (m_database.isOpen()) {
        return fail(error, QStringLiteral("数据库已打开。"));
    }
    if (databasePath.isEmpty()
        || (databasePath != QStringLiteral(":memory:")
            && !QDir().mkpath(QFileInfo(databasePath).absolutePath()))) {
        return fail(error, QStringLiteral("无法创建数据库目录。"));
    }
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        return fail(error, QStringLiteral("缺少 Qt SQLite 驱动。"));
    }

    m_connectionName = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_database.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
    m_database.setDatabaseName(databasePath);
    if (!m_database.open()) {
        fail(error, QStringLiteral("无法打开数据库：%1").arg(m_database.lastError().text()));
        close();
        return false;
    }

    if (!execute(m_database, QStringLiteral("PRAGMA foreign_keys = ON"), error)) {
        close();
        return false;
    }
    const auto foreignKeys = readInteger(m_database, QStringLiteral("PRAGMA foreign_keys"), error);
    if (!foreignKeys || *foreignKeys != 1) {
        fail(error, QStringLiteral("SQLite 外键检查未启用。"));
        close();
        return false;
    }

    bool upgradeNeeded = false;
    if (!needsSchemaUpgrade(m_database, &upgradeNeeded, error)) {
        close();
        return false;
    }
    if (upgradeNeeded && databasePath != QStringLiteral(":memory:")) {
        const QString backupPath = nextBackupPath(databasePath);
        if (!createSqliteBackup(m_database, backupPath, error)) {
            close();
            return false;
        }
        m_lastBackupPath = backupPath;
    }

    const auto schema = readProvisioningScript(QStringLiteral(":/database/schema.sql"),
                                               QStringLiteral("BEGIN"), error);
    if (!schema || !writeTransaction(m_database, error, [&] {
            return executeScript(m_database, *schema, error)
                && migrateSchema(m_database, error);
        })) {
        close();
        return false;
    }

    return true;
}

void LibraryDatabase::close()
{
    if (!m_connectionName.isEmpty()) {
        m_database.close();
        m_database = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
        m_connectionName.clear();
    }
}

QSqlDatabase LibraryDatabase::database() const
{
    return m_database;
}

QString LibraryDatabase::lastBackupPath() const
{
    return m_lastBackupPath;
}

std::optional<bool> LibraryDatabase::hasUsers(QString *error) const
{
    if (!m_database.isOpen()) {
        fail(error, QStringLiteral("数据库尚未打开。"));
        return std::nullopt;
    }
    const auto result = readInteger(m_database, QStringLiteral("SELECT EXISTS (SELECT 1 FROM users)"),
                                    error);
    if (!result) {
        return std::nullopt;
    }
    return *result != 0;
}

bool LibraryDatabase::createInitialAdmin(const QString &username, const QString &passwordHash,
                                         QString *error)
{
    const QString login = username.trimmed();
    if (!m_database.isOpen() || login.isEmpty() || passwordHash.isEmpty()) {
        return fail(error, QStringLiteral("管理员初始化参数无效。"));
    }
    QSqlQuery query(m_database);
    if (!query.prepare(QStringLiteral(
            "INSERT INTO users (username, display_name, password_hash, role, is_active) "
            "SELECT ?, ?, ?, 'admin', 1 WHERE NOT EXISTS (SELECT 1 FROM users)"))) {
        return fail(error, QStringLiteral("无法创建管理员：%1").arg(query.lastError().text()));
    }
    query.addBindValue(login);
    query.addBindValue(QStringLiteral("系统管理员"));
    query.addBindValue(passwordHash);
    if (!query.exec()) {
        return fail(error, QStringLiteral("无法创建管理员：%1").arg(query.lastError().text()));
    }
    if (query.numRowsAffected() != 1) {
        return fail(error, QStringLiteral("已有用户，无法再次创建初始管理员。"));
    }
    return true;
}

bool LibraryDatabase::seedDemo(const PasswordHasher &passwordHasher, QString *error)
{
    if (!m_database.isOpen()) {
        return fail(error, QStringLiteral("数据库尚未打开。"));
    }
    return writeTransaction(m_database, error, [&] {
        const auto appId = readInteger(m_database, QStringLiteral("PRAGMA application_id"), error);
        if (!appId) {
            return false;
        }
        if (*appId == demoApplicationId) {
            return upgradeLegacyDemoAccounts(m_database, passwordHasher, error)
                && upgradeDemoBookCategories(m_database, error);
        }

        const auto hasData = readInteger(m_database, QStringLiteral(
            "SELECT EXISTS (SELECT 1 FROM users) OR EXISTS (SELECT 1 FROM books) "
            "OR EXISTS (SELECT 1 FROM loans)"), error);
        if (!hasData) {
            return false;
        }
        if (*appId != 0 || *hasData) {
            return fail(error, QStringLiteral("此数据库已有数据，演示数据需要一个空白数据库。"));
        }

        const auto statements = readProvisioningScript(QStringLiteral(":/database/demo-data.sql"),
                                                        QStringLiteral("BEGIN IMMEDIATE"), error);
        if (!statements || !executeScript(m_database, *statements, error)) {
            return false;
        }

        for (const auto &account : demoAccountUpgrades) {
            const QString username = QString::fromUtf8(account.username);
            if (!setDemoPassword(m_database, username,
                                 passwordHasher.hashPassword(username), error)) {
                return false;
            }
        }
        return execute(m_database, QStringLiteral("PRAGMA application_id = %1").arg(demoApplicationId),
                       error);
    });
}
