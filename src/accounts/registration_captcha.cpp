#include "registration_captcha.h"

#include <QRandomGenerator>

namespace {
// 去掉容易混淆的 I、O、0、1，保证四位字符在卡片上易辨认。
const QString kCaptchaAlphabet = QStringLiteral("ABCDEFGHJKLMNPQRSTUVWXYZ23456789");
} // namespace

RegistrationCaptcha::RegistrationCaptcha(Clock clock, int validitySeconds)
    : m_clock(std::move(clock))
    , m_validitySeconds(validitySeconds > 0 ? validitySeconds : kDefaultValiditySeconds)
{
    if (!m_clock) {
        m_clock = [] { return QDateTime::currentDateTimeUtc(); };
    }
}

QDateTime RegistrationCaptcha::now() const
{
    return m_clock().toUTC();
}

QDateTime RegistrationCaptcha::expiryTime() const
{
    return m_issuedAt.addSecs(m_validitySeconds);
}

QString RegistrationCaptcha::generateCode()
{
    QString code;
    code.reserve(kCodeLength);
    for (int index = 0; index < kCodeLength; ++index) {
        code.append(kCaptchaAlphabet.at(
            QRandomGenerator::global()->bounded(kCaptchaAlphabet.size())));
    }
    return code;
}

QString RegistrationCaptcha::refresh()
{
    const QString previous = m_code;
    QString next = generateCode();
    while (next == previous) {
        next = generateCode();
    }
    m_code = next;
    m_issuedAt = now();
    m_consumed = false;
    return m_code;
}

QString RegistrationCaptcha::currentCode() const
{
    return m_consumed ? QString() : m_code;
}

bool RegistrationCaptcha::hasActiveChallenge() const
{
    return !m_consumed && !m_code.isEmpty() && now() <= expiryTime();
}

RegistrationCaptcha::Result RegistrationCaptcha::verify(const QString &input)
{
    const QString normalized = input.trimmed().toUpper();
    if (normalized.isEmpty()) {
        return Result::Empty;
    }
    if (m_consumed || m_code.isEmpty()) {
        // 已消费或被刷新替换的旧码不可再用；调用方随后应刷新到新码。
        return Result::Wrong;
    }

    const bool expired = now() > expiryTime();
    const QString expected = m_code;
    // 一次验证后即消费：无论本次答案是否正确，旧码都不再有效。
    m_consumed = true;
    if (expired) {
        return Result::Expired;
    }
    return normalized == expected ? Result::Ok : Result::Wrong;
}
