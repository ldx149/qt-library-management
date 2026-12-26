#include "reader_editor_dialog.h"

#include "account_rules.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

ReaderEditorDialog::ReaderEditorDialog(Mode mode,
                                       const ReaderAccount &reader,
                                       QWidget *parent)
    : QDialog(parent)
    , m_mode(mode)
{
    const bool isCreate = m_mode == Mode::Create;
    setWindowTitle(isCreate ? QStringLiteral("新增读者")
                            : QStringLiteral("编辑读者"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setMinimumWidth(480);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(28, 24, 28, 24);
    layout->setSpacing(16);

    auto *title = new QLabel(isCreate ? QStringLiteral("新增读者账号")
                                     : QStringLiteral("编辑读者信息"),
                             this);
    title->setObjectName(QStringLiteral("DialogTitle"));

    auto *form = new QFormLayout;
    form->setHorizontalSpacing(18);
    form->setVerticalSpacing(12);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    m_usernameEdit = new QLineEdit(this);
    m_usernameEdit->setObjectName(QStringLiteral("ReaderUsernameEdit"));
    m_usernameEdit->setPlaceholderText(QStringLiteral("字母、数字、点、横线或下划线"));
    m_displayNameEdit = new QLineEdit(this);
    m_displayNameEdit->setObjectName(QStringLiteral("ReaderDisplayNameEdit"));
    m_displayNameEdit->setPlaceholderText(QStringLiteral("读者姓名"));
    m_passwordEdit = new QLineEdit(this);
    m_passwordEdit->setObjectName(QStringLiteral("ReaderPasswordEdit"));
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setPlaceholderText(isCreate ? QStringLiteral("至少 6 个字符")
                                                : QStringLiteral("留空则不修改密码"));
    m_confirmPasswordEdit = new QLineEdit(this);
    m_confirmPasswordEdit->setObjectName(QStringLiteral("ReaderConfirmPasswordEdit"));
    m_confirmPasswordEdit->setEchoMode(QLineEdit::Password);
    m_confirmPasswordEdit->setPlaceholderText(QStringLiteral("再次输入密码"));

    m_readerCardNoEdit = new QLineEdit(this);
    m_readerCardNoEdit->setObjectName(QStringLiteral("ReaderCardNoEdit"));
    m_readerCardNoEdit->setPlaceholderText(QStringLiteral("选填，非空时全局唯一，最多 32 个字符"));
    m_readerCardNoEdit->setClearButtonEnabled(true);
    m_departmentEdit = new QLineEdit(this);
    m_departmentEdit->setObjectName(QStringLiteral("ReaderDepartmentEdit"));
    m_departmentEdit->setPlaceholderText(QStringLiteral("选填，如：信息工程学院，最多 50 个字符"));
    m_departmentEdit->setClearButtonEnabled(true);
    m_contactEdit = new QLineEdit(this);
    m_contactEdit->setObjectName(QStringLiteral("ReaderContactEdit"));
    m_contactEdit->setPlaceholderText(QStringLiteral("选填，电话或邮箱，最多 64 个字符"));
    m_contactEdit->setClearButtonEnabled(true);
    m_readerTypeEdit = new QLineEdit(this);
    m_readerTypeEdit->setObjectName(QStringLiteral("ReaderTypeEdit"));
    m_readerTypeEdit->setPlaceholderText(QStringLiteral("默认普通读者，最多 20 个字符"));

    m_usernameEdit->setText(reader.username);
    m_displayNameEdit->setText(reader.displayName);
    m_readerCardNoEdit->setText(reader.readerCardNo);
    m_departmentEdit->setText(reader.department);
    m_contactEdit->setText(reader.contact);
    m_readerTypeEdit->setText(reader.readerType.isEmpty()
                                  ? AccountRules::defaultReaderType()
                                  : reader.readerType);

    form->addRow(QStringLiteral("用户名"), m_usernameEdit);
    form->addRow(QStringLiteral("姓名"), m_displayNameEdit);
    form->addRow(QStringLiteral("读者证号"), m_readerCardNoEdit);
    form->addRow(QStringLiteral("院系/部门"), m_departmentEdit);
    form->addRow(QStringLiteral("联系方式"), m_contactEdit);
    form->addRow(QStringLiteral("读者类型"), m_readerTypeEdit);
    form->addRow(isCreate ? QStringLiteral("初始密码")
                          : QStringLiteral("新密码"),
                 m_passwordEdit);
    form->addRow(QStringLiteral("确认密码"), m_confirmPasswordEdit);

    m_errorLabel = new QLabel(this);
    m_errorLabel->setObjectName(QStringLiteral("ErrorLabel"));
    m_errorLabel->setWordWrap(true);
    m_errorLabel->hide();

    auto *buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("保存"));
    buttons->button(QDialogButtonBox::Ok)->setProperty("role", QStringLiteral("primary"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));

    layout->addWidget(title);
    layout->addLayout(form);
    layout->addWidget(m_errorLabel);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, [this] { accept(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_usernameEdit->setFocus();
    m_usernameEdit->selectAll();
}

QString ReaderEditorDialog::username() const
{
    return m_usernameEdit->text().trimmed();
}

QString ReaderEditorDialog::displayName() const
{
    return m_displayNameEdit->text().trimmed();
}

QString ReaderEditorDialog::password() const
{
    return m_passwordEdit->text();
}

QString ReaderEditorDialog::readerCardNo() const
{
    return m_readerCardNoEdit->text().trimmed();
}

QString ReaderEditorDialog::department() const
{
    return m_departmentEdit->text().trimmed();
}

QString ReaderEditorDialog::contact() const
{
    return m_contactEdit->text().trimmed();
}

QString ReaderEditorDialog::readerType() const
{
    return m_readerTypeEdit->text().trimmed();
}

void ReaderEditorDialog::accept()
{
    m_errorLabel->hide();
    if (m_usernameEdit->text().trimmed().isEmpty()) {
        m_errorLabel->setText(QStringLiteral("请输入用户名"));
        m_errorLabel->show();
        return;
    }
    if (m_displayNameEdit->text().trimmed().isEmpty()) {
        m_errorLabel->setText(QStringLiteral("请输入姓名"));
        m_errorLabel->show();
        return;
    }

    const bool passwordRequired = m_mode == Mode::Create;
    if (passwordRequired && m_passwordEdit->text().isEmpty()) {
        m_errorLabel->setText(QStringLiteral("请输入初始密码"));
        m_errorLabel->show();
        return;
    }
    if (m_passwordEdit->text() != m_confirmPasswordEdit->text()) {
        m_errorLabel->setText(QStringLiteral("两次输入的密码不一致"));
        m_errorLabel->show();
        return;
    }

    QDialog::accept();
}
