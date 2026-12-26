#include "catalog/book_service.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <utility>

namespace {

constexpr int kMaxCodeLength = 32;
constexpr int kMaxTitleLength = 200;
constexpr int kMaxAuthorLength = 100;
constexpr int kMaxTotalCount = 100000;

// 事务守卫：析构时若未提交则回滚，保证失败路径不留半成品数据。
class ScopedTransaction {
public:
    explicit ScopedTransaction(QSqlDatabase db)
        : m_db(std::move(db))
    {
        m_open = m_db.transaction();
    }

    ~ScopedTransaction()
    {
        if (m_open)
            m_db.rollback();
    }

    bool started() const { return m_open; }

    bool commit()
    {
        if (!m_open)
            return false;
        m_open = false;
        return m_db.commit();
    }

private:
    QSqlDatabase m_db;
    bool m_open = false;
};

BusinessError mapSqlError(const QSqlError &error, QString *message)
{
    const QString text = error.text();
    if (message)
        *message = text;
    if (text.contains(QStringLiteral("UNIQUE"), Qt::CaseInsensitive))
        return BusinessError::DuplicateCode;
    return BusinessError::DatabaseError;
}

QString escapedLike(const QString &keyword)
{
    QString escaped = keyword;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('%'), QStringLiteral("\\%"));
    escaped.replace(QLatin1Char('_'), QStringLiteral("\\_"));
    return QStringLiteral("%%%1%%").arg(escaped);
}

// 校验界面提交的草稿；返回空字符串表示通过。
QString validateDraft(const BookDraft &draft)
{
    const QString code = draft.code.trimmed();
    const QString title = draft.title.trimmed();
    const QString author = draft.author.trimmed();

    if (code.isEmpty())
        return QStringLiteral("图书编号不能为空");
    if (code.size() > kMaxCodeLength)
        return QStringLiteral("图书编号不能超过 %1 个字符").arg(kMaxCodeLength);
    if (title.isEmpty())
        return QStringLiteral("书名不能为空");
    if (title.size() > kMaxTitleLength)
        return QStringLiteral("书名不能超过 %1 个字符").arg(kMaxTitleLength);
    if (author.isEmpty())
        return QStringLiteral("作者不能为空");
    if (author.size() > kMaxAuthorLength)
        return QStringLiteral("作者不能超过 %1 个字符").arg(kMaxAuthorLength);
    if (draft.totalCount < 0 || draft.totalCount > kMaxTotalCount)
        return QStringLiteral("馆藏总量必须是 0 到 %1 之间的整数").arg(kMaxTotalCount);
    return {};
}

OperationResult requireAdmin(const UserSession &session)
{
    if (!session.isValid())
        return OperationResult::failure(BusinessError::NotAuthenticated,
                                        QStringLiteral("登录状态已失效，请重新登录"));
    if (!session.isAdmin())
        return OperationResult::failure(BusinessError::PermissionDenied,
                                        QStringLiteral("只有管理员可以维护图书资料"));
    return OperationResult::success();
}

} // namespace

CatalogService::CatalogService(QSqlDatabase database)
    : m_db(std::move(database))
{
}

BookRecord CatalogService::loadBook(int bookId, BusinessError *error, QString *message) const
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT b.id, b.code, b.title, b.author, b.total_count, b.available_count, "
        "b.is_active, b.category_id, COALESCE(c.name, '未分类') "
        "FROM books b LEFT JOIN categories c ON c.id = b.category_id WHERE b.id = ?"));
    query.addBindValue(bookId);
    if (!query.exec()) {
        *error = mapSqlError(query.lastError(), message);
        return {};
    }
    if (!query.next()) {
        *error = BusinessError::NotFound;
        *message = QStringLiteral("图书不存在或已被删除");
        return {};
    }

    BookRecord book;
    book.id = query.value(0).toInt();
    book.code = query.value(1).toString();
    book.title = query.value(2).toString();
    book.author = query.value(3).toString();
    book.totalCount = query.value(4).toInt();
    book.availableCount = query.value(5).toInt();
    book.isActive = query.value(6).toInt() != 0;
    book.categoryId = query.value(7).toInt();
    book.categoryName = query.value(8).toString();

    *error = BusinessError::None;
    message->clear();
    return book;
}

BookListResult CatalogService::searchBooks(const UserSession &session,
                                           const QString &keyword,
                                           bool includeInactive) const
{
    BookListResult result;
    if (!session.isValid()) {
        result.error = BusinessError::NotAuthenticated;
        result.message = QStringLiteral("登录状态已失效，请重新登录");
        return result;
    }

    // 读者永远看不到已下架书目，即使界面误传了 includeInactive。
    const bool showInactive = includeInactive && session.isAdmin();
    const QString trimmed = keyword.trimmed();

    QString sql = QStringLiteral(
        "SELECT b.id, b.code, b.title, b.author, b.total_count, b.available_count, "
        "b.is_active, b.category_id, COALESCE(c.name, '未分类') "
        "FROM books b LEFT JOIN categories c ON c.id = b.category_id WHERE 1 = 1");
    if (!showInactive)
        sql += QStringLiteral(" AND b.is_active = 1");
    if (!trimmed.isEmpty())
        sql += QStringLiteral(" AND (b.title LIKE ? ESCAPE '\\'"
                              " OR b.author LIKE ? ESCAPE '\\'"
                              " OR b.code LIKE ? ESCAPE '\\')");
    sql += QStringLiteral(" ORDER BY b.title COLLATE NOCASE, b.id");

    QSqlQuery query(m_db);
    if (!query.prepare(sql)) {
        result.error = mapSqlError(query.lastError(), &result.message);
        return result;
    }
    if (!trimmed.isEmpty()) {
        const QString pattern = escapedLike(trimmed);
        query.addBindValue(pattern);
        query.addBindValue(pattern);
        query.addBindValue(pattern);
    }
    if (!query.exec()) {
        result.error = mapSqlError(query.lastError(), &result.message);
        return result;
    }

    while (query.next()) {
        BookRecord book;
        book.id = query.value(0).toInt();
        book.code = query.value(1).toString();
        book.title = query.value(2).toString();
        book.author = query.value(3).toString();
        book.totalCount = query.value(4).toInt();
        book.availableCount = query.value(5).toInt();
        book.isActive = query.value(6).toInt() != 0;
        book.categoryId = query.value(7).toInt();
        book.categoryName = query.value(8).toString();
        result.books.append(book);
    }
    return result;
}

BookResult CatalogService::getBook(const UserSession &session, int bookId) const
{
    BookResult result;
    if (!session.isValid()) {
        result.error = BusinessError::NotAuthenticated;
        result.message = QStringLiteral("登录状态已失效，请重新登录");
        return result;
    }

    BusinessError error = BusinessError::None;
    QString message;
    result.book = loadBook(bookId, &error, &message);
    result.error = error;
    result.message = message;

    if (result.ok() && !session.isAdmin() && !result.book.isActive) {
        result = BookResult{};
        result.error = BusinessError::NotFound;
        result.message = QStringLiteral("图书不存在或已下架");
    }
    return result;
}

BookResult CatalogService::addBook(const UserSession &session, const BookDraft &draft)
{
    BookResult result;
    const OperationResult permission = requireAdmin(session);
    if (!permission.ok()) {
        result.error = permission.error;
        result.message = permission.message;
        return result;
    }

    const QString validation = validateDraft(draft);
    if (!validation.isEmpty()) {
        result.error = BusinessError::InvalidArgument;
        result.message = validation;
        return result;
    }
    if (draft.totalCount <= 0) {
        result.error = BusinessError::InvalidArgument;
        result.message = QStringLiteral("新增图书时馆藏总量至少为 1");
        return result;
    }

    const QString code = draft.code.trimmed();
    const QString title = draft.title.trimmed();
    const QString author = draft.author.trimmed();

    ScopedTransaction transaction(m_db);
    if (!transaction.started()) {
        result.error = BusinessError::DatabaseError;
        result.message = QStringLiteral("无法开启数据库事务");
        return result;
    }

    QSqlQuery duplicate(m_db);
    duplicate.prepare(QStringLiteral("SELECT id FROM books WHERE code = ? COLLATE NOCASE"));
    duplicate.addBindValue(code);
    if (!duplicate.exec()) {
        result.error = mapSqlError(duplicate.lastError(), &result.message);
        return result;
    }
    if (duplicate.next()) {
        result.error = BusinessError::DuplicateCode;
        result.message = QStringLiteral("图书编号 %1 已存在，请更换编号").arg(code);
        return result;
    }

    QSqlQuery insert(m_db);
    insert.prepare(QStringLiteral(
        "INSERT INTO books (code, title, author, total_count, available_count, is_active) "
        "VALUES (?, ?, ?, ?, ?, 1)"));
    insert.addBindValue(code);
    insert.addBindValue(title);
    insert.addBindValue(author);
    insert.addBindValue(draft.totalCount);
    insert.addBindValue(draft.totalCount); // 新书可借量 = 馆藏总量
    if (!insert.exec()) {
        result.error = mapSqlError(insert.lastError(), &result.message);
        return result;
    }

    const int newId = insert.lastInsertId().toInt();
    if (!transaction.commit()) {
        result.error = BusinessError::DatabaseError;
        result.message = QStringLiteral("保存图书失败，数据已回滚");
        return result;
    }

    BusinessError error = BusinessError::None;
    QString message;
    result.book = loadBook(newId, &error, &message);
    result.error = error;
    result.message = message;
    return result;
}

BookResult CatalogService::updateBook(const UserSession &session, int bookId, const BookDraft &draft)
{
    BookResult result;
    const OperationResult permission = requireAdmin(session);
    if (!permission.ok()) {
        result.error = permission.error;
        result.message = permission.message;
        return result;
    }

    const QString validation = validateDraft(draft);
    if (!validation.isEmpty()) {
        result.error = BusinessError::InvalidArgument;
        result.message = validation;
        return result;
    }

    const QString code = draft.code.trimmed();
    const QString title = draft.title.trimmed();
    const QString author = draft.author.trimmed();

    ScopedTransaction transaction(m_db);
    if (!transaction.started()) {
        result.error = BusinessError::DatabaseError;
        result.message = QStringLiteral("无法开启数据库事务");
        return result;
    }

    BusinessError error = BusinessError::None;
    QString message;
    const BookRecord existing = loadBook(bookId, &error, &message);
    if (error != BusinessError::None) {
        result.error = error;
        result.message = message;
        return result;
    }

    QSqlQuery duplicate(m_db);
    duplicate.prepare(QStringLiteral("SELECT id FROM books WHERE code = ? COLLATE NOCASE AND id <> ?"));
    duplicate.addBindValue(code);
    duplicate.addBindValue(bookId);
    if (!duplicate.exec()) {
        result.error = mapSqlError(duplicate.lastError(), &result.message);
        return result;
    }
    if (duplicate.next()) {
        result.error = BusinessError::DuplicateCode;
        result.message = QStringLiteral("图书编号 %1 已存在，请更换编号").arg(code);
        return result;
    }

    QSqlQuery update(m_db);
    update.prepare(QStringLiteral("UPDATE books SET code = ?, title = ?, author = ? WHERE id = ?"));
    update.addBindValue(code);
    update.addBindValue(title);
    update.addBindValue(author);
    update.addBindValue(bookId);
    if (!update.exec()) {
        result.error = mapSqlError(update.lastError(), &result.message);
        return result;
    }
    if (update.numRowsAffected() != 1) {
        result.error = BusinessError::NotFound;
        result.message = QStringLiteral("图书不存在或已被删除");
        return result;
    }

    if (!transaction.commit()) {
        result.error = BusinessError::DatabaseError;
        result.message = QStringLiteral("保存图书失败，数据已回滚");
        return result;
    }

    result.book = loadBook(bookId, &error, &message);
    result.error = error;
    result.message = message;
    return result;
}

BookResult CatalogService::setTotalCount(const UserSession &session, int bookId, int newTotalCount)
{
    BookResult result;
    const OperationResult permission = requireAdmin(session);
    if (!permission.ok()) {
        result.error = permission.error;
        result.message = permission.message;
        return result;
    }

    if (newTotalCount < 0 || newTotalCount > kMaxTotalCount) {
        result.error = BusinessError::InvalidArgument;
        result.message = QStringLiteral("馆藏总量必须是 0 到 %1 之间的整数").arg(kMaxTotalCount);
        return result;
    }

    ScopedTransaction transaction(m_db);
    if (!transaction.started()) {
        result.error = BusinessError::DatabaseError;
        result.message = QStringLiteral("无法开启数据库事务");
        return result;
    }

    QSqlQuery current(m_db);
    current.prepare(QStringLiteral("SELECT total_count, available_count FROM books WHERE id = ?"));
    current.addBindValue(bookId);
    if (!current.exec()) {
        result.error = mapSqlError(current.lastError(), &result.message);
        return result;
    }
    if (!current.next()) {
        result.error = BusinessError::NotFound;
        result.message = QStringLiteral("图书不存在或已被删除");
        return result;
    }

    const int oldTotal = current.value(0).toInt();
    const int oldAvailable = current.value(1).toInt();
    const int borrowed = oldTotal - oldAvailable;

    if (newTotalCount < borrowed) {
        result.error = BusinessError::StockBelowBorrowed;
        result.message = QStringLiteral("该书已借出 %1 册，馆藏总量不能低于 %1").arg(borrowed);
        return result;
    }

    const int delta = newTotalCount - oldTotal;
    if (delta != 0) {
        // 只按差值移动可借量，已借数量保持不变；条件更新兜住并发写入。
        QSqlQuery update(m_db);
        update.prepare(QStringLiteral(
            "UPDATE books SET total_count = ?, available_count = available_count + ? "
            "WHERE id = ? AND available_count + ? >= 0 AND available_count + ? <= ?"));
        update.addBindValue(newTotalCount);
        update.addBindValue(delta);
        update.addBindValue(bookId);
        update.addBindValue(delta);
        update.addBindValue(delta);
        update.addBindValue(newTotalCount);
        if (!update.exec()) {
            result.error = mapSqlError(update.lastError(), &result.message);
            return result;
        }
        if (update.numRowsAffected() != 1) {
            result.error = BusinessError::DatabaseError;
            result.message = QStringLiteral("库存已被其他操作修改，请刷新后重试");
            return result;
        }
    }

    if (!transaction.commit()) {
        result.error = BusinessError::DatabaseError;
        result.message = QStringLiteral("调整馆藏失败，数据已回滚");
        return result;
    }

    BusinessError error = BusinessError::None;
    QString message;
    result.book = loadBook(bookId, &error, &message);
    result.error = error;
    result.message = message;
    return result;
}

OperationResult CatalogService::setBookActive(const UserSession &session, int bookId, bool active)
{
    const OperationResult permission = requireAdmin(session);
    if (!permission.ok())
        return permission;

    ScopedTransaction transaction(m_db);
    if (!transaction.started())
        return OperationResult::failure(BusinessError::DatabaseError,
                                        QStringLiteral("无法开启数据库事务"));

    BusinessError error = BusinessError::None;
    QString message;
    loadBook(bookId, &error, &message);
    if (error != BusinessError::None)
        return OperationResult::failure(error, message);

    if (!active) {
        QSqlQuery activeLoans(m_db);
        activeLoans.prepare(QStringLiteral(
            "SELECT COUNT(*) FROM loans WHERE book_id = ? AND returned_at IS NULL"));
        activeLoans.addBindValue(bookId);
        if (!activeLoans.exec())
            return OperationResult::failure(mapSqlError(activeLoans.lastError(), &message), message);

        if (activeLoans.next()) {
            const int count = activeLoans.value(0).toInt();
            if (count > 0) {
                return OperationResult::failure(
                    BusinessError::HasActiveLoans,
                    QStringLiteral("该书目还有 %1 笔未归还记录，完成归还后才能下架").arg(count));
            }
        }
    }

    QSqlQuery update(m_db);
    update.prepare(QStringLiteral("UPDATE books SET is_active = ? WHERE id = ?"));
    update.addBindValue(active ? 1 : 0);
    update.addBindValue(bookId);
    if (!update.exec())
        return OperationResult::failure(mapSqlError(update.lastError(), &message), message);
    if (update.numRowsAffected() != 1)
        return OperationResult::failure(BusinessError::NotFound,
                                        QStringLiteral("图书不存在或已被删除"));

    if (!transaction.commit())
        return OperationResult::failure(BusinessError::DatabaseError,
                                        QStringLiteral("更新上架状态失败，数据已回滚"));

    return OperationResult::success();
}
