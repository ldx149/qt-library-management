#include "registration_service.h"

#include "account_repository.h"
#include "account_rules.h"
#include "password_hasher.h"

RegistrationService::RegistrationService(IAccountRepository &repository,
                                         const PasswordHasher &passwordHasher,
                                         RegistrationCaptcha::Clock clock)
    : m_repository(repository)
    , m_passwordHasher(passwordHasher)
    , m_captcha(std::move(clock))
{
    m_captcha.refresh();
}

QString RegistrationService::refreshCaptcha()
{
    return m_captcha.refresh();
}

QString RegistrationService::currentCaptchaCode() const
{
    return m_captcha.currentCode();
}

RegistrationResult RegistrationService::registerReader(const RegistrationInput &input)
{
    using Field = RegistrationField;

    const QString username = input.username.trimmed();
    if (username.isEmpty()) {
        return RegistrationResult::failure(AccountError::InvalidInput, Field::Username,
                                           QStringLiteral("请输入用户名"));
    }
    if (!AccountRules::isValidUsername(username)) {
        return RegistrationResult::failure(AccountError::InvalidInput, Field::Username,
                                           AccountRules::usernameRuleMessage());
    }

    if (input.password.isEmpty()) {
        return RegistrationResult::failure(AccountError::InvalidInput, Field::Password,
                                           QStringLiteral("请输入密码"));
    }
    if (input.password.size() < AccountRules::kMinimumPasswordLength
        || input.password.size() > AccountRules::kMaximumPasswordLength) {
        return RegistrationResult::failure(AccountError::InvalidInput, Field::Password,
                                           AccountRules::passwordRuleMessage());
    }
    if (input.confirmPassword.isEmpty()) {
        return RegistrationResult::failure(AccountError::InvalidInput, Field::ConfirmPassword,
                                           QStringLiteral("请再次输入密码"));
    }
    if (input.password != input.confirmPassword) {
        return RegistrationResult::failure(AccountError::InvalidInput, Field::ConfirmPassword,
                                           QStringLiteral("两次输入的密码不一致"));
    }

    const RegistrationCaptcha::Result captcha = m_captcha.verify(input.captcha);
    if (captcha != RegistrationCaptcha::Result::Ok) {
        if (captcha == RegistrationCaptcha::Result::Empty) {
            return RegistrationResult::failure(AccountError::InvalidInput, Field::Captcha,
                                               QStringLiteral("请输入验证码"));
        }
        const bool expired = captcha == RegistrationCaptcha::Result::Expired;
        m_captcha.refresh();
        return RegistrationResult::failure(
            AccountError::InvalidInput, Field::Captcha,
            expired ? QStringLiteral("验证码已过期，请点击刷新后重试")
                    : QStringLiteral("验证码错误或已失效，请点击刷新后重试"));
    }

    // 验证码已经被消费。之后无论成功还是失败都立即换一个新码，旧码不会再次生效。
    if (!input.agreedToTerms) {
        m_captcha.refresh();
        return RegistrationResult::failure(AccountError::InvalidInput, Field::Agreement,
                                           QStringLiteral("请阅读并同意账号使用规则"));
    }

    if (m_repository.findByUsername(username)) {
        m_captcha.refresh();
        return RegistrationResult::failure(AccountError::UsernameTaken, Field::Username,
                                           QStringLiteral("该用户名已被使用"));
    }

    AccountRecord account;
    account.username = username;
    account.displayName = username;
    account.passwordHash = m_passwordHasher.hashPassword(input.password);
    account.role = UserRole::Reader;
    account.isActive = true;
    account.readerCardNo.clear();
    account.department.clear();
    account.contact.clear();
    account.readerType = AccountRules::defaultReaderType();

    const AccountOperationResult created = m_repository.createReader(account);
    m_captcha.refresh();
    if (!created.ok) {
        const Field field = created.error == AccountError::UsernameTaken ? Field::Username
                                                                         : Field::General;
        return {false, created.error, created.message, field};
    }
    return RegistrationResult::success();
}
