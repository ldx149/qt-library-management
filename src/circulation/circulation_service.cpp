#include "circulation_service.h"

#include <QDateTime>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <utility>

namespace {

class SqlTransaction
{
public:
    enum class Mode { Read, Write };

    SqlTransaction(const QSqlDatabase &database, Mode mode)
        : m_database(database)
    {
        if (m_database.isOpen()) {
            QSqlQuery query(m_database);
            m_active = query.exec(mode == Mode::Write ? QStringLiteral("BEGIN IMMEDIATE")
                                                      : QStringLiteral("BEGIN"));
        }
    }

    ~SqlTransaction()
    {
        if (m_active) {
            QSqlQuery query(m_database);
            query.exec(QStringLiteral("ROLLBACK"));
        }
    }

    bool started() const { return m_active; }

    bool commit()
    {
        QSqlQuery query(m_database);
        if (!query.exec(QStringLiteral("COMMIT")))
            return false;
        m_active = false;
        return true;
    }

private:
    QSqlDatabase m_database;
    bool m_active = false;
};

OperationResult databaseError()
{
    return OperationResult::failure(BusinessError::DatabaseError,
                                    QStringLiteral("数据库操作失败，请重试"));
}

OperationResult checkSession(const QSqlDatabase &database,
                             const UserSession &session, bool readerOnly)
{
    const auto sessionExpired = OperationResult::failure(
        BusinessError::NotAuthenticated, QStringLiteral("登录状态已失效，请重新登录"));
    if (!session.isValid() || (!session.isAdmin() && !session.isReader()))
        return sessionExpired;

    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT role, is_active FROM users WHERE id = ?"));
    query.addBindValue(session.userId);
    if (!query.exec())
        return databaseError();
    if (!query.next())
        return query.lastError().isValid() ? databaseError() : sessionExpired;
    if (!query.value(1).toBool())
        return OperationResult::failure(BusinessError::AccountDisabled,
                                        QStringLiteral("当前账号已停用"));

    const QString expectedRole = session.isAdmin() ? QStringLiteral("admin")
                                                    : QStringLiteral("reader");
    if (query.value(0).toString() != expectedRole || (readerOnly && !session.isReader()))
        return OperationResult::failure(BusinessError::PermissionDenied,
                                        QStringLiteral("当前账号无权执行此操作"));
    return OperationResult::success();
}

OperationResult checkAdmin(const QSqlDatabase &database, const UserSession &session)
{
    const auto access = checkSession(database, session, false);
    if (!access.ok())
        return access;
    if (!session.isAdmin()) {
        return OperationResult::failure(BusinessError::PermissionDenied,
                                        QStringLiteral("仅管理员可以办理借还"));
    }
    return OperationResult::success();
}

// 管理员代借时的读者目标校验：必须存在、角色为读者、账号未停用。
OperationResult checkBorrowTarget(const QSqlDatabase &database, int readerId)
{
    if (readerId <= 0) {
        return OperationResult::failure(BusinessError::InvalidArgument,
                                        QStringLiteral("请先选择读者"));
    }

    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT role, is_active FROM users WHERE id = ?"));
    query.addBindValue(readerId);
    if (!query.exec())
        return databaseError();
    if (!query.next()) {
        if (query.lastError().isValid())
            return databaseError();
        return OperationResult::failure(BusinessError::NotFound,
                                        QStringLiteral("未找到该读者"));
    }
    if (query.value(0).toString() != QStringLiteral("reader")) {
        return OperationResult::failure(BusinessError::PermissionDenied,
                                        QStringLiteral("只能为读者办理借阅"));
    }
    if (!query.value(1).toBool()) {
        return OperationResult::failure(BusinessError::AccountDisabled,
                                        QStringLiteral("该读者已停用，无法办理借阅"));
    }
    return OperationResult::success();
}

QString currentUtc()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

QString localIsoTime(const QString &timestamp)
{
    const auto time = QDateTime::fromString(timestamp, Qt::ISODate);
    return time.isValid() ? time.toLocalTime().toString(Qt::ISODate) : timestamp;
}

// 借出核心逻辑：调用方负责开启事务、校验操作者权限与（代借时）读者目标。
OperationResult borrowInternal(const QSqlDatabase &database, int readerId, int bookId,
                               int operatorId)
{
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT is_active, available_count FROM books WHERE id = ?"));
    query.addBindValue(bookId);
    if (!query.exec())
        return databaseError();
    if (!query.next()) {
        if (query.lastError().isValid())
            return databaseError();
        return OperationResult::failure(BusinessError::NotFound, QStringLiteral("未找到该图书"));
    }
    if (!query.value(0).toBool())
        return OperationResult::failure(BusinessError::BookInactive,
                                        QStringLiteral("该图书已下架"));
    const int available = query.value(1).toInt();
    query.finish();

    query.prepare(QStringLiteral(
        "SELECT 1 FROM loans WHERE reader_id = ? AND book_id = ? AND returned_at IS NULL"));
    query.addBindValue(readerId);
    query.addBindValue(bookId);
    if (!query.exec())
        return databaseError();
    if (query.next()) {
        return OperationResult::failure(BusinessError::DuplicateLoan,
                                        QStringLiteral("该图书已有未归还的借阅记录"));
    }
    if (query.lastError().isValid())
        return databaseError();
    query.finish();

    if (available <= 0)
        return OperationResult::failure(BusinessError::NoStock, QStringLiteral("暂无可借库存"));

    query.prepare(QStringLiteral(
        "UPDATE books SET available_count = available_count - 1 "
        "WHERE id = ? AND is_active = 1 AND available_count > 0"));
    query.addBindValue(bookId);
    if (!query.exec() || query.numRowsAffected() != 1)
        return databaseError();
    query.finish();

    query.prepare(QStringLiteral(
        "INSERT INTO loans (book_id, reader_id, borrowed_at, borrowed_by) VALUES (?, ?, ?, ?)"));
    query.addBindValue(bookId);
    query.addBindValue(readerId);
    query.addBindValue(currentUtc());
    query.addBindValue(operatorId);
    if (!query.exec() || query.numRowsAffected() != 1)
        return databaseError();
    query.finish();

    return OperationResult::success();
}

// 归还核心逻辑：requiredReaderId 为 0 表示管理员代还（不校验记录归属）。
OperationResult returnInternal(const QSqlDatabase &database, int loanId, int requiredReaderId,
                               int operatorId)
{
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT book_id, reader_id, returned_at FROM loans WHERE id = ?"));
    query.addBindValue(loanId);
    if (!query.exec())
        return databaseError();
    if (!query.next()) {
        if (query.lastError().isValid())
            return databaseError();
        return OperationResult::failure(BusinessError::NotFound,
                                        QStringLiteral("未找到该借阅记录"));
    }
    const int bookId = query.value(0).toInt();
    const int readerId = query.value(1).toInt();
    const bool alreadyReturned = !query.isNull(2);
    query.finish();

    if (requiredReaderId != 0 && readerId != requiredReaderId) {
        return OperationResult::failure(BusinessError::LoanNotOwned,
                                        QStringLiteral("只能归还自己的借阅记录"));
    }
    if (alreadyReturned) {
        return OperationResult::failure(BusinessError::AlreadyReturned,
                                        QStringLiteral("该借阅记录已归还"));
    }

    // 系统时间回拨时，归还时间至少等于借出时间。
    query.prepare(QStringLiteral(
        "UPDATE loans SET returned_at = MAX(borrowed_at, ?), returned_by = ? "
        "WHERE id = ? AND reader_id = ? AND returned_at IS NULL"));
    query.addBindValue(currentUtc());
    query.addBindValue(operatorId);
    query.addBindValue(loanId);
    query.addBindValue(readerId);
    if (!query.exec() || query.numRowsAffected() != 1)
        return databaseError();
    query.finish();

    query.prepare(QStringLiteral(
        "UPDATE books SET available_count = available_count + 1 "
        "WHERE id = ? AND available_count < total_count"));
    query.addBindValue(bookId);
    if (!query.exec() || query.numRowsAffected() != 1)
        return databaseError();
    query.finish();

    return OperationResult::success();
}

} // namespace

CirculationService::CirculationService(QSqlDatabase database)
    : m_database(std::move(database))
{
}

OperationResult CirculationService::borrowBook(const UserSession &session, int bookId)
{
    if (bookId <= 0)
        return OperationResult::failure(BusinessError::InvalidArgument,
                                        QStringLiteral("请先选择图书"));

    SqlTransaction transaction(m_database, SqlTransaction::Mode::Write);
    if (!transaction.started())
        return databaseError();
    const auto access = checkSession(m_database, session, true);
    if (!access.ok())
        return access;

    const auto result = borrowInternal(m_database, session.userId, bookId, session.userId);
    if (!result.ok())
        return result;

    return transaction.commit() ? OperationResult::success() : databaseError();
}

OperationResult CirculationService::returnBook(const UserSession &session, int loanId)
{
    if (loanId <= 0)
        return OperationResult::failure(BusinessError::InvalidArgument,
                                        QStringLiteral("请先选择借阅记录"));

    SqlTransaction transaction(m_database, SqlTransaction::Mode::Write);
    if (!transaction.started())
        return databaseError();
    const auto access = checkSession(m_database, session, true);
    if (!access.ok())
        return access;

    const auto result = returnInternal(m_database, loanId, session.userId, session.userId);
    if (!result.ok())
        return result;

    return transaction.commit() ? OperationResult::success() : databaseError();
}

OperationResult CirculationService::adminBorrowBook(const UserSession &session, int readerId,
                                                    int bookId)
{
    if (readerId <= 0)
        return OperationResult::failure(BusinessError::InvalidArgument,
                                        QStringLiteral("请先选择读者"));
    if (bookId <= 0)
        return OperationResult::failure(BusinessError::InvalidArgument,
                                        QStringLiteral("请先选择图书"));

    SqlTransaction transaction(m_database, SqlTransaction::Mode::Write);
    if (!transaction.started())
        return databaseError();

    const auto access = checkAdmin(m_database, session);
    if (!access.ok())
        return access;
    const auto target = checkBorrowTarget(m_database, readerId);
    if (!target.ok())
        return target;

    const auto result = borrowInternal(m_database, readerId, bookId, session.userId);
    if (!result.ok())
        return result;

    return transaction.commit() ? OperationResult::success() : databaseError();
}

OperationResult CirculationService::adminReturnBook(const UserSession &session, int loanId)
{
    if (loanId <= 0)
        return OperationResult::failure(BusinessError::InvalidArgument,
                                        QStringLiteral("请先选择借阅记录"));

    SqlTransaction transaction(m_database, SqlTransaction::Mode::Write);
    if (!transaction.started())
        return databaseError();

    const auto access = checkAdmin(m_database, session);
    if (!access.ok())
        return access;

    const auto result = returnInternal(m_database, loanId, 0, session.userId);
    if (!result.ok())
        return result;

    return transaction.commit() ? OperationResult::success() : databaseError();
}

LoanListResult CirculationService::listLoans(const UserSession &session)
{
    SqlTransaction transaction(m_database, SqlTransaction::Mode::Read);
    if (!transaction.started()) {
        const auto error = databaseError();
        return {{}, error.error, error.message};
    }
    const auto access = checkSession(m_database, session, false);
    if (!access.ok())
        return {{}, access.error, access.message};

    QString statement = QStringLiteral(
        "SELECT l.id, l.book_id, b.code, b.title, l.reader_id, u.display_name, "
        "l.borrowed_at, l.returned_at FROM loans l "
        "JOIN books b ON b.id = l.book_id JOIN users u ON u.id = l.reader_id");
    if (session.isReader())
        statement += QStringLiteral(" WHERE l.reader_id = ?");
    statement += QStringLiteral(" ORDER BY l.borrowed_at DESC, l.id DESC");

    QSqlQuery query(m_database);
    query.prepare(statement);
    if (session.isReader())
        query.addBindValue(session.userId);

    const auto error = databaseError();
    if (!query.exec())
        return {{}, error.error, error.message};

    LoanListResult result;
    while (query.next()) {
        result.loans.append({query.value(0).toInt(), query.value(1).toInt(),
                             query.value(2).toString(), query.value(3).toString(),
                             query.value(4).toInt(), query.value(5).toString(),
                             localIsoTime(query.value(6).toString()),
                             localIsoTime(query.value(7).toString())});
    }
    if (query.lastError().isValid())
        return {{}, error.error, error.message};
    query.finish();
    if (!transaction.commit())
        return {{}, error.error, error.message};
    return result;
}

bool CirculationService::hasOutstandingLoans(int readerId) const
{
    if (readerId <= 0 || !m_database.isOpen())
        return true;

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "SELECT 1 FROM loans WHERE reader_id = ? AND returned_at IS NULL LIMIT 1"));
    query.addBindValue(readerId);
    if (!query.exec())
        return true;
    return query.next() || query.lastError().isValid();
}
