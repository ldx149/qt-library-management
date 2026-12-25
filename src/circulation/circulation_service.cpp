#include "circulation_service.h"

#include <QDateTime>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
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

OperationResult checkSession(const QSqlDatabase &database, const UserSession &session,
                             bool readerOnly = false, bool adminOnly = false)
{
    const auto sessionExpired = OperationResult::failure(
        BusinessError::NotAuthenticated, QStringLiteral("登录状态已失效，请重新登录"));
    if (!session.isValid() || (!session.isAdmin() && !session.isReader()))
        return sessionExpired;
    if ((readerOnly && !session.isReader()) || (adminOnly && !session.isAdmin()))
        return OperationResult::failure(BusinessError::PermissionDenied,
                                        QStringLiteral("当前账号无权执行此操作"));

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

    const QString storedRole = query.value(0).toString();
    const QString expectedRole = session.isAdmin() ? QStringLiteral("admin")
                                                    : QStringLiteral("reader");
    if (storedRole != expectedRole || (readerOnly && !session.isReader())
        || (adminOnly && !session.isAdmin())) {
        return OperationResult::failure(BusinessError::PermissionDenied,
                                        QStringLiteral("当前账号无权执行此操作"));
    }
    return OperationResult::success();
}

QDateTime currentUtc()
{
    return QDateTime::currentDateTimeUtc();
}

QString utcIso(const QDateTime &time)
{
    return time.toUTC().toString(Qt::ISODate);
}

QString localIsoTime(const QString &timestamp)
{
    const auto time = QDateTime::fromString(timestamp, Qt::ISODate);
    return time.isValid() ? time.toLocalTime().toString(Qt::ISODate) : timestamp;
}

QString effectiveDueExpression()
{
    return QStringLiteral(
        "COALESCE(l.due_at, strftime('%Y-%m-%dT%H:%M:%SZ', l.borrowed_at, '+30 days'))");
}

// 已在调用方事务内完成会话校验。返回失败时由外层事务析构自动回滚。
OperationResult borrowInTransaction(const QSqlDatabase &database, int readerId, int bookId,
                                    const QVariant &operatorId, const QDateTime &now)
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

    // borrowed_by 记录每次借出的经办人（自助借阅即本人）；
    // operator_id 只记录管理员代办，用于管理端代办审计展示。
    const QVariant borrowedBy = operatorId.isNull() ? QVariant(readerId) : operatorId;
    query.prepare(QStringLiteral(
        "INSERT INTO loans "
        "(book_id, reader_id, borrowed_at, due_at, operator_id, borrowed_by) "
        "VALUES (?, ?, ?, ?, ?, ?)"));
    query.addBindValue(bookId);
    query.addBindValue(readerId);
    query.addBindValue(utcIso(now));
    query.addBindValue(utcIso(now.addDays(CirculationService::loanPeriodDays)));
    query.addBindValue(operatorId);
    query.addBindValue(borrowedBy);
    if (!query.exec() || query.numRowsAffected() != 1)
        return databaseError();
    return OperationResult::success();
}

// requiredReaderId 为 0 表示管理员代办；returnOperatorId 无效表示读者自助归还。
OperationResult returnInTransaction(const QSqlDatabase &database, int loanId, int requiredReaderId,
                                    const QVariant &returnOperatorId, const QDateTime &now)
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
    if (requiredReaderId > 0 && query.value(1).toInt() != requiredReaderId)
        return OperationResult::failure(BusinessError::LoanNotOwned,
                                        QStringLiteral("只能归还自己的借阅记录"));
    if (!query.isNull(2))
        return OperationResult::failure(BusinessError::AlreadyReturned,
                                        QStringLiteral("该借阅记录已归还"));
    const int bookId = query.value(0).toInt();
    const int readerId = query.value(1).toInt();
    query.finish();

    // 系统时间回拨时，归还时间至少等于借出时间；逾期记录仍允许归还。
    // returned_by 记录每次归还的经办人（读者自助归还即本人）；
    // return_operator_id 只记录管理员代办归还。
    const QVariant returnedBy = returnOperatorId.isNull() ? QVariant(readerId) : returnOperatorId;
    query.prepare(QStringLiteral(
        "UPDATE loans SET returned_at = MAX(borrowed_at, ?), returned_by = ?, "
        "return_operator_id = ? WHERE id = ? AND returned_at IS NULL"));
    query.addBindValue(utcIso(now));
    query.addBindValue(returnedBy);
    query.addBindValue(returnOperatorId);
    query.addBindValue(loanId);
    if (!query.exec() || query.numRowsAffected() != 1)
        return databaseError();
    query.finish();

    query.prepare(QStringLiteral(
        "UPDATE books SET available_count = available_count + 1 "
        "WHERE id = ? AND available_count < total_count"));
    query.addBindValue(bookId);
    if (!query.exec() || query.numRowsAffected() != 1)
        return databaseError();
    return OperationResult::success();
}

enum class LoanFilter { All, Outstanding, Overdue };

LoanListResult queryLoans(const QSqlDatabase &database, const UserSession &session,
                          LoanFilter filter)
{
    const auto failure = [](BusinessError error, const QString &message) {
        return LoanListResult{{}, error, message};
    };
    const auto dbError = [&] {
        const auto error = databaseError();
        return failure(error.error, error.message);
    };

    SqlTransaction transaction(database, SqlTransaction::Mode::Read);
    if (!transaction.started())
        return dbError();
    const auto access = checkSession(database, session);
    if (!access.ok())
        return failure(access.error, access.message);
    if (filter != LoanFilter::All && !session.isAdmin()) {
        return failure(BusinessError::PermissionDenied,
                       QStringLiteral("当前账号无权执行此操作"));
    }

    const QDateTime now = currentUtc();
    QStringList conditions;
    QVariantList bindings;
    if (session.isReader()) {
        conditions << QStringLiteral("l.reader_id = ?");
        bindings << session.userId;
    }
    if (filter != LoanFilter::All)
        conditions << QStringLiteral("l.returned_at IS NULL");
    if (filter == LoanFilter::Overdue) {
        conditions << QStringLiteral("(%1) < ?").arg(effectiveDueExpression());
        bindings << utcIso(now);
    }

    QString statement = QStringLiteral(
        "SELECT l.id, l.book_id, b.code, b.title, l.reader_id, u.display_name, "
        "l.borrowed_at, l.returned_at, %1, op.display_name, rop.display_name "
        "FROM loans l "
        "JOIN books b ON b.id = l.book_id JOIN users u ON u.id = l.reader_id "
        "LEFT JOIN users op ON op.id = l.operator_id "
        "LEFT JOIN users rop ON rop.id = l.return_operator_id")
                            .arg(effectiveDueExpression());
    if (!conditions.isEmpty())
        statement += QStringLiteral(" WHERE ") + conditions.join(QStringLiteral(" AND "));
    statement += QStringLiteral(" ORDER BY l.borrowed_at DESC, l.id DESC");

    QSqlQuery query(database);
    query.prepare(statement);
    for (const auto &binding : bindings)
        query.addBindValue(binding);
    if (!query.exec())
        return dbError();

    LoanListResult result;
    while (query.next()) {
        LoanRecord record;
        record.id = query.value(0).toInt();
        record.bookId = query.value(1).toInt();
        record.bookCode = query.value(2).toString();
        record.bookTitle = query.value(3).toString();
        record.readerId = query.value(4).toInt();
        record.readerName = query.value(5).toString();
        const QString borrowedRaw = query.value(6).toString();
        const bool returned = !query.isNull(7);
        const QString dueRaw = query.value(8).toString();
        record.borrowedAt = localIsoTime(borrowedRaw);
        record.returnedAt = returned ? localIsoTime(query.value(7).toString()) : QString();
        record.dueAt = localIsoTime(dueRaw);
        record.operatorName = query.value(9).toString();
        record.returnOperatorName = query.value(10).toString();

        const QDateTime dueUtc = QDateTime::fromString(dueRaw, Qt::ISODate);
        if (!returned && dueUtc.isValid()) {
            const qint64 lateSeconds = dueUtc.secsTo(now);
            if (lateSeconds > 0) {
                record.isOverdue = true;
                record.overdueDays = static_cast<int>((lateSeconds + 86399) / 86400);
            }
        }
        result.loans.append(std::move(record));
    }
    if (query.lastError().isValid())
        return dbError();
    query.finish();
    if (!transaction.commit())
        return dbError();
    return result;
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
    const auto borrowed = borrowInTransaction(m_database, session.userId, bookId,
                                              QVariant(), currentUtc());
    if (!borrowed.ok())
        return borrowed;
    return transaction.commit() ? OperationResult::success() : databaseError();
}

OperationResult CirculationService::adminBorrowBook(const UserSession &session, int readerId,
                                                    int bookId)
{
    if (readerId <= 0 || bookId <= 0)
        return OperationResult::failure(BusinessError::InvalidArgument,
                                        QStringLiteral("请先选择读者和图书"));
    SqlTransaction transaction(m_database, SqlTransaction::Mode::Write);
    if (!transaction.started())
        return databaseError();
    const auto access = checkSession(m_database, session, false, true);
    if (!access.ok())
        return access;

    QSqlQuery readerQuery(m_database);
    readerQuery.prepare(QStringLiteral("SELECT role, is_active FROM users WHERE id = ?"));
    readerQuery.addBindValue(readerId);
    if (!readerQuery.exec())
        return databaseError();
    if (!readerQuery.next())
        return readerQuery.lastError().isValid() ? databaseError()
            : OperationResult::failure(BusinessError::NotFound, QStringLiteral("未找到该读者"));
    if (readerQuery.value(0).toString() != QStringLiteral("reader"))
        return OperationResult::failure(BusinessError::PermissionDenied,
                                        QStringLiteral("只能为读者办理借阅"));
    if (!readerQuery.value(1).toBool())
        return OperationResult::failure(BusinessError::AccountDisabled,
                                        QStringLiteral("该读者账号已停用"));
    readerQuery.finish();

    const auto borrowed = borrowInTransaction(m_database, readerId, bookId,
                                              QVariant(session.userId), currentUtc());
    if (!borrowed.ok())
        return borrowed;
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
    const auto returned = returnInTransaction(m_database, loanId, session.userId,
                                              QVariant(), currentUtc());
    if (!returned.ok())
        return returned;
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
    const auto access = checkSession(m_database, session, false, true);
    if (!access.ok())
        return access;
    const auto returned = returnInTransaction(m_database, loanId, 0,
                                              QVariant(session.userId), currentUtc());
    if (!returned.ok())
        return returned;
    return transaction.commit() ? OperationResult::success() : databaseError();
}

LoanListResult CirculationService::listLoans(const UserSession &session)
{
    return queryLoans(m_database, session, LoanFilter::All);
}

LoanListResult CirculationService::listOverdueLoans(const UserSession &session)
{
    return queryLoans(m_database, session, LoanFilter::Overdue);
}

LoanListResult CirculationService::listOutstandingLoans(const UserSession &session, int readerId)
{
    if (readerId < 0)
        return {{}, BusinessError::InvalidArgument, QStringLiteral("读者编号无效")};
    auto result = queryLoans(m_database, session, LoanFilter::Outstanding);
    if (!result.ok() || readerId == 0)
        return result;
    const auto all = result.loans;
    result.loans.clear();
    for (const auto &loan : all) {
        if (loan.readerId == readerId)
            result.loans.append(loan);
    }
    return result;
}

StatisticsResult CirculationService::getStatistics(const UserSession &session)
{
    StatisticsResult result;
    const auto fail = [&result](BusinessError error, const QString &message) {
        result.error = error;
        result.message = message;
        return result;
    };
    const auto dbError = [&] {
        const auto error = databaseError();
        return fail(error.error, error.message);
    };

    SqlTransaction transaction(m_database, SqlTransaction::Mode::Read);
    if (!transaction.started())
        return dbError();
    const auto access = checkSession(m_database, session, false, true);
    if (!access.ok())
        return fail(access.error, access.message);

    const QString now = utcIso(currentUtc());
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "SELECT COUNT(*), "
        "COALESCE(SUM(CASE WHEN returned_at IS NULL THEN 1 ELSE 0 END), 0), "
        "COALESCE(SUM(CASE WHEN returned_at IS NULL AND "
        "COALESCE(due_at, strftime('%Y-%m-%dT%H:%M:%SZ', borrowed_at, '+30 days')) < ? "
        "THEN 1 ELSE 0 END), 0) FROM loans"));
    query.addBindValue(now);
    if (!query.exec() || !query.next())
        return dbError();
    result.statistics.totalBorrowCount = query.value(0).toInt();
    result.statistics.outstandingCount = query.value(1).toInt();
    result.statistics.overdueCount = query.value(2).toInt();
    query.finish();

    query.prepare(QStringLiteral(
        "SELECT b.id, b.code, b.title, COUNT(l.id) AS borrow_count "
        "FROM loans l JOIN books b ON b.id = l.book_id "
        "GROUP BY b.id, b.code, b.title ORDER BY borrow_count DESC, b.code ASC LIMIT 5"));
    if (!query.exec())
        return dbError();
    while (query.next()) {
        result.statistics.popularBooks.append({query.value(0).toInt(), query.value(1).toString(),
                                               query.value(2).toString(), query.value(3).toInt()});
    }
    if (query.lastError().isValid())
        return dbError();
    query.finish();

    query.prepare(QStringLiteral(
        "SELECT month, SUM(borrowed), SUM(returned) FROM ("
        "SELECT substr(borrowed_at, 1, 7) AS month, 1 AS borrowed, 0 AS returned FROM loans "
        "UNION ALL "
        "SELECT substr(returned_at, 1, 7) AS month, 0 AS borrowed, 1 AS returned FROM loans "
        "WHERE returned_at IS NOT NULL"
        ") GROUP BY month ORDER BY month ASC"));
    if (!query.exec())
        return dbError();
    while (query.next()) {
        result.statistics.monthlyTrend.append(
            {query.value(0).toString(), query.value(1).toInt(), query.value(2).toInt()});
    }
    if (query.lastError().isValid())
        return dbError();
    query.finish();

    if (!transaction.commit())
        return dbError();
    result.error = BusinessError::None;
    result.message.clear();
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
