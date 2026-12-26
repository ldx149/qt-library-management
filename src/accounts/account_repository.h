#pragma once

#include "account_types.h"

#include <optional>

class IAccountRepository
{
public:
    virtual ~IAccountRepository() = default;

    virtual std::optional<AccountRecord> findByUsername(const QString &username) const = 0;
    // 非空读者证号全局唯一；空证号不参与唯一性判断，允许多个读者留空。
    virtual std::optional<AccountRecord> findByReaderCardNo(
        const QString &readerCardNo) const = 0;
    virtual std::optional<AccountRecord> findById(int id) const = 0;
    virtual QList<AccountRecord> listReaders() const = 0;
    virtual QList<AccountRecord> listActiveReaders() const = 0;

    virtual AccountOperationResult createReader(const AccountRecord &account) = 0;
    virtual AccountOperationResult updateReader(const AccountRecord &account,
                                                bool replacePassword) = 0;
    virtual AccountOperationResult setReaderActive(int id, bool isActive) = 0;
};
