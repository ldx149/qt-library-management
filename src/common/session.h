#pragma once

#include <QString>

// 全项目共享会话类型，由四号账号模块负责创建。
enum class UserRole {
    Unknown = 0,
    Admin = 1,
    Reader = 2,
};

struct UserSession {
    int userId = 0;
    QString username;
    UserRole role = UserRole::Unknown;
    QString displayName;

    bool isValid() const { return userId > 0 && role != UserRole::Unknown; }
    bool isAdmin() const { return role == UserRole::Admin; }
    bool isReader() const { return role == UserRole::Reader; }
    // 业务鉴权统一入口：只有来自有效会话的管理员才拥有管理权限。
    bool isValidAdmin() const { return isValid() && isAdmin(); }
};
