#pragma once

#include "common/business_error.h"
#include "common/session.h"

#include <QString>
#include <QVector>

// 1 号「全馆借阅记录」页与 2 号「我的借阅」页共用的只读查询契约。
// 实现方是 3 号的 src/circulation/（listLoans），本模块不直接读 loans 表。
// 界面只依赖本接口，联调时注入 3 号的实现即可。

struct LoanRecord {
    int id = 0;
    int bookId = 0;
    QString bookCode;
    QString bookTitle;
    int readerId = 0;
    QString readerName;
    QString borrowedAt; // ISO 8601 本地时间，例如 2026-03-01T09:30:00
    QString dueAt;      // 应还时间，ISO 8601 本地时间；旧记录按借出后 30 天补齐
    QString returnedAt; // 空表示未归还
    bool isOverdue = false; // 仅未归还且已过应还时间时为 true
    int overdueDays = 0;    // 当前超期天数，不足一天按一天计；未超期为 0
    QString operatorName;      // 代办借出的管理员显示名；读者自助借阅为空
    QString returnOperatorName; // 代办归还的管理员显示名；读者自助归还为空

    bool isReturned() const { return !returnedAt.isEmpty(); }
};

struct LoanListResult {
    QVector<LoanRecord> loans;
    BusinessError error = BusinessError::None;
    QString message;

    bool ok() const { return isSuccess(error); }
};

class ILoanQuery {
public:
    virtual ~ILoanQuery() = default;

    // 管理员返回全馆记录；读者只返回自己的记录（由实现方按会话裁剪）。
    virtual LoanListResult listLoans(const UserSession &session) = 0;
};
