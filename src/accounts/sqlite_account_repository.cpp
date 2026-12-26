#include "sqlite_account_repository.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <QDebug>

namespace {
constexpr auto kSelectColumns =
    "id, username, display_name, password_hash, role, is_active, "
    "reader_card_no, department, contact, reader_type";

AccountOperationResult storageFailure()
{
    return AccountOperationResult::failure(AccountError::Storage,
                                           QStringLiteral("账号数据保存失败，请稍后重试"));
}

std::optional<AccountRecord> readAccount(const QSqlQuery &query)
{
    const auto role = roleFromString(query.value(4).toString());
    if (!role) {
        qWarning() << "Unknown account role:" << query.value(4).toString();
        return std::nullopt;
    }

    AccountRecord account;
    account.id = query.value(0).toInt();
    account.username = query.value(1).toString();
    account.displayName = query.value(2).toString();
    account.passwordHash = query.value(3).toString();
    account.role = *role;
    account.isActive = query.value(5).toInt() != 0;
    account.readerCardNo = query.value(6).toString();
    account.department = query.value(7).toString();
    account.contact = query.value(8).toString();
    account.readerType = query.value(9).toString();
    return account;
}

bool isUniqueConstraintError(const QSqlError &error)
{
    return error.databaseText().contains(QStringLiteral("UNIQUE"), Qt::CaseInsensitive)
           || error.text().contains(QStringLiteral("UNIQUE"), Qt::CaseInsensitive);
}

bool isReaderCardUniqueConstraintError(const QSqlError &error)
{
    return isUniqueConstraintError(error)
        && (error.databaseText().contains(QStringLiteral("reader_card_no"))
            || error.text().contains(QStringLiteral("reader_card_no")));
}

AccountOperationResult uniqueConstraintFailure()
{
    return AccountOperationResult::failure(AccountError::UsernameTaken,
                                           QStringLiteral("该用户名已被使用"));
}

// QString() (null) is bound as SQL NULL by the SQLite driver, while the optional
// profile columns are NOT NULL DEFAULT ''. Normalize null strings to empty text.
QString nonNullText(const QString &value)
{
    return value.isNull() ? QStringLiteral("") : value;
}
} // namespace

SqliteAccountRepository::SqliteAccountRepository(const QSqlDatabase &database)
    : m_database(database)
{
}

std::optional<AccountRecord> SqliteAccountRepository::findByUsername(
    const QString &username) const
{
    if (!isReady()) {
        return std::nullopt;
    }

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT %1 FROM users WHERE username = ? LIMIT 1")
                      .arg(QString::fromLatin1(kSelectColumns)));
    query.addBindValue(username);
    if (!query.exec()) {
        qWarning() << "Failed to find account by username:" << query.lastError().text();
        return std::nullopt;
    }
    if (!query.next()) {
        return std::nullopt;
    }
    return readAccount(query);
}

std::optional<AccountRecord> SqliteAccountRepository::findById(int id) const
{
    if (!isReady()) {
        return std::nullopt;
    }

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT %1 FROM users WHERE id = ? LIMIT 1")
                      .arg(QString::fromLatin1(kSelectColumns)));
    query.addBindValue(id);
    if (!query.exec()) {
        qWarning() << "Failed to find account by id:" << query.lastError().text();
        return std::nullopt;
    }
    if (!query.next()) {
        return std::nullopt;
    }
    return readAccount(query);
}

std::optional<AccountRecord> SqliteAccountRepository::findByReaderCardNo(
    const QString &readerCardNo) const
{
    if (!isReady() || readerCardNo.isEmpty()) {
        return std::nullopt;
    }

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT %1 FROM users "
                                 "WHERE reader_card_no = ? AND reader_card_no <> '' LIMIT 1")
                      .arg(QString::fromLatin1(kSelectColumns)));
    query.addBindValue(readerCardNo);
    if (!query.exec()) {
        qWarning() << "Failed to find account by reader card number:" << query.lastError().text();
        return std::nullopt;
    }
    if (!query.next()) {
        return std::nullopt;
    }
    return readAccount(query);
}

QList<AccountRecord> SqliteAccountRepository::listReaders() const
{
    QList<AccountRecord> readers;
    if (!isReady()) {
        return readers;
    }

    QSqlQuery query(m_database);
    query.prepare(
        QStringLiteral("SELECT %1 FROM users WHERE role = 'reader' ORDER BY username")
            .arg(QString::fromLatin1(kSelectColumns)));
    if (!query.exec()) {
        qWarning() << "Failed to list reader accounts:" << query.lastError().text();
        return readers;
    }
    while (query.next()) {
        if (const auto account = readAccount(query)) {
            readers.append(*account);
        }
    }
    return readers;
}

QList<AccountRecord> SqliteAccountRepository::listActiveReaders() const
{
    QList<AccountRecord> readers;
    if (!isReady()) {
        return readers;
    }

    QSqlQuery query(m_database);
    query.prepare(
        QStringLiteral("SELECT %1 FROM users WHERE role = 'reader' AND is_active = 1 "
                       "ORDER BY username")
            .arg(QString::fromLatin1(kSelectColumns)));
    if (!query.exec()) {
        qWarning() << "Failed to list active reader accounts:" << query.lastError().text();
        return readers;
    }
    while (query.next()) {
        if (const auto account = readAccount(query)) {
            readers.append(*account);
        }
    }
    return readers;
}

AccountOperationResult SqliteAccountRepository::createReader(const AccountRecord &account)
{
    if (!isReady()) {
        return storageFailure();
    }
    if (findByUsername(account.username)) {
        return AccountOperationResult::failure(AccountError::UsernameTaken,
                                               QStringLiteral("该用户名已被使用"));
    }
    if (findByReaderCardNo(account.readerCardNo)) {
        return AccountOperationResult::failure(AccountError::ReaderCardTaken,
                                               QStringLiteral("该读者证号已被使用"));
    }

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "INSERT INTO users "
        "(username, display_name, password_hash, role, is_active, "
        "reader_card_no, department, contact, reader_type) "
        "VALUES (?, ?, ?, 'reader', ?, ?, ?, ?, ?)"));
    query.addBindValue(account.username);
    query.addBindValue(account.displayName);
    query.addBindValue(account.passwordHash);
    query.addBindValue(account.isActive ? 1 : 0);
    query.addBindValue(nonNullText(account.readerCardNo));
    query.addBindValue(nonNullText(account.department));
    query.addBindValue(nonNullText(account.contact));
    query.addBindValue(nonNullText(account.readerType));
    if (!query.exec()) {
        if (isReaderCardUniqueConstraintError(query.lastError())) {
            return AccountOperationResult::failure(AccountError::ReaderCardTaken,
                                                   QStringLiteral("该读者证号已被使用"));
        }
        if (isUniqueConstraintError(query.lastError())) {
            return uniqueConstraintFailure();
        }
        qWarning() << "Failed to create reader account:" << query.lastError().text();
        return storageFailure();
    }
    return AccountOperationResult::success();
}

AccountOperationResult SqliteAccountRepository::updateReader(const AccountRecord &account,
                                                            bool replacePassword)
{
    if (!isReady()) {
        return storageFailure();
    }
    if (!findById(account.id)) {
        return AccountOperationResult::failure(AccountError::NotFound,
                                               QStringLiteral("未找到该读者账号"));
    }

    QSqlQuery query(m_database);
    if (replacePassword) {
        query.prepare(QStringLiteral(
            "UPDATE users SET username = ?, display_name = ?, password_hash = ?, "
            "reader_card_no = ?, department = ?, contact = ?, reader_type = ? "
            "WHERE id = ? AND role = 'reader'"));
        query.addBindValue(account.username);
        query.addBindValue(account.displayName);
        query.addBindValue(account.passwordHash);
        query.addBindValue(nonNullText(account.readerCardNo));
        query.addBindValue(nonNullText(account.department));
        query.addBindValue(nonNullText(account.contact));
        query.addBindValue(nonNullText(account.readerType));
        query.addBindValue(account.id);
    } else {
        query.prepare(QStringLiteral(
            "UPDATE users SET username = ?, display_name = ?, "
            "reader_card_no = ?, department = ?, contact = ?, reader_type = ? "
            "WHERE id = ? AND role = 'reader'"));
        query.addBindValue(account.username);
        query.addBindValue(account.displayName);
        query.addBindValue(nonNullText(account.readerCardNo));
        query.addBindValue(nonNullText(account.department));
        query.addBindValue(nonNullText(account.contact));
        query.addBindValue(nonNullText(account.readerType));
        query.addBindValue(account.id);
    }

    if (!query.exec()) {
        if (isReaderCardUniqueConstraintError(query.lastError())) {
            return AccountOperationResult::failure(AccountError::ReaderCardTaken,
                                                   QStringLiteral("该读者证号已被使用"));
        }
        if (isUniqueConstraintError(query.lastError())) {
            return uniqueConstraintFailure();
        }
        qWarning() << "Failed to update reader account:" << query.lastError().text();
        return storageFailure();
    }
    return AccountOperationResult::success();
}

AccountOperationResult SqliteAccountRepository::setReaderActive(int id, bool isActive)
{
    if (!isReady()) {
        return storageFailure();
    }
    if (!findById(id)) {
        return AccountOperationResult::failure(AccountError::NotFound,
                                               QStringLiteral("未找到该读者账号"));
    }

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "UPDATE users SET is_active = ? WHERE id = ? AND role = 'reader'"));
    query.addBindValue(isActive ? 1 : 0);
    query.addBindValue(id);
    if (!query.exec()) {
        if (query.lastError().databaseText().contains(QStringLiteral("reader_has_active_loans"))) {
            return AccountOperationResult::failure(
                AccountError::ActiveLoans,
                QStringLiteral("该读者仍有未归还图书，归还后再停用账号"));
        }
        qWarning() << "Failed to update reader status:" << query.lastError().text();
        return storageFailure();
    }
    return AccountOperationResult::success();
}

bool SqliteAccountRepository::isReady() const
{
    if (m_database.isValid() && m_database.isOpen()) {
        return true;
    }
    qWarning() << "Account database is not open";
    return false;
}
