#pragma once

#include <QDateTime>
#include <QString>

#include <functional>

// 桌面端本地图形验证码：四位易辨认字符、不区分大小写、一次验证后消费，
// 默认 5 分钟过期。时钟通过构造函数注入，便于测试过期边界。
class RegistrationCaptcha
{
public:
    using Clock = std::function<QDateTime()>;

    enum class Result {
        Ok,
        Empty,
        Wrong,
        Expired
    };

    static constexpr int kCodeLength = 4;
    static constexpr int kDefaultValiditySeconds = 5 * 60;

    explicit RegistrationCaptcha(Clock clock = {},
                                 int validitySeconds = kDefaultValiditySeconds);

    QString refresh();
    QString currentCode() const;
    Result verify(const QString &input);
    bool hasActiveChallenge() const;

private:
    static QString generateCode();
    QDateTime now() const;
    QDateTime expiryTime() const;

    Clock m_clock;
    int m_validitySeconds;
    QString m_code;
    QDateTime m_issuedAt;
    bool m_consumed = true;
};
