#pragma once

#include "catalog/loan_query.h"
#include "circulation/circulation_statistics.h"

#include <QSqlDatabase>

class CirculationService final : public ILoanQuery
{
public:
    static constexpr int loanPeriodDays = 30;

    explicit CirculationService(QSqlDatabase database);

    // 读者自助借还（2 号读者端）。
    OperationResult borrowBook(const UserSession &session, int bookId);
    OperationResult returnBook(const UserSession &session, int loanId);

    // 管理员代借代还（仅管理员可调用）：显式传入读者内部编号，
    // 经办人记为当前管理员，读者账号只作为记录归属。
    OperationResult adminBorrowBook(const UserSession &session, int readerId, int bookId);
    OperationResult adminReturnBook(const UserSession &session, int loanId);

    LoanListResult listLoans(const UserSession &session) override;
    // 管理员筛出当前超期记录。
    LoanListResult listOverdueLoans(const UserSession &session);
    // 管理员查询未归还记录；readerId 为 0 表示全部读者，否则只看指定读者。
    LoanListResult listOutstandingLoans(const UserSession &session, int readerId = 0);
    StatisticsResult getStatistics(const UserSession &session);
    bool hasOutstandingLoans(int readerId) const;

private:
    QSqlDatabase m_database;
};
