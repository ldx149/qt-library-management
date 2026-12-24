#include "reader_account_service.h"

#include "account_repository.h"
#include "account_rules.h"
#include "password_hasher.h"

#include <algorithm>

namespace {
bool hasAdminAccess(const UserSession &session)
{
    return session.isValidAdmin();
}

AccountOperationResult unauthorizedResult()
{
    return AccountOperationResult::failure(AccountError::Unauthorized,
                                           QStringLiteral("当前账号无权执行此操作"));
}

QString validateIdentity(const QString &username, const QString &displayName)
{
    if (!AccountRules::isValidUsername(username)) {
        return AccountRules::usernameRuleMessage();
    }
    if (const QString error = AccountRules::displayNameError(displayName); !error.isEmpty()) {
        return error;
    }
    return {};
}

QString validatePassword(const QString &password, bool required)
{
    if (password.isEmpty()) {
        return required ? QStringLiteral("请输入初始密码") : QString();
    }
    if (password.size() < AccountRules::kMinimumPasswordLength
        || password.size() > AccountRules::kMaximumPasswordLength) {
        return AccountRules::passwordRuleMessage();
    }
    return {};
}

ReaderProfileInput normalizeProfile(const ReaderProfileInput &profile)
{
    ReaderProfileInput normalized;
    normalized.readerCardNo = profile.readerCardNo.trimmed();
    normalized.department = profile.department.trimmed();
    normalized.contact = profile.contact.trimmed();
    normalized.readerType = profile.readerType.trimmed();
    if (normalized.readerType.isEmpty()) {
        normalized.readerType = AccountRules::defaultReaderType();
    }
    return normalized;
}

QString validateProfile(const ReaderProfileInput &profile)
{
    return AccountRules::readerProfileError(profile.readerCardNo, profile.department,
                                            profile.contact, profile.readerType);
}

QString normalizedReaderType(const QString &value)
{
    const QString trimmed = value.trimmed();
    return trimmed.isEmpty() ? AccountRules::defaultReaderType() : trimmed;
}

ReaderAccount toReaderAccount(const AccountRecord &record)
{
    return {record.id,
            record.username,
            record.displayName,
            record.isActive,
            record.readerCardNo,
            record.department,
            record.contact,
            normalizedReaderType(record.readerType)};
}

bool matchesFilter(const AccountRecord &record, const QString &filter)
{
    if (filter.isEmpty()) {
        return true;
    }
    return record.username.contains(filter, Qt::CaseInsensitive)
        || record.displayName.contains(filter, Qt::CaseInsensitive)
        || record.readerCardNo.contains(filter, Qt::CaseInsensitive);
}

QList<ReaderAccount> toSortedReaders(QList<AccountRecord> records, const QString &filter)
{
    QList<ReaderAccount> readers;
    for (const auto &record : records) {
        if (!matchesFilter(record, filter)) {
            continue;
        }
        readers.append(toReaderAccount(record));
    }
    std::sort(readers.begin(), readers.end(), [](const ReaderAccount &left,
                                                  const ReaderAccount &right) {
        return left.username.compare(right.username, Qt::CaseInsensitive) < 0;
    });
    return readers;
}
} // namespace

ReaderAccountService::ReaderAccountService(IAccountRepository &repository,
                                           const PasswordHasher &passwordHasher,
                                           ActiveLoanChecker activeLoanChecker)
    : m_repository(repository)
    , m_passwordHasher(passwordHasher)
    , m_activeLoanChecker(std::move(activeLoanChecker))
{
}

ReaderListResult ReaderAccountService::listReaders(const UserSession &session,
                                                   const QString &keyword) const
{
    if (!hasAdminAccess(session)) {
        const auto result = unauthorizedResult();
        return {result.ok, result.error, result.message, {}};
    }

    const QString filter = keyword.trimmed();
    return {true, AccountError::None, {}, toSortedReaders(m_repository.listReaders(), filter)};
}

ReaderListResult ReaderAccountService::listActiveReaders(const UserSession &session,
                                                         const QString &keyword) const
{
    if (!hasAdminAccess(session)) {
        const auto result = unauthorizedResult();
        return {result.ok, result.error, result.message, {}};
    }

    const QString filter = keyword.trimmed();
    return {true, AccountError::None, {},
            toSortedReaders(m_repository.listActiveReaders(), filter)};
}

AccountOperationResult ReaderAccountService::createReader(const UserSession &session,
                                                          const QString &username,
                                                          const QString &displayName,
                                                          const QString &password,
                                                          const ReaderProfileInput &profile)
{
    if (!hasAdminAccess(session)) {
        return unauthorizedResult();
    }

    const QString normalizedUsername = username.trimmed();
    const QString normalizedDisplayName = displayName.trimmed();
    if (const QString error = validateIdentity(normalizedUsername, normalizedDisplayName);
        !error.isEmpty()) {
        return AccountOperationResult::failure(AccountError::InvalidInput, error);
    }
    if (const QString error = validatePassword(password, true); !error.isEmpty()) {
        return AccountOperationResult::failure(AccountError::InvalidInput, error);
    }
    const ReaderProfileInput normalizedProfile = normalizeProfile(profile);
    if (const QString error = validateProfile(normalizedProfile); !error.isEmpty()) {
        return AccountOperationResult::failure(AccountError::InvalidInput, error);
    }
    if (m_repository.findByUsername(normalizedUsername)) {
        return AccountOperationResult::failure(AccountError::UsernameTaken,
                                               QStringLiteral("该用户名已被使用"));
    }
    if (!normalizedProfile.readerCardNo.isEmpty()
        && m_repository.findByReaderCardNo(normalizedProfile.readerCardNo)) {
        return AccountOperationResult::failure(AccountError::ReaderCardTaken,
                                               QStringLiteral("该读者证号已被使用"));
    }

    AccountRecord account;
    account.username = normalizedUsername;
    account.displayName = normalizedDisplayName;
    account.passwordHash = m_passwordHasher.hashPassword(password);
    account.role = UserRole::Reader;
    account.isActive = true;
    account.readerCardNo = normalizedProfile.readerCardNo;
    account.department = normalizedProfile.department;
    account.contact = normalizedProfile.contact;
    account.readerType = normalizedProfile.readerType;
    return m_repository.createReader(account);
}

AccountOperationResult ReaderAccountService::updateReader(const UserSession &session,
                                                          const ReaderUpdateInput &input)
{
    if (!hasAdminAccess(session)) {
        return unauthorizedResult();
    }

    const auto existing = m_repository.findById(input.id);
    if (!existing || existing->role != UserRole::Reader) {
        return AccountOperationResult::failure(AccountError::NotFound,
                                               QStringLiteral("未找到该读者账号"));
    }

    const QString normalizedUsername = input.username.trimmed();
    const QString normalizedDisplayName = input.displayName.trimmed();
    if (const QString error = validateIdentity(normalizedUsername, normalizedDisplayName);
        !error.isEmpty()) {
        return AccountOperationResult::failure(AccountError::InvalidInput, error);
    }
    if (const QString error = validatePassword(input.newPassword, false); !error.isEmpty()) {
        return AccountOperationResult::failure(AccountError::InvalidInput, error);
    }
    ReaderProfileInput profile;
    profile.readerCardNo = input.readerCardNo;
    profile.department = input.department;
    profile.contact = input.contact;
    profile.readerType = input.readerType;
    const ReaderProfileInput normalizedProfile = normalizeProfile(profile);
    if (const QString error = validateProfile(normalizedProfile); !error.isEmpty()) {
        return AccountOperationResult::failure(AccountError::InvalidInput, error);
    }
    if (!normalizedProfile.readerCardNo.isEmpty()) {
        const auto byCard = m_repository.findByReaderCardNo(normalizedProfile.readerCardNo);
        if (byCard && byCard->id != input.id) {
            return AccountOperationResult::failure(AccountError::ReaderCardTaken,
                                                   QStringLiteral("该读者证号已被使用"));
        }
    }

    const auto sameUsername = m_repository.findByUsername(normalizedUsername);
    if (sameUsername && sameUsername->id != input.id) {
        return AccountOperationResult::failure(AccountError::UsernameTaken,
                                               QStringLiteral("该用户名已被使用"));
    }

    AccountRecord updated = *existing;
    updated.username = normalizedUsername;
    updated.displayName = normalizedDisplayName;
    const bool replacePassword = !input.newPassword.isEmpty();
    if (replacePassword) {
        updated.passwordHash = m_passwordHasher.hashPassword(input.newPassword);
    }
    updated.readerCardNo = normalizedProfile.readerCardNo;
    updated.department = normalizedProfile.department;
    updated.contact = normalizedProfile.contact;
    updated.readerType = normalizedProfile.readerType;
    return m_repository.updateReader(updated, replacePassword);
}

AccountOperationResult ReaderAccountService::setReaderActive(const UserSession &session,
                                                             int readerId,
                                                             bool isActive)
{
    if (!hasAdminAccess(session)) {
        return unauthorizedResult();
    }

    const auto existing = m_repository.findById(readerId);
    if (!existing || existing->role != UserRole::Reader) {
        return AccountOperationResult::failure(AccountError::NotFound,
                                               QStringLiteral("未找到该读者账号"));
    }
    if (existing->isActive == isActive) {
        return AccountOperationResult::success();
    }
    if (!isActive && m_activeLoanChecker && m_activeLoanChecker(readerId)) {
        return AccountOperationResult::failure(
            AccountError::ActiveLoans,
            QStringLiteral("该读者仍有未归还图书，归还后再停用账号"));
    }

    return m_repository.setReaderActive(readerId, isActive);
}
