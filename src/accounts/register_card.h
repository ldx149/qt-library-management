#pragma once

#include "registration_service.h"

#include <QWidget>

class CaptchaWidget;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QShowEvent;

// 读者自主注册卡片：只收集注册表单并调用 RegistrationService，不直接访问数据库。
class RegisterCard : public QWidget
{
    Q_OBJECT

public:
    explicit RegisterCard(RegistrationService &registrationService, QWidget *parent = nullptr);

    // 清空全部输入、勾选状态与错误提示，并同步最新的验证码。
    void reset();

signals:
    void registrationSucceeded(const QString &username);
    void backRequested();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void refreshCaptcha();
    void syncCaptcha();
    void submit();
    void showError(const QString &message);
    void clearError();
    void focusField(RegistrationField field);

    RegistrationService &m_registrationService;
    QLineEdit *m_usernameEdit = nullptr;
    QLineEdit *m_passwordEdit = nullptr;
    QLineEdit *m_confirmPasswordEdit = nullptr;
    QLineEdit *m_captchaEdit = nullptr;
    CaptchaWidget *m_captchaWidget = nullptr;
    QCheckBox *m_agreementCheck = nullptr;
    QLabel *m_errorLabel = nullptr;
    QPushButton *m_submitButton = nullptr;
};
