#pragma once

#include "common/session.h"

#include <QList>
#include <QString>

#include <optional>

enum class AccountError {
    None,
    Unauthorized,
    InvalidInput,
    InvalidCredentials,
    AccountDisabled,
    NotFound,
    UsernameTaken,
    ReaderCardTaken,
    ActiveLoans,
    Storage
};

struct AccountRecord {
    int id = 0;
    QString username;
    QString displayName;
    QString passwordHash;
    UserRole role = UserRole::Reader;
    bool isActive = true;
    QString readerCardNo;
    QString department;
    QString contact;
    QString readerType;
};

struct ReaderAccount {
    int id = 0;
    QString username;
    QString displayName;
    bool isActive = true;
    QString readerCardNo;
    QString department;
    QString contact;
    QString readerType;
};

struct LoginResult {
    bool ok = false;
    UserSession session;
    AccountError error = AccountError::None;
    QString message;
};

struct AccountOperationResult {
    bool ok = false;
    AccountError error = AccountError::None;
    QString message;

    static AccountOperationResult success()
    {
        return {true, AccountError::None, {}};
    }

    static AccountOperationResult failure(AccountError error, const QString &message)
    {
        return {false, error, message};
    }
};

struct ReaderListResult {
    bool ok = false;
    AccountError error = AccountError::None;
    QString message;
    QList<ReaderAccount> readers;
};

// 读者资料由管理员在新增/编辑时填写；读者类型留空时统一落为“普通读者”。
struct ReaderProfileInput {
    QString readerCardNo;
    QString department;
    QString contact;
    QString readerType;
};

struct ReaderUpdateInput {
    int id = 0;
    QString username;
    QString displayName;
    QString newPassword;
    QString readerCardNo;
    QString department;
    QString contact;
    QString readerType;
};

QString roleToString(UserRole role);
QString roleDisplayName(UserRole role);
std::optional<UserRole> roleFromString(const QString &value);
