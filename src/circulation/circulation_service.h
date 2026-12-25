#pragma once

#include "catalog/loan_query.h"

#include <QSqlDatabase>

class CirculationService final : public ILoanQuery
{
public:
    explicit CirculationService(QSqlDatabase database);

    OperationResult borrowBook(const UserSession &session, int bookId);
    OperationResult returnBook(const UserSession &session, int loanId);

    // 管理员代借 / 代还（仅管理员可调用）：显式传入读者内部编号，避免把读者塞进管理员会话绕过校验。
    OperationResult adminBorrowBook(const UserSession &session, int readerId, int bookId);
    OperationResult adminReturnBook(const UserSession &session, int loanId);

    LoanListResult listLoans(const UserSession &session) override;
    bool hasOutstandingLoans(int readerId) const;

private:
    QSqlDatabase m_database;
};
