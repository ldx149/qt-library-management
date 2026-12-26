#pragma once

#include "account_types.h"

#include <QDialog>

class AuthService;
class RegisterCard;
class RegistrationService;
class QLabel;
class QLineEdit;
class QPushButton;
class QShowEvent;
class QStackedWidget;

class LoginDialog : public QDialog
{
public:
    explicit LoginDialog(AuthService &authService, RegistrationService &registrationService,
                         QWidget *parent = nullptr);

    UserSession session() const;

protected:
    void showEvent(QShowEvent *event) override;

private:
    void submit();
    void showError(const QString &message);
    void showRegisterPage();
    void showLoginPage();
    void handleRegistrationSucceeded(const QString &username);

    AuthService &m_authService;
    RegistrationService &m_registrationService;
    QStackedWidget *m_cardStack = nullptr;
    QWidget *m_loginPage = nullptr;
    RegisterCard *m_registerCard = nullptr;
    QLineEdit *m_usernameEdit = nullptr;
    QLineEdit *m_passwordEdit = nullptr;
    QLabel *m_errorLabel = nullptr;
    QLabel *m_noticeLabel = nullptr;
    QPushButton *m_loginButton = nullptr;
    QPushButton *m_registerButton = nullptr;
    UserSession m_session;
};
