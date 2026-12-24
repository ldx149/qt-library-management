#pragma once

#include <QRegularExpression>
#include <QString>

// 账号规则集中定义：管理员维护读者与读者自主注册共用同一套校验，避免两处规则漂移。
namespace AccountRules {

inline constexpr int kMinimumUsernameLength = 3;
inline constexpr int kMaximumUsernameLength = 32;
inline constexpr int kMinimumPasswordLength = 6;
inline constexpr int kMaximumPasswordLength = 72;
inline constexpr int kMaximumDisplayNameLength = 50;
inline constexpr int kMaximumReaderCardNoLength = 32;
inline constexpr int kMaximumDepartmentLength = 50;
inline constexpr int kMaximumContactLength = 64;
inline constexpr int kMaximumReaderTypeLength = 20;

inline QString defaultReaderType()
{
    return QStringLiteral("普通读者");
}

inline QString emptyDisplayText()
{
    return QStringLiteral("未填写");
}

inline bool isValidUsername(const QString &username)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9_.-]{3,32}$"));
    return pattern.match(username).hasMatch();
}

inline QString usernameRuleMessage()
{
    return QStringLiteral("用户名需为 3-32 位字母、数字、点、横线或下划线");
}

inline QString passwordRuleMessage()
{
    return QStringLiteral("密码长度需为 6-72 个字符");
}

inline QString displayNameError(const QString &value)
{
    if (value.isEmpty()) {
        return QStringLiteral("请输入姓名");
    }
    if (value.size() > kMaximumDisplayNameLength) {
        return QStringLiteral("姓名不能超过 50 个字符");
    }
    return {};
}

inline QString readerCardNoError(const QString &value)
{
    if (value.size() > kMaximumReaderCardNoLength) {
        return QStringLiteral("读者证号不能超过 32 个字符");
    }
    return {};
}

inline QString departmentError(const QString &value)
{
    return value.size() > kMaximumDepartmentLength
        ? QStringLiteral("院系/部门不能超过 50 个字符")
        : QString();
}

inline QString contactError(const QString &value)
{
    return value.size() > kMaximumContactLength
        ? QStringLiteral("联系方式不能超过 64 个字符")
        : QString();
}

inline QString readerTypeError(const QString &value)
{
    return value.size() > kMaximumReaderTypeLength
        ? QStringLiteral("读者类型不能超过 20 个字符")
        : QString();
}

inline QString readerProfileError(const QString &readerCardNo,
                                  const QString &department,
                                  const QString &contact,
                                  const QString &readerType)
{
    if (const QString error = readerCardNoError(readerCardNo); !error.isEmpty()) {
        return error;
    }
    if (const QString error = departmentError(department); !error.isEmpty()) {
        return error;
    }
    if (const QString error = contactError(contact); !error.isEmpty()) {
        return error;
    }
    return readerTypeError(readerType);
}

} // namespace AccountRules
