#pragma once

#include "account_types.h"

#include <functional>

class IAccountRepository;
class PasswordHasher;

class ReaderAccountService
{
public:
    using ActiveLoanChecker = std::function<bool(int readerId)>;

    ReaderAccountService(IAccountRepository &repository,
                         const PasswordHasher &passwordHasher,
                         ActiveLoanChecker activeLoanChecker = {});

    ReaderListResult listReaders(const UserSession &session,
                                 const QString &keyword = QString()) const;
    // 供借阅选择器等场景使用的有效读者列表：只包含 is_active = 1 的读者。
    ReaderListResult listActiveReaders(const UserSession &session,
                                       const QString &keyword = QString()) const;
    AccountOperationResult createReader(const UserSession &session,
                                        const QString &username,
                                        const QString &displayName,
                                        const QString &password,
                                        const ReaderProfileInput &profile = {});
    AccountOperationResult updateReader(const UserSession &session,
                                        const ReaderUpdateInput &input);
    AccountOperationResult setReaderActive(const UserSession &session,
                                           int readerId,
                                           bool isActive);

private:
    IAccountRepository &m_repository;
    const PasswordHasher &m_passwordHasher;
    ActiveLoanChecker m_activeLoanChecker;
};
