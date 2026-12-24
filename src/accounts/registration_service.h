#pragma once

#include "account_types.h"
#include "registration_captcha.h"

class IAccountRepository;
class PasswordHasher;

enum class RegistrationField {
    None,
    Username,
    Password,
    ConfirmPassword,
    Captcha,
    Agreement,
    General
};

struct RegistrationInput {
    QString username;
    QString password;
    QString confirmPassword;
    QString captcha;
    bool agreedToTerms = false;
};

struct RegistrationResult {
    bool ok = false;
    AccountError error = AccountError::None;
    QString message;
    RegistrationField field = RegistrationField::None;

    static RegistrationResult success()
    {
        return {true, AccountError::None, QString(), RegistrationField::None};
    }

    static RegistrationResult failure(AccountError error,
                                      RegistrationField field,
                                      const QString &message)
    {
        return {false, error, message, field};
    }
};

// 读者自主注册服务：只接收界面输入，角色固定为 reader、默认启用、
// 显示名称取用户名；不接受任何来自界面的角色或启用状态参数。
class RegistrationService
{
public:
    RegistrationService(IAccountRepository &repository,
                        const PasswordHasher &passwordHasher,
                        RegistrationCaptcha::Clock clock = {});

    QString refreshCaptcha();
    QString currentCaptchaCode() const;
    RegistrationResult registerReader(const RegistrationInput &input);

private:
    IAccountRepository &m_repository;
    const PasswordHasher &m_passwordHasher;
    RegistrationCaptcha m_captcha;
};
