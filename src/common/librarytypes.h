#ifndef LIBRARYTYPES_H
#define LIBRARYTYPES_H

// 系统共用类型（草案 v0.1）
//
// 归属说明：本文件是 2 号为了先跑通界面而提出的草案，
// 最终由谁维护需要在组会上确认（建议由 4 号统一维护）。
// 字段集合 = 界面需要显示/传递的字段，不等于数据库字段全集。

#include <QDateTime>
#include <QList>
#include <QString>

#include <utility>

namespace lib {

/// 账号角色。与 users.role 的 'admin' / 'reader' 对应。
enum class Role { Admin, Reader };

/// 登录会话。由 4 号的 login() 产生，业务接口据此判断身份与权限。
struct UserSession {
    int userId = 0;          // users.id 内部主键
    QString username;        // 登录名
    QString displayName;     // 界面上显示的姓名
    Role role = Role::Reader;

    bool isValid() const { return userId > 0; }
};

/// 书目。对应 books 表。
struct BookInfo {
    int id = 0;              // books.id 内部主键，借书时传它
    QString code;            // books.code 业务编号，如 TP-001
    QString title;           // 书名
    QString author;          // 作者
    int totalCount = 0;      // total_count 馆藏总量
    int availableCount = 0;  // available_count 可借数量
    bool isActive = true;    // is_active 是否在架
    int categoryId = 1;      // categories.id
    QString categoryName = QStringLiteral("未分类"); // 分类显示名

    bool canBorrow() const { return isActive && availableCount > 0; }
};

/// 借阅记录。对应 loans 表。
struct LoanInfo {
    int id = 0;              // loans.id 内部主键，还书时传它
    int bookId = 0;          // 关联书目
    QString bookCode;        // 冗余用于显示
    QString bookTitle;       // 冗余用于显示
    QDateTime borrowedAt;    // borrowed_at 借出时间
    QDateTime returnedAt;    // returned_at 空表示未归还
    QDateTime dueAt;         // due_at 应还时间
    bool isOverdue = false;  // 仅未归还且已超期
    int overdueDays = 0;     // 当前超期天数，不足一天按一天计

    bool isReturned() const { return returnedAt.isValid(); }
};

/// 业务错误类型。界面按它分支，不使用提示文字判断结果。
enum class ErrorCode {
    Ok = 0,
    InvalidArgument,   // 参数不合法（未选书、未选记录）
    NotFound,          // 图书或记录不存在
    NoPermission,      // 会话无效或角色不符
    AccountInactive,   // 账号已停用
    BookInactive,      // 图书已下架
    NoStock,           // 可借数量为 0
    AlreadyBorrowed,   // 同一读者已借同一书目且未归还
    AlreadyReturned,   // 该记录已归还
    NotOwner,          // 借阅记录不属于当前读者
    DbError            // 数据库写入失败
};

/// 错误类型的短名，便于日志与测试断言。
inline QString errorCodeName(ErrorCode code)
{
    switch (code) {
    case ErrorCode::Ok: return QStringLiteral("Ok");
    case ErrorCode::InvalidArgument: return QStringLiteral("InvalidArgument");
    case ErrorCode::NotFound: return QStringLiteral("NotFound");
    case ErrorCode::NoPermission: return QStringLiteral("NoPermission");
    case ErrorCode::AccountInactive: return QStringLiteral("AccountInactive");
    case ErrorCode::BookInactive: return QStringLiteral("BookInactive");
    case ErrorCode::NoStock: return QStringLiteral("NoStock");
    case ErrorCode::AlreadyBorrowed: return QStringLiteral("AlreadyBorrowed");
    case ErrorCode::AlreadyReturned: return QStringLiteral("AlreadyReturned");
    case ErrorCode::NotOwner: return QStringLiteral("NotOwner");
    case ErrorCode::DbError: return QStringLiteral("DbError");
    }
    return QStringLiteral("Unknown");
}

/// 无返回值的占位类型。
struct Void {};

/// 统一结果：ok + 固定错误类型 + 可直接显示的中文提示。
template <typename T>
struct Result {
    bool ok = false;
    T value{};
    ErrorCode code = ErrorCode::Ok;
    QString message;

    static Result success(T v)
    {
        Result r;
        r.ok = true;
        r.code = ErrorCode::Ok;
        r.value = std::move(v);
        return r;
    }

    static Result failure(ErrorCode c, const QString &msg)
    {
        Result r;
        r.ok = false;
        r.code = c;
        r.message = msg;
        return r;
    }
};

using VoidResult = Result<Void>;

inline VoidResult makeVoidSuccess() { return VoidResult::success(Void{}); }

inline VoidResult makeVoidFailure(ErrorCode c, const QString &msg)
{
    return VoidResult::failure(c, msg);
}

} // namespace lib

#endif // LIBRARYTYPES_H
