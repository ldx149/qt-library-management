#include "login_dialog.h"

#include "auth_service.h"
#include "app/image_backdrop_widget.h"
#include "app/library_brand_widget.h"
#include "register_card.h"
#include "registration_service.h"

#include <QApplication>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QShowEvent>
#include <QStackedWidget>
#include <QVBoxLayout>

LoginDialog::LoginDialog(AuthService &authService, RegistrationService &registrationService,
                         QWidget *parent)
    : QDialog(parent)
    , m_authService(authService)
    , m_registrationService(registrationService)
{
    setWindowTitle(QStringLiteral("登录 - 图书管理系统"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setMinimumSize(1080, 700);
    resize(1180, 760);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    auto *header = new QFrame(this);
    header->setObjectName(QStringLiteral("TopBanner"));
    header->setFixedHeight(88);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(32, 12, 32, 12);
    headerLayout->setSpacing(20);
    headerLayout->addWidget(new LibraryBrandWidget(header));
    headerLayout->addStretch();

    auto *hours =
        new QLabel(QStringLiteral("开放时间  周一至周日  7:30 - 22:30"), header);
    hours->setObjectName(QStringLiteral("OpeningHours"));
    headerLayout->addWidget(hours);

    auto *backdrop =
        new ImageBackdropWidget(QStringLiteral(":/images/login-background.png"), this);
    auto *backdropLayout = new QHBoxLayout(backdrop);
    backdropLayout->setContentsMargins(48, 54, 48, 24);
    backdropLayout->setSpacing(0);
    backdropLayout->addSpacing(36);
    backdropLayout->addStretch();

    m_cardStack = new QStackedWidget(backdrop);
    m_cardStack->setObjectName(QStringLiteral("CardStack"));
    m_cardStack->setFixedWidth(448);

    m_loginPage = new QWidget(m_cardStack);
    m_loginPage->setObjectName(QStringLiteral("LoginPage"));
    auto *loginPageLayout = new QHBoxLayout(m_loginPage);
    loginPageLayout->setContentsMargins(0, 0, 0, 0);
    loginPageLayout->setSpacing(0);

    auto *card = new QFrame(m_loginPage);
    card->setObjectName(QStringLiteral("LoginCard"));
    card->setFixedWidth(348);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(30, 24, 30, 24);
    cardLayout->setSpacing(8);

    auto *accent = new QFrame(card);
    accent->setObjectName(QStringLiteral("AccentBar"));
    accent->setFixedSize(46, 4);

    auto *title = new QLabel(QStringLiteral("账号登录"), card);
    title->setObjectName(QStringLiteral("LoginHeading"));
    auto *subtitle = new QLabel(QStringLiteral("读者与馆员统一入口"), card);
    subtitle->setObjectName(QStringLiteral("LoginCaption"));

    auto *usernameLabel = new QLabel(QStringLiteral("用户名"), card);
    usernameLabel->setObjectName(QStringLiteral("FieldLabel"));
    m_usernameEdit = new QLineEdit(card);
    m_usernameEdit->setObjectName(QStringLiteral("UsernameEdit"));
    m_usernameEdit->setPlaceholderText(QStringLiteral("请输入用户名"));
    m_usernameEdit->setClearButtonEnabled(true);

    auto *passwordLabel = new QLabel(QStringLiteral("密码"), card);
    passwordLabel->setObjectName(QStringLiteral("FieldLabel"));
    m_passwordEdit = new QLineEdit(card);
    m_passwordEdit->setObjectName(QStringLiteral("PasswordEdit"));
    m_passwordEdit->setPlaceholderText(QStringLiteral("请输入密码"));
    m_passwordEdit->setEchoMode(QLineEdit::Password);

    m_errorLabel = new QLabel(card);
    m_errorLabel->setObjectName(QStringLiteral("ErrorLabel"));
    m_errorLabel->setWordWrap(true);
    m_errorLabel->hide();

    m_noticeLabel = new QLabel(card);
    m_noticeLabel->setObjectName(QStringLiteral("NoticeLabel"));
    m_noticeLabel->setWordWrap(true);
    m_noticeLabel->hide();

    m_loginButton = new QPushButton(QStringLiteral("登录"), card);
    m_loginButton->setObjectName(QStringLiteral("LoginButton"));
    m_loginButton->setProperty("role", QStringLiteral("primary"));
    m_loginButton->setDefault(true);

    auto *footerText = new QLabel(QStringLiteral("还没有账号？"), card);
    footerText->setObjectName(QStringLiteral("LoginFooterText"));
    m_registerButton = new QPushButton(QStringLiteral("立即注册"), card);
    m_registerButton->setObjectName(QStringLiteral("ShowRegisterButton"));
    m_registerButton->setCursor(Qt::PointingHandCursor);
    m_registerButton->setFlat(true);
    m_registerButton->setAutoDefault(false);
    auto *footerRow = new QHBoxLayout;
    footerRow->setContentsMargins(0, 0, 0, 0);
    footerRow->setSpacing(2);
    footerRow->addWidget(footerText);
    footerRow->addStretch();
    footerRow->addWidget(m_registerButton);

    auto *forgotPasswordButton = new QPushButton(QStringLiteral("忘记密码 / 账号问题"), card);
    forgotPasswordButton->setObjectName(QStringLiteral("ForgotPasswordButton"));
    forgotPasswordButton->setCursor(Qt::PointingHandCursor);
    forgotPasswordButton->setFlat(true);
    forgotPasswordButton->setAutoDefault(false);
    auto *exitButton = new QPushButton(QStringLiteral("退出"), card);
    exitButton->setObjectName(QStringLiteral("ExitButton"));
    exitButton->setCursor(Qt::PointingHandCursor);
    exitButton->setFlat(true);
    exitButton->setAutoDefault(false);
    auto *helpRow = new QHBoxLayout;
    helpRow->setContentsMargins(0, 0, 0, 0);
    helpRow->setSpacing(2);
    helpRow->addWidget(forgotPasswordButton);
    helpRow->addStretch();
    helpRow->addWidget(exitButton);

    cardLayout->addWidget(accent);
    cardLayout->addSpacing(4);
    cardLayout->addWidget(title);
    cardLayout->addWidget(subtitle);
    cardLayout->addSpacing(14);
    cardLayout->addWidget(usernameLabel);
    cardLayout->addWidget(m_usernameEdit);
    cardLayout->addSpacing(0);
    cardLayout->addWidget(passwordLabel);
    cardLayout->addWidget(m_passwordEdit);
    cardLayout->addWidget(m_errorLabel);
    cardLayout->addWidget(m_noticeLabel);
    cardLayout->addSpacing(6);
    cardLayout->addWidget(m_loginButton);
    cardLayout->addSpacing(2);
    cardLayout->addLayout(footerRow);
    cardLayout->addLayout(helpRow);

    loginPageLayout->addWidget(card, 0, Qt::AlignTop | Qt::AlignHCenter);
    m_cardStack->addWidget(m_loginPage);

    m_registerCard = new RegisterCard(m_registrationService, m_cardStack);
    m_cardStack->addWidget(m_registerCard);
    m_cardStack->setCurrentWidget(m_loginPage);

    backdropLayout->addWidget(m_cardStack, 0, Qt::AlignTop);
    backdropLayout->addStretch();

    rootLayout->addWidget(header);
    rootLayout->addWidget(backdrop, 1);

    connect(m_loginButton, &QPushButton::clicked, this, [this] { submit(); });
    connect(m_passwordEdit, &QLineEdit::returnPressed, this, [this] { submit(); });
    connect(exitButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_registerButton, &QPushButton::clicked, this, [this] { showRegisterPage(); });
    connect(forgotPasswordButton, &QPushButton::clicked, this, [this] {
        m_errorLabel->hide();
        m_noticeLabel->setText(
            QStringLiteral("请携带有效证件到图书馆服务台，或联系管理员协助重置密码、处理账号问题。"));
        m_noticeLabel->show();
    });
    connect(m_registerCard, &RegisterCard::registrationSucceeded, this,
            [this](const QString &username) { handleRegistrationSucceeded(username); });
    connect(m_registerCard, &RegisterCard::backRequested, this, [this] { showLoginPage(); });
}

UserSession LoginDialog::session() const
{
    return m_session;
}

void LoginDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);

    if (auto *screen = QGuiApplication::primaryScreen()) {
        const QRect available = screen->availableGeometry();
        move(available.center() - rect().center());
    }
    if (m_cardStack->currentWidget() == m_registerCard) {
        m_registerCard->setFocus();
    } else {
        m_usernameEdit->setFocus();
    }
}

void LoginDialog::submit()
{
    m_errorLabel->hide();
    m_noticeLabel->hide();
    m_loginButton->setEnabled(false);
    QApplication::setOverrideCursor(Qt::WaitCursor);

    const LoginResult result =
        m_authService.login(m_usernameEdit->text(), m_passwordEdit->text());

    QApplication::restoreOverrideCursor();
    m_loginButton->setEnabled(true);

    if (!result.ok) {
        showError(result.message);
        m_passwordEdit->selectAll();
        m_passwordEdit->setFocus();
        return;
    }

    m_session = result.session;
    accept();
}

void LoginDialog::showError(const QString &message)
{
    m_errorLabel->setText(message);
    m_errorLabel->show();
}

void LoginDialog::showRegisterPage()
{
    m_errorLabel->hide();
    m_noticeLabel->hide();
    m_registerCard->reset();
    m_loginButton->setDefault(false);
    m_cardStack->setCurrentWidget(m_registerCard);
    m_registerCard->setFocus();
}

void LoginDialog::showLoginPage()
{
    m_registerCard->reset();
    m_loginButton->setDefault(true);
    m_cardStack->setCurrentWidget(m_loginPage);
    m_usernameEdit->setFocus();
}

void LoginDialog::handleRegistrationSucceeded(const QString &username)
{
    m_loginButton->setDefault(true);
    m_cardStack->setCurrentWidget(m_loginPage);
    m_passwordEdit->clear();
    m_errorLabel->hide();
    m_usernameEdit->setText(username);
    m_noticeLabel->setText(QStringLiteral("注册成功，请使用新账号登录"));
    m_noticeLabel->show();
    m_usernameEdit->setFocus();
    m_usernameEdit->setCursorPosition(m_usernameEdit->text().size());
}
