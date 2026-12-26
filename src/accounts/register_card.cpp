#include "register_card.h"

#include "captcha_widget.h"

#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShowEvent>
#include <QVBoxLayout>

namespace {
QLabel *makeFieldLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("FieldLabel"));
    return label;
}

QPushButton *makeLinkButton(const QString &text, const QString &objectName, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setObjectName(objectName);
    button->setCursor(Qt::PointingHandCursor);
    button->setFlat(true);
    return button;
}
} // namespace

RegisterCard::RegisterCard(RegistrationService &registrationService, QWidget *parent)
    : QWidget(parent)
    , m_registrationService(registrationService)
{
    setObjectName(QStringLiteral("RegisterCard"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(448);

    auto *cardLayout = new QVBoxLayout(this);
    cardLayout->setContentsMargins(26, 16, 26, 12);
    cardLayout->setSpacing(0);

    auto *accent = new QFrame(this);
    accent->setObjectName(QStringLiteral("AccentBar"));
    accent->setFixedSize(46, 4);

    auto *title = new QLabel(QStringLiteral("读者注册"), this);
    title->setObjectName(QStringLiteral("RegisterHeading"));
    auto *subtitle = new QLabel(QStringLiteral("注册后使用读者身份进入系统"), this);
    subtitle->setObjectName(QStringLiteral("LoginCaption"));

    m_usernameEdit = new QLineEdit(this);
    m_usernameEdit->setObjectName(QStringLiteral("RegisterUsernameEdit"));
    m_usernameEdit->setPlaceholderText(QStringLiteral("3-32 位字母、数字、点、横线或下划线"));
    m_usernameEdit->setClearButtonEnabled(true);
    m_usernameEdit->setAccessibleName(QStringLiteral("用户名"));

    m_passwordEdit = new QLineEdit(this);
    m_passwordEdit->setObjectName(QStringLiteral("RegisterPasswordEdit"));
    m_passwordEdit->setPlaceholderText(QStringLiteral("至少 6 位，最多 72 个字符"));
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setAccessibleName(QStringLiteral("密码"));

    m_confirmPasswordEdit = new QLineEdit(this);
    m_confirmPasswordEdit->setObjectName(QStringLiteral("RegisterConfirmPasswordEdit"));
    m_confirmPasswordEdit->setPlaceholderText(QStringLiteral("再次输入密码"));
    m_confirmPasswordEdit->setEchoMode(QLineEdit::Password);
    m_confirmPasswordEdit->setAccessibleName(QStringLiteral("确认密码"));

    m_captchaEdit = new QLineEdit(this);
    m_captchaEdit->setObjectName(QStringLiteral("RegisterCaptchaEdit"));
    m_captchaEdit->setPlaceholderText(QStringLiteral("请输入验证码"));
    m_captchaEdit->setMaxLength(RegistrationCaptcha::kCodeLength);
    m_captchaEdit->setAccessibleName(QStringLiteral("验证码"));

    m_captchaWidget = new CaptchaWidget(this);
    auto *refreshCaptchaButton = new QPushButton(QStringLiteral("刷新"), this);
    refreshCaptchaButton->setObjectName(QStringLiteral("RefreshCaptchaButton"));
    refreshCaptchaButton->setAutoDefault(false);
    refreshCaptchaButton->setCursor(Qt::PointingHandCursor);
    refreshCaptchaButton->setFixedHeight(40);

    auto *captchaRow = new QHBoxLayout;
    captchaRow->setContentsMargins(0, 0, 0, 0);
    captchaRow->setSpacing(8);
    captchaRow->addWidget(m_captchaEdit, 1);
    captchaRow->addWidget(m_captchaWidget, 0, Qt::AlignVCenter);
    captchaRow->addWidget(refreshCaptchaButton, 0, Qt::AlignVCenter);

    m_agreementCheck = new QCheckBox(QStringLiteral("我已阅读并同意账号使用规则"), this);
    m_agreementCheck->setObjectName(QStringLiteral("AgreementCheckBox"));
    m_agreementCheck->setCursor(Qt::PointingHandCursor);
    m_agreementCheck->setToolTip(
        QStringLiteral("账号仅限本人使用，请妥善保管密码并如实填写资料；违规账号将被停用。"));

    m_errorLabel = new QLabel(this);
    m_errorLabel->setObjectName(QStringLiteral("ErrorLabel"));
    m_errorLabel->setWordWrap(true);
    m_errorLabel->hide();

    m_submitButton = new QPushButton(QStringLiteral("提交注册"), this);
    m_submitButton->setObjectName(QStringLiteral("RegisterSubmitButton"));
    m_submitButton->setProperty("role", QStringLiteral("primary"));
    m_submitButton->setAutoDefault(false);
    m_submitButton->setCursor(Qt::PointingHandCursor);

    auto *backButton =
        makeLinkButton(QStringLiteral("返回登录"), QStringLiteral("BackToLoginButton"), this);
    backButton->setAutoDefault(false);

    auto *backRow = new QHBoxLayout;
    backRow->setContentsMargins(0, 0, 0, 0);
    backRow->addStretch();
    backRow->addWidget(backButton);

    cardLayout->addWidget(accent);
    cardLayout->addSpacing(4);
    cardLayout->addWidget(title);
    cardLayout->addWidget(subtitle);
    cardLayout->addSpacing(8);
    cardLayout->addWidget(makeFieldLabel(QStringLiteral("用户名"), this));
    cardLayout->addWidget(m_usernameEdit);
    cardLayout->addSpacing(4);
    cardLayout->addWidget(makeFieldLabel(QStringLiteral("密码"), this));
    cardLayout->addWidget(m_passwordEdit);
    cardLayout->addSpacing(4);
    cardLayout->addWidget(makeFieldLabel(QStringLiteral("确认密码"), this));
    cardLayout->addWidget(m_confirmPasswordEdit);
    cardLayout->addSpacing(4);
    cardLayout->addWidget(makeFieldLabel(QStringLiteral("验证码"), this));
    cardLayout->addLayout(captchaRow);
    cardLayout->addSpacing(4);
    cardLayout->addWidget(m_agreementCheck);
    cardLayout->addWidget(m_errorLabel);
    cardLayout->addSpacing(6);
    cardLayout->addWidget(m_submitButton);
    cardLayout->addLayout(backRow);

    connect(m_submitButton, &QPushButton::clicked, this, [this] { submit(); });
    connect(refreshCaptchaButton, &QPushButton::clicked, this, [this] {
        clearError();
        refreshCaptcha();
    });
    connect(backButton, &QPushButton::clicked, this, &RegisterCard::backRequested);

    connect(m_usernameEdit, &QLineEdit::returnPressed, this, [this] {
        m_passwordEdit->setFocus();
    });
    connect(m_passwordEdit, &QLineEdit::returnPressed, this, [this] {
        m_confirmPasswordEdit->setFocus();
    });
    connect(m_confirmPasswordEdit, &QLineEdit::returnPressed, this, [this] {
        m_captchaEdit->setFocus();
    });
    connect(m_captchaEdit, &QLineEdit::returnPressed, this, [this] { submit(); });

    for (QLineEdit *edit : {m_usernameEdit, m_passwordEdit, m_confirmPasswordEdit, m_captchaEdit}) {
        connect(edit, &QLineEdit::textEdited, this, [this] { clearError(); });
    }
    connect(m_agreementCheck, &QCheckBox::clicked, this, [this] { clearError(); });

    syncCaptcha();
}

void RegisterCard::reset()
{
    m_usernameEdit->clear();
    m_passwordEdit->clear();
    m_confirmPasswordEdit->clear();
    m_captchaEdit->clear();
    m_agreementCheck->setChecked(false);
    clearError();
    syncCaptcha();
}

void RegisterCard::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_usernameEdit->setFocus();
}

void RegisterCard::refreshCaptcha()
{
    m_captchaWidget->setCode(m_registrationService.refreshCaptcha());
    m_captchaEdit->clear();
    m_captchaEdit->setFocus();
}

void RegisterCard::syncCaptcha()
{
    QString code = m_registrationService.currentCaptchaCode();
    if (code.isEmpty()) {
        code = m_registrationService.refreshCaptcha();
    }
    m_captchaWidget->setCode(code);
    m_captchaEdit->clear();
}

void RegisterCard::submit()
{
    clearError();
    const RegistrationInput input{m_usernameEdit->text(),
                                  m_passwordEdit->text(),
                                  m_confirmPasswordEdit->text(),
                                  m_captchaEdit->text(),
                                  m_agreementCheck->isChecked()};
    const RegistrationResult result = m_registrationService.registerReader(input);
    if (!result.ok) {
        showError(result.message);
        // 业务层在验证码参与校验后总会换发新码；空验证码或前置字段错误不会消费旧码。
        syncCaptcha();
        focusField(result.field);
        return;
    }

    const QString registeredUsername = m_usernameEdit->text().trimmed();
    reset();
    emit registrationSucceeded(registeredUsername);
}

void RegisterCard::showError(const QString &message)
{
    m_errorLabel->setText(message);
    m_errorLabel->show();
}

void RegisterCard::clearError()
{
    m_errorLabel->clear();
    m_errorLabel->hide();
}

void RegisterCard::focusField(RegistrationField field)
{
    switch (field) {
    case RegistrationField::Username:
        m_usernameEdit->setFocus();
        m_usernameEdit->selectAll();
        break;
    case RegistrationField::Password:
        m_passwordEdit->setFocus();
        m_passwordEdit->selectAll();
        break;
    case RegistrationField::ConfirmPassword:
        m_confirmPasswordEdit->setFocus();
        m_confirmPasswordEdit->selectAll();
        break;
    case RegistrationField::Captcha:
        m_captchaEdit->setFocus();
        break;
    case RegistrationField::Agreement:
        m_agreementCheck->setFocus();
        break;
    case RegistrationField::General:
    case RegistrationField::None:
        break;
    }
}
