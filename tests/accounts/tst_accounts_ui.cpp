#include "accounts/auth_service.h"
#include "accounts/captcha_widget.h"
#include "accounts/in_memory_account_repository.h"
#include "accounts/password_hasher.h"
#include "accounts/reader_account_service.h"
#include "accounts/reader_editor_dialog.h"
#include "accounts/reader_management_page.h"
#include "accounts/register_card.h"
#include "accounts/registration_service.h"
#include "accounts/sqlite_account_repository.h"
#include "app/library_database.h"
#include "app/main_window.h"
#include "catalog/book_service.h"
#include "circulation/circulation_service.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSqlError>
#include <QSqlQuery>
#include <QStackedWidget>
#include <QStringList>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

// Reuse the production main.cpp (renaming its entry point) so the UI tests render
// with the exact application stylesheet without duplicating or refactoring it.
#define main qt_library_application_main
#include "../../src/main.cpp"
#undef main

namespace {

AccountRecord makeAccount(int id,
                          const QString &username,
                          const QString &displayName,
                          UserRole role,
                          const PasswordHasher &hasher,
                          const QString &password)
{
    AccountRecord account;
    account.id = id;
    account.username = username;
    account.displayName = displayName;
    account.passwordHash = hasher.hashPassword(password);
    account.role = role;
    account.isActive = true;
    return account;
}

void typeInto(QLineEdit *edit, const QString &text)
{
    edit->setFocus();
    edit->selectAll();
    QTest::keyClick(edit, Qt::Key_Backspace);
    if (!text.isEmpty()) {
        QTest::keyClicks(edit, text);
    }
}

void maybeSaveScreenshot(QWidget &widget, const QString &fileName)
{
    const QString directory = qEnvironmentVariable("ACCOUNTS_SCREENSHOT_DIR");
    if (directory.isEmpty()) {
        return;
    }
    QDir().mkpath(directory);
    QCoreApplication::processEvents();
    widget.grab().save(QDir(directory).filePath(fileName));
}

int rowForUsername(const QAbstractItemModel &model, const QString &username)
{
    for (int row = 0; row < model.rowCount(); ++row) {
        if (model.index(row, 0).data().toString() == username) {
            return row;
        }
    }
    return -1;
}

QString cell(const QAbstractItemModel &model, int row, int column)
{
    return model.index(row, column).data().toString();
}

} // namespace

class AccountsUiTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void registrationDialogFlow();
    void readerProfilePageAndDialogs();
    void legacyDatabaseMigrationAndSqliteRegistration();
    void previousReleaseGainsReaderCardIndexAfterBackup();
};

void AccountsUiTest::initTestCase()
{
    qApp->setStyleSheet(applicationStyleSheet());
}

void AccountsUiTest::registrationDialogFlow()
{
    const PasswordHasher hasher(1000);
    InMemoryAccountRepository repository({
        makeAccount(1, QStringLiteral("admin"), QStringLiteral("管理员"), UserRole::Admin,
                    hasher, QStringLiteral("Admin123")),
        makeAccount(2, QStringLiteral("taken_reader"), QStringLiteral("已存在读者"),
                    UserRole::Reader, hasher, QStringLiteral("Reader123")),
    });
    AuthService authService(repository, hasher);
    RegistrationService registrationService(repository, hasher);

    LoginDialog dialog(authService, registrationService);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QTest::qWait(50);

    auto *stack = dialog.findChild<QStackedWidget *>(QStringLiteral("CardStack"));
    QVERIFY(stack);
    auto *loginPage = stack->findChild<QWidget *>(QStringLiteral("LoginPage"));
    auto *loginCard = stack->findChild<QWidget *>(QStringLiteral("LoginCard"));
    auto *registerCard = stack->findChild<RegisterCard *>();
    QVERIFY(loginPage);
    QVERIFY(loginCard);
    QVERIFY(registerCard);
    QCOMPARE(stack->currentWidget(), loginPage);

    auto *usernameEdit = loginCard->findChild<QLineEdit *>(QStringLiteral("UsernameEdit"));
    auto *passwordEdit = loginCard->findChild<QLineEdit *>(QStringLiteral("PasswordEdit"));
    auto *loginButton = loginCard->findChild<QPushButton *>(QStringLiteral("LoginButton"));
    auto *loginError = loginCard->findChild<QLabel *>(QStringLiteral("ErrorLabel"));
    auto *notice = loginCard->findChild<QLabel *>(QStringLiteral("NoticeLabel"));
    auto *registerEntry = loginCard->findChild<QPushButton *>(QStringLiteral("ShowRegisterButton"));
    auto *forgotButton =
        loginCard->findChild<QPushButton *>(QStringLiteral("ForgotPasswordButton"));
    QVERIFY(usernameEdit);
    QVERIFY(passwordEdit);
    QVERIFY(loginButton);
    QVERIFY(loginError);
    QVERIFY(notice);
    QVERIFY(registerEntry);
    QVERIFY(forgotButton);
    QVERIFY(loginError->isHidden());
    QVERIFY(notice->isHidden());
    QCOMPARE(registerEntry->text(), QStringLiteral("立即注册"));
    QCOMPARE(forgotButton->text(), QStringLiteral("忘记密码 / 账号问题"));
    QVERIFY(!loginButton->isDefault() == false);
    maybeSaveScreenshot(dialog, QStringLiteral("login.png"));

    // "Forgot password" only shows guidance and never resets or changes an account.
    auto storedBefore = repository.findByUsername(QStringLiteral("taken_reader"));
    QVERIFY(storedBefore.has_value());
    const QString hashBefore = storedBefore->passwordHash;
    QTest::mouseClick(forgotButton, Qt::LeftButton);
    QVERIFY(notice->isVisible());
    QVERIFY(notice->text().contains(QStringLiteral("管理员")));
    QVERIFY(notice->text().contains(QStringLiteral("密码")));
    QVERIFY(loginError->isHidden());
    QCOMPARE(repository.findByUsername(QStringLiteral("taken_reader"))->passwordHash, hashBefore);
    maybeSaveScreenshot(dialog, QStringLiteral("login-forgot-notice.png"));

    // Registration is a full-page switch inside the same dialog, and back clears the form.
    QTest::mouseClick(registerEntry, Qt::LeftButton);
    QCOMPARE(stack->currentWidget(), static_cast<QWidget *>(registerCard));
    QVERIFY(registerCard->isVisible());
    QVERIFY(notice->isHidden());
    QVERIFY(!loginButton->isDefault());

    auto *registerUsername =
        registerCard->findChild<QLineEdit *>(QStringLiteral("RegisterUsernameEdit"));
    auto *registerPassword =
        registerCard->findChild<QLineEdit *>(QStringLiteral("RegisterPasswordEdit"));
    auto *registerConfirm =
        registerCard->findChild<QLineEdit *>(QStringLiteral("RegisterConfirmPasswordEdit"));
    auto *registerCaptchaEdit =
        registerCard->findChild<QLineEdit *>(QStringLiteral("RegisterCaptchaEdit"));
    auto *captcha = dynamic_cast<CaptchaWidget *>(
        registerCard->findChild<QWidget *>(QStringLiteral("CaptchaWidget")));
    auto *refreshCaptcha =
        registerCard->findChild<QPushButton *>(QStringLiteral("RefreshCaptchaButton"));
    auto *agreement =
        registerCard->findChild<QCheckBox *>(QStringLiteral("AgreementCheckBox"));
    auto *submit =
        registerCard->findChild<QPushButton *>(QStringLiteral("RegisterSubmitButton"));
    auto *back =
        registerCard->findChild<QPushButton *>(QStringLiteral("BackToLoginButton"));
    auto *registerError = registerCard->findChild<QLabel *>(QStringLiteral("ErrorLabel"));
    QVERIFY(registerUsername);
    QVERIFY(registerPassword);
    QVERIFY(registerConfirm);
    QVERIFY(registerCaptchaEdit);
    QVERIFY(captcha);
    QVERIFY(refreshCaptcha);
    QVERIFY(agreement);
    QVERIFY(submit);
    QVERIFY(back);
    QVERIFY(registerError);
    QCOMPARE(registerPassword->echoMode(), QLineEdit::Password);
    QCOMPARE(registerConfirm->echoMode(), QLineEdit::Password);
    QCOMPARE(captcha->code(), registrationService.currentCaptchaCode());
    QCOMPARE(captcha->code().size(), RegistrationCaptcha::kCodeLength);
    QVERIFY(registerError->isHidden());
    QVERIFY(!agreement->isChecked());
    maybeSaveScreenshot(dialog, QStringLiteral("register.png"));

    typeInto(registerUsername, QStringLiteral("staged_name"));
    QTest::mouseClick(back, Qt::LeftButton);
    QCOMPARE(stack->currentWidget(), loginPage);
    QVERIFY(loginButton->isDefault());
    QVERIFY(notice->isHidden());
    QTest::mouseClick(registerEntry, Qt::LeftButton);
    QVERIFY(registerUsername->text().isEmpty());

    // Refresh button rotates the challenge shown by the painted captcha.
    bool captchaChanged = false;
    const QString beforeRefresh = registrationService.currentCaptchaCode();
    for (int attempt = 0; attempt < 5 && !captchaChanged; ++attempt) {
        QTest::mouseClick(refreshCaptcha, Qt::LeftButton);
        captchaChanged = registrationService.currentCaptchaCode() != beforeRefresh;
    }
    QVERIFY(captchaChanged);
    QCOMPARE(captcha->code(), registrationService.currentCaptchaCode());
    QVERIFY(registerCaptchaEdit->text().isEmpty());

    // A syntactically invalid username is rejected without consuming the captcha.
    typeInto(registerUsername, QStringLiteral("a"));
    typeInto(registerPassword, QStringLiteral("Reader123"));
    typeInto(registerConfirm, QStringLiteral("Reader123"));
    const QString codeForBadName = registrationService.currentCaptchaCode();
    typeInto(registerCaptchaEdit, codeForBadName);
    agreement->setChecked(true);
    QTest::mouseClick(submit, Qt::LeftButton);
    QVERIFY(registerError->isVisible());
    QVERIFY(registerError->text().contains(QStringLiteral("用户名")));
    QCOMPARE(registrationService.currentCaptchaCode(), codeForBadName);
    QCOMPARE(captcha->code(), codeForBadName);
    QCOMPARE(stack->currentWidget(), static_cast<QWidget *>(registerCard));
    maybeSaveScreenshot(dialog, QStringLiteral("register-validation.png"));

    // A taken username is rejected after the captcha was valid; both inputs are kept
    // except the single-use captcha, which is replaced and cleared.
    typeInto(registerUsername, QStringLiteral("taken_reader"));
    const QString codeForTaken = registrationService.currentCaptchaCode();
    typeInto(registerCaptchaEdit, codeForTaken.toLower());
    QTest::mouseClick(submit, Qt::LeftButton);
    QVERIFY(registerError->isVisible());
    QVERIFY(registerError->text().contains(QStringLiteral("已被使用")));
    QVERIFY(registerCaptchaEdit->text().isEmpty());
    QCOMPARE(captcha->code(), registrationService.currentCaptchaCode());
    QCOMPARE(captcha->code().size(), RegistrationCaptcha::kCodeLength);
    QCOMPARE(registerUsername->text(), QStringLiteral("taken_reader"));
    QCOMPARE(registerPassword->text(), QStringLiteral("Reader123"));
    QCOMPARE(stack->currentWidget(), static_cast<QWidget *>(registerCard));

    // A wrong captcha rotates and clears only the captcha input.
    typeInto(registerUsername, QStringLiteral("ui_reader"));
    const QString oldCaptcha = registrationService.currentCaptchaCode();
    const QString wrongCaptcha = oldCaptcha == QStringLiteral("AAAA") ? QStringLiteral("BBBB")
                                                                      : QStringLiteral("AAAA");
    typeInto(registerCaptchaEdit, wrongCaptcha);
    QTest::mouseClick(submit, Qt::LeftButton);
    QVERIFY(registerError->isVisible());
    QVERIFY(registerError->text().contains(QStringLiteral("验证码错误")));
    QVERIFY(registerCaptchaEdit->text().isEmpty());
    QCOMPARE(captcha->code(), registrationService.currentCaptchaCode());
    QVERIFY(registerUsername->text() == QStringLiteral("ui_reader"));

    // Password mismatch and missing agreement never create an account.
    typeInto(registerConfirm, QStringLiteral("Reader124"));
    typeInto(registerCaptchaEdit, registrationService.currentCaptchaCode());
    const QString codeBeforeMismatch = registrationService.currentCaptchaCode();
    QTest::mouseClick(submit, Qt::LeftButton);
    QVERIFY(registerError->text().contains(QStringLiteral("不一致")));
    QCOMPARE(registrationService.currentCaptchaCode(), codeBeforeMismatch);
    QVERIFY(!repository.findByUsername(QStringLiteral("ui_reader")));

    typeInto(registerConfirm, QStringLiteral("Reader123"));
    typeInto(registerCaptchaEdit, registrationService.currentCaptchaCode());
    agreement->setChecked(false);
    QTest::mouseClick(submit, Qt::LeftButton);
    QVERIFY(registerError->isVisible());
    QVERIFY(registerError->text().contains(QStringLiteral("同意")));
    QVERIFY(!repository.findByUsername(QStringLiteral("ui_reader")));
    QVERIFY(registrationService.currentCaptchaCode() != codeBeforeMismatch);
    QVERIFY(registerCaptchaEdit->text().isEmpty());

    // Successful registration returns to the login page with the username prefilled.
    agreement->setChecked(true);
    typeInto(registerCaptchaEdit, registrationService.currentCaptchaCode().toLower());
    QTest::mouseClick(submit, Qt::LeftButton);
    QCOMPARE(stack->currentWidget(), loginPage);
    QVERIFY(loginButton->isDefault());
    QCOMPARE(usernameEdit->text(), QStringLiteral("ui_reader"));
    QVERIFY(passwordEdit->text().isEmpty());
    QVERIFY(loginError->isHidden());
    QVERIFY(notice->isVisible());
    QVERIFY(notice->text().contains(QStringLiteral("注册成功")));
    QVERIFY(registerUsername->text().isEmpty());
    QVERIFY(registerPassword->text().isEmpty());
    QVERIFY(registerConfirm->text().isEmpty());
    QVERIFY(registerCaptchaEdit->text().isEmpty());
    QVERIFY(!agreement->isChecked());
    QVERIFY(registerError->isHidden());
    QCOMPARE(captcha->code(), registrationService.currentCaptchaCode());
    maybeSaveScreenshot(dialog, QStringLiteral("register-success.png"));

    const auto registered = repository.findByUsername(QStringLiteral("ui_reader"));
    QVERIFY(registered.has_value());
    QCOMPARE(registered->role, UserRole::Reader);
    QVERIFY(registered->isActive);
    QCOMPARE(registered->displayName, QStringLiteral("ui_reader"));
    QCOMPARE(registered->readerType, QStringLiteral("普通读者"));
    QVERIFY(registered->readerCardNo.isEmpty());
    QVERIFY(hasher.verifyPassword(QStringLiteral("Reader123"), registered->passwordHash));

    // The newly registered account can immediately log in through the same dialog.
    typeInto(passwordEdit, QStringLiteral("Reader123"));
    QTest::mouseClick(loginButton, Qt::LeftButton);
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
    QCOMPARE(dialog.session().username, QStringLiteral("ui_reader"));
    QVERIFY(dialog.session().role == UserRole::Reader);
}

void AccountsUiTest::readerProfilePageAndDialogs()
{
    const QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString databasePath = directory.filePath(QStringLiteral("accounts_ui.sqlite3"));
    const PasswordHasher hasher(1000);

    LibraryDatabase storage;
    QString error;
    QVERIFY2(storage.open(databasePath, &error), qPrintable(error));
    QVERIFY2(storage.createInitialAdmin(QStringLiteral("admin"),
                                        hasher.hashPassword(QStringLiteral("Admin123")), &error),
             qPrintable(error));
    const QSqlDatabase database = storage.database();

    SqliteAccountRepository accounts(database);
    AuthService auth(accounts, hasher);
    const LoginResult adminLogin =
        auth.login(QStringLiteral("admin"), QStringLiteral("Admin123"));
    QVERIFY2(adminLogin.ok, qPrintable(adminLogin.message));
    QVERIFY(adminLogin.session.isAdmin());

    CatalogService catalog(database);
    CirculationService circulation(database);
    ReaderAccountService readerAccounts(accounts, hasher, [&circulation](int readerId) {
        return circulation.hasOutstandingLoans(readerId);
    });

    ReaderProfileInput teacherProfile{QStringLiteral("T-2025-001"),
                                      QStringLiteral("信息工程学院"),
                                      QStringLiteral("13800000001"),
                                      QStringLiteral("教师")};
    QVERIFY2(readerAccounts.createReader(adminLogin.session, QStringLiteral("zhang_san"),
                                         QStringLiteral("张三"), QStringLiteral("Reader123"),
                                         teacherProfile)
                 .ok,
             "failed to create teacher reader");
    ReaderProfileInput gradProfile{QStringLiteral("T-2025-002"),
                                   QStringLiteral("外国语学院"),
                                   QStringLiteral("lisi@example.com"),
                                   QStringLiteral("研究生")};
    QVERIFY2(readerAccounts.createReader(adminLogin.session, QStringLiteral("li_si"),
                                         QStringLiteral("李四"), QStringLiteral("Reader123"),
                                         gradProfile)
                 .ok,
             "failed to create graduate reader");
    QVERIFY2(readerAccounts.createReader(adminLogin.session, QStringLiteral("wang_wu"),
                                         QStringLiteral("王五"), QStringLiteral("Reader123"))
                 .ok,
             "failed to create reader with default profile");

    // Also cover a self-registered reader row so the table shows the default profile.
    RegistrationService registration(accounts, hasher);
    RegistrationInput registrationInput{QStringLiteral("self_reader"),
                                         QStringLiteral("Reader123"),
                                         QStringLiteral("Reader123"),
                                         registration.currentCaptchaCode(), true};
    const RegistrationResult registrationResult = registration.registerReader(registrationInput);
    QVERIFY2(registrationResult.ok, qPrintable(registrationResult.message));

    MainWindow window(adminLogin.session, readerAccounts, catalog, circulation);
    window.resize(1380, 840);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTest::qWait(50);

    auto *page = dynamic_cast<ReaderManagementPage *>(
        window.findChild<QWidget *>(QStringLiteral("ReaderManagementPage")));
    auto *table = window.findChild<QTableView *>(QStringLiteral("ReaderTable"));
    auto *searchEdit = window.findChild<QLineEdit *>(QStringLiteral("ReaderSearchEdit"));
    auto *searchButton = window.findChild<QPushButton *>(QStringLiteral("ReaderSearchButton"));
    auto *refreshButton = window.findChild<QPushButton *>(QStringLiteral("ReaderRefreshButton"));
    auto *countLabel = window.findChild<QLabel *>(QStringLiteral("ReaderCountLabel"));
    auto *editButton = window.findChild<QPushButton *>(QStringLiteral("EditReaderButton"));
    QVERIFY(page);
    QVERIFY(table);
    QVERIFY(searchEdit);
    QVERIFY(searchButton);
    QVERIFY(refreshButton);
    QVERIFY(countLabel);
    QVERIFY(editButton);
    QAbstractItemModel *model = table->model();
    QVERIFY(model);
    QCOMPARE(model->columnCount(), 7);
    QCOMPARE(model->rowCount(), 4);
    QCOMPARE(countLabel->text(), QStringLiteral("共 4 位读者"));
    QCOMPARE(model->headerData(0, Qt::Horizontal).toString(), QStringLiteral("用户名"));
    QCOMPARE(model->headerData(1, Qt::Horizontal).toString(), QStringLiteral("姓名"));
    QCOMPARE(model->headerData(2, Qt::Horizontal).toString(), QStringLiteral("读者证号"));
    QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), QStringLiteral("院系/部门"));
    QCOMPARE(model->headerData(4, Qt::Horizontal).toString(), QStringLiteral("联系方式"));
    QCOMPARE(model->headerData(5, Qt::Horizontal).toString(), QStringLiteral("读者类型"));
    QCOMPARE(model->headerData(6, Qt::Horizontal).toString(), QStringLiteral("状态"));

    const int zhangRow = rowForUsername(*model, QStringLiteral("zhang_san"));
    QVERIFY(zhangRow >= 0);
    QCOMPARE(cell(*model, zhangRow, 1), QStringLiteral("张三"));
    QCOMPARE(cell(*model, zhangRow, 2), QStringLiteral("T-2025-001"));
    QCOMPARE(cell(*model, zhangRow, 3), QStringLiteral("信息工程学院"));
    QCOMPARE(cell(*model, zhangRow, 4), QStringLiteral("13800000001"));
    QCOMPARE(cell(*model, zhangRow, 5), QStringLiteral("教师"));
    QCOMPARE(cell(*model, zhangRow, 6), QStringLiteral("正常"));

    const int selfRow = rowForUsername(*model, QStringLiteral("self_reader"));
    QVERIFY(selfRow >= 0);
    QCOMPARE(cell(*model, selfRow, 1), QStringLiteral("self_reader"));
    QCOMPARE(cell(*model, selfRow, 2), QStringLiteral("未填写"));
    QCOMPARE(cell(*model, selfRow, 3), QStringLiteral("未填写"));
    QCOMPARE(cell(*model, selfRow, 4), QStringLiteral("未填写"));
    QCOMPARE(cell(*model, selfRow, 5), QStringLiteral("普通读者"));
    QCOMPARE(cell(*model, selfRow, 6), QStringLiteral("正常"));

    const int wangRow = rowForUsername(*model, QStringLiteral("wang_wu"));
    QVERIFY(wangRow >= 0);
    QCOMPARE(cell(*model, wangRow, 2), QStringLiteral("未填写"));
    QCOMPARE(cell(*model, wangRow, 3), QStringLiteral("未填写"));
    QCOMPARE(cell(*model, wangRow, 4), QStringLiteral("未填写"));
    QCOMPARE(cell(*model, wangRow, 5), QStringLiteral("普通读者"));

    // Search by card number (case-insensitive), name and a non-matching term.
    searchEdit->setText(QStringLiteral("t-2025-002"));
    QTest::mouseClick(searchButton, Qt::LeftButton);
    QCOMPARE(model->rowCount(), 1);
    QCOMPARE(cell(*model, 0, 0), QStringLiteral("li_si"));
    QCOMPARE(countLabel->text(), QStringLiteral("共 1 位读者"));
    searchEdit->setText(QStringLiteral("张三"));
    QTest::keyClick(searchEdit, Qt::Key_Return);
    QCOMPARE(model->rowCount(), 1);
    QCOMPARE(cell(*model, 0, 0), QStringLiteral("zhang_san"));
    searchEdit->setText(QStringLiteral("no-such-reader"));
    QTest::mouseClick(searchButton, Qt::LeftButton);
    QCOMPARE(model->rowCount(), 0);
    QCOMPARE(countLabel->text(), QStringLiteral("共 0 位读者"));
    searchEdit->clear();
    QTest::mouseClick(refreshButton, Qt::LeftButton);
    QCOMPARE(model->rowCount(), 4);
    QVERIFY(!editButton->isEnabled());

    table->selectRow(rowForUsername(*model, QStringLiteral("li_si")));
    QCoreApplication::processEvents();
    QVERIFY(editButton->isEnabled());
    QTest::qWait(50);
    maybeSaveScreenshot(window, QStringLiteral("admin-readers.png"));

    // End-to-end create: the page opens the real modal dialog; the timer fills it in.
    QString modalProblem;
    bool createDialogSeen = false;
    bool createDialogPrefillOk = false;
    QTimer::singleShot(0, &window, [&] {
        auto *dialog = dynamic_cast<ReaderEditorDialog *>(QApplication::activeModalWidget());
        if (!dialog) {
            modalProblem = QStringLiteral("create dialog was not shown as an application modal");
            return;
        }
        createDialogSeen = true;
        auto *usernameField =
            dialog->findChild<QLineEdit *>(QStringLiteral("ReaderUsernameEdit"));
        auto *displayNameField =
            dialog->findChild<QLineEdit *>(QStringLiteral("ReaderDisplayNameEdit"));
        auto *cardField = dialog->findChild<QLineEdit *>(QStringLiteral("ReaderCardNoEdit"));
        auto *departmentField =
            dialog->findChild<QLineEdit *>(QStringLiteral("ReaderDepartmentEdit"));
        auto *contactField = dialog->findChild<QLineEdit *>(QStringLiteral("ReaderContactEdit"));
        auto *typeField = dialog->findChild<QLineEdit *>(QStringLiteral("ReaderTypeEdit"));
        auto *passwordField =
            dialog->findChild<QLineEdit *>(QStringLiteral("ReaderPasswordEdit"));
        auto *confirmField =
            dialog->findChild<QLineEdit *>(QStringLiteral("ReaderConfirmPasswordEdit"));
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        if (!usernameField || !displayNameField || !cardField || !departmentField
            || !contactField || !typeField || !passwordField || !confirmField || !buttons
            || !buttons->button(QDialogButtonBox::Ok)) {
            modalProblem = QStringLiteral("create dialog is missing profile widgets");
            dialog->reject();
            return;
        }
        createDialogPrefillOk = typeField->text() == QStringLiteral("普通读者")
                                && usernameField->text().isEmpty() && passwordField->text().isEmpty()
                                && passwordField->echoMode() == QLineEdit::Password;
        usernameField->setText(QStringLiteral("zhao_liu"));
        displayNameField->setText(QStringLiteral("赵六"));
        cardField->setText(QStringLiteral("X-2025-009"));
        departmentField->setText(QStringLiteral("继续教育学院"));
        contactField->setText(QStringLiteral("13900000009"));
        typeField->setText(QStringLiteral("校外读者"));
        passwordField->setText(QStringLiteral("Reader456"));
        confirmField->setText(QStringLiteral("Reader456"));
        QTest::qWait(30);
        maybeSaveScreenshot(*dialog, QStringLiteral("admin-reader-editor.png"));
        QTest::mouseClick(buttons->button(QDialogButtonBox::Ok), Qt::LeftButton);
    });
    page->openCreateReader();
    QVERIFY2(modalProblem.isEmpty(), qPrintable(modalProblem));
    QVERIFY(createDialogSeen);
    QVERIFY(createDialogPrefillOk);

    const auto created = accounts.findByUsername(QStringLiteral("zhao_liu"));
    QVERIFY(created.has_value());
    QCOMPARE(created->displayName, QStringLiteral("赵六"));
    QCOMPARE(created->readerCardNo, QStringLiteral("X-2025-009"));
    QCOMPARE(created->department, QStringLiteral("继续教育学院"));
    QCOMPARE(created->contact, QStringLiteral("13900000009"));
    QCOMPARE(created->readerType, QStringLiteral("校外读者"));
    QVERIFY(hasher.verifyPassword(QStringLiteral("Reader456"), created->passwordHash));
    QVERIFY(created->isActive);
    QCOMPARE(model->rowCount(), 5);
    const int newRow = rowForUsername(*model, QStringLiteral("zhao_liu"));
    QVERIFY(newRow >= 0);
    QCOMPARE(cell(*model, newRow, 2), QStringLiteral("X-2025-009"));
    QCOMPARE(cell(*model, newRow, 3), QStringLiteral("继续教育学院"));
    QCOMPARE(cell(*model, newRow, 4), QStringLiteral("13900000009"));
    QCOMPARE(cell(*model, newRow, 5), QStringLiteral("校外读者"));
    QCOMPARE(countLabel->text(), QStringLiteral("共 5 位读者"));

    // End-to-end edit: prefilled fields include the stored profile; empty password keeps it.
    table->selectRow(newRow);
    QCoreApplication::processEvents();
    QVERIFY(editButton->isEnabled());
    QString editProblem;
    bool editDialogSeen = false;
    bool editDialogPrefillOk = false;
    QTimer::singleShot(0, &window, [&] {
        auto *dialog = dynamic_cast<ReaderEditorDialog *>(QApplication::activeModalWidget());
        if (!dialog) {
            editProblem = QStringLiteral("edit dialog was not shown as an application modal");
            return;
        }
        editDialogSeen = true;
        auto *usernameField =
            dialog->findChild<QLineEdit *>(QStringLiteral("ReaderUsernameEdit"));
        auto *displayNameField =
            dialog->findChild<QLineEdit *>(QStringLiteral("ReaderDisplayNameEdit"));
        auto *cardField = dialog->findChild<QLineEdit *>(QStringLiteral("ReaderCardNoEdit"));
        auto *departmentField =
            dialog->findChild<QLineEdit *>(QStringLiteral("ReaderDepartmentEdit"));
        auto *contactField = dialog->findChild<QLineEdit *>(QStringLiteral("ReaderContactEdit"));
        auto *typeField = dialog->findChild<QLineEdit *>(QStringLiteral("ReaderTypeEdit"));
        auto *passwordField =
            dialog->findChild<QLineEdit *>(QStringLiteral("ReaderPasswordEdit"));
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        if (!usernameField || !displayNameField || !cardField || !departmentField
            || !contactField || !typeField || !passwordField || !buttons
            || !buttons->button(QDialogButtonBox::Ok)) {
            editProblem = QStringLiteral("edit dialog is missing profile widgets");
            dialog->reject();
            return;
        }
        editDialogPrefillOk = usernameField->text() == QStringLiteral("zhao_liu")
                              && displayNameField->text() == QStringLiteral("赵六")
                              && cardField->text() == QStringLiteral("X-2025-009")
                              && departmentField->text() == QStringLiteral("继续教育学院")
                              && contactField->text() == QStringLiteral("13900000009")
                              && typeField->text() == QStringLiteral("校外读者")
                              && passwordField->text().isEmpty();
        departmentField->setText(QStringLiteral("数学学院"));
        contactField->setText(QStringLiteral("zhao.liu@example.com"));
        typeField->setText(QStringLiteral("访客"));
        QTest::mouseClick(buttons->button(QDialogButtonBox::Ok), Qt::LeftButton);
    });
    QTest::mouseClick(editButton, Qt::LeftButton);
    QVERIFY2(editProblem.isEmpty(), qPrintable(editProblem));
    QVERIFY(editDialogSeen);
    QVERIFY(editDialogPrefillOk);

    const auto edited = accounts.findByUsername(QStringLiteral("zhao_liu"));
    QVERIFY(edited.has_value());
    QCOMPARE(edited->id, created->id);
    QCOMPARE(edited->displayName, QStringLiteral("赵六"));
    QCOMPARE(edited->readerCardNo, QStringLiteral("X-2025-009"));
    QCOMPARE(edited->department, QStringLiteral("数学学院"));
    QCOMPARE(edited->contact, QStringLiteral("zhao.liu@example.com"));
    QCOMPARE(edited->readerType, QStringLiteral("访客"));
    QVERIFY2(hasher.verifyPassword(QStringLiteral("Reader456"), edited->passwordHash),
             "empty new-password field must preserve the existing password");
    const int editedRow = rowForUsername(*model, QStringLiteral("zhao_liu"));
    QVERIFY(editedRow >= 0);
    QCOMPARE(cell(*model, editedRow, 3), QStringLiteral("数学学院"));
    QCOMPARE(cell(*model, editedRow, 4), QStringLiteral("zhao.liu@example.com"));
    QCOMPARE(cell(*model, editedRow, 5), QStringLiteral("访客"));
    QCOMPARE(cell(*model, editedRow, 6), QStringLiteral("正常"));

    // Existing profile data in a fresh dialog is also protected from the modal path:
    // changing only the password must keep all profile fields untouched.
    table->selectRow(editedRow);
    QCoreApplication::processEvents();
    QTimer::singleShot(0, &window, [&] {
        auto *dialog = dynamic_cast<ReaderEditorDialog *>(QApplication::activeModalWidget());
        if (!dialog) {
            return;
        }
        auto *passwordField =
            dialog->findChild<QLineEdit *>(QStringLiteral("ReaderPasswordEdit"));
        auto *confirmField =
            dialog->findChild<QLineEdit *>(QStringLiteral("ReaderConfirmPasswordEdit"));
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        if (!passwordField || !confirmField || !buttons) {
            dialog->reject();
            return;
        }
        passwordField->setText(QStringLiteral("Reader789"));
        confirmField->setText(QStringLiteral("Reader789"));
        QTest::mouseClick(buttons->button(QDialogButtonBox::Ok), Qt::LeftButton);
    });
    QTest::mouseClick(editButton, Qt::LeftButton);
    const auto passwordChanged = accounts.findByUsername(QStringLiteral("zhao_liu"));
    QVERIFY(passwordChanged.has_value());
    QVERIFY(hasher.verifyPassword(QStringLiteral("Reader789"), passwordChanged->passwordHash));
    QCOMPARE(passwordChanged->department, QStringLiteral("数学学院"));
    QCOMPARE(passwordChanged->contact, QStringLiteral("zhao.liu@example.com"));
    QCOMPARE(passwordChanged->readerType, QStringLiteral("访客"));
    QCOMPARE(passwordChanged->readerCardNo, QStringLiteral("X-2025-009"));
    QVERIFY(hasher.verifyPassword(QStringLiteral("Reader789"), passwordChanged->passwordHash));

    window.close();
}

void AccountsUiTest::legacyDatabaseMigrationAndSqliteRegistration()
{
    const QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString databasePath = directory.filePath(QStringLiteral("legacy_accounts.sqlite3"));
    const PasswordHasher hasher(1000);

    // Build a pre-profile database exactly like the old schema: six users columns only.
    {
        const QString fixtureConnection = QStringLiteral("legacy_accounts_fixture");
        {
            QSqlDatabase legacy =
                QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), fixtureConnection);
            legacy.setDatabaseName(databasePath);
            QVERIFY2(legacy.open(), qPrintable(legacy.lastError().text()));
            QSqlQuery schema(legacy);
            QVERIFY2(schema.exec(QStringLiteral(
                         "CREATE TABLE users ("
                         "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                         "username TEXT NOT NULL UNIQUE,"
                         "display_name TEXT NOT NULL,"
                         "password_hash TEXT NOT NULL,"
                         "role TEXT NOT NULL CHECK (role IN ('admin', 'reader')),"
                         "is_active INTEGER NOT NULL DEFAULT 1 "
                         "CHECK (is_active IN (0, 1))"
                         ")")),
                     qPrintable(schema.lastError().text()));
            QSqlQuery insert(legacy);
            QVERIFY(insert.prepare(QStringLiteral(
                "INSERT INTO users (username, display_name, password_hash, role, is_active) "
                "VALUES (?, ?, ?, ?, 1)")));
            insert.addBindValue(QStringLiteral("admin"));
            insert.addBindValue(QStringLiteral("旧库管理员"));
            insert.addBindValue(hasher.hashPassword(QStringLiteral("Admin123")));
            insert.addBindValue(QStringLiteral("admin"));
            QVERIFY2(insert.exec(), qPrintable(insert.lastError().text()));
            insert.addBindValue(QStringLiteral("legacy_reader"));
            insert.addBindValue(QStringLiteral("旧库读者"));
            insert.addBindValue(hasher.hashPassword(QStringLiteral("Reader123")));
            insert.addBindValue(QStringLiteral("reader"));
            QVERIFY2(insert.exec(), qPrintable(insert.lastError().text()));
            legacy.close();
        }
        QSqlDatabase::removeDatabase(fixtureConnection);
    }

    {
        LibraryDatabase storage;
        QString error;
        QVERIFY2(storage.open(databasePath, &error), qPrintable(error));
        const QSqlDatabase database = storage.database();

        QStringList columns;
        QSqlQuery info(database);
        QVERIFY(info.exec(QStringLiteral("PRAGMA table_info(users)")));
        while (info.next()) {
            columns.append(info.value(1).toString());
        }
        QVERIFY(columns.contains(QStringLiteral("reader_card_no")));
        QVERIFY(columns.contains(QStringLiteral("department")));
        QVERIFY(columns.contains(QStringLiteral("contact")));
        QVERIFY(columns.contains(QStringLiteral("reader_type")));
        QVERIFY(columns.contains(QStringLiteral("password_hash")));

        bool uniqueIndexFound = false;
        QString indexSql;
        QSqlQuery indexList(database);
        QVERIFY(indexList.exec(QStringLiteral("PRAGMA index_list(users)")));
        while (indexList.next()) {
            if (indexList.value(1).toString() == QStringLiteral("idx_users_reader_card_no")) {
                uniqueIndexFound = true;
                QCOMPARE(indexList.value(2).toInt(), 1);
            }
        }
        QVERIFY(uniqueIndexFound);
        QSqlQuery indexMaster(database);
        QVERIFY(indexMaster.exec(QStringLiteral(
            "SELECT sql FROM sqlite_master WHERE type = 'index' "
            "AND name = 'idx_users_reader_card_no'")));
        QVERIFY(indexMaster.next());
        indexSql = indexMaster.value(0).toString();
        QVERIFY(indexSql.contains(QStringLiteral("WHERE reader_card_no <> ''"), Qt::CaseInsensitive));

        SqliteAccountRepository repository(database);
        AuthService auth(repository, hasher);
        const LoginResult adminLogin =
            auth.login(QStringLiteral("admin"), QStringLiteral("Admin123"));
        QVERIFY2(adminLogin.ok, qPrintable(adminLogin.message));
        const LoginResult oldReaderLogin =
            auth.login(QStringLiteral("legacy_reader"), QStringLiteral("Reader123"));
        QVERIFY2(oldReaderLogin.ok, qPrintable(oldReaderLogin.message));
        QVERIFY(oldReaderLogin.session.role == UserRole::Reader);

        const auto oldReader = repository.findByUsername(QStringLiteral("legacy_reader"));
        QVERIFY(oldReader.has_value());
        QCOMPARE(oldReader->role, UserRole::Reader);
        QVERIFY(oldReader->isActive);
        QCOMPARE(oldReader->readerType, QStringLiteral("普通读者"));
        QVERIFY(oldReader->readerCardNo.isEmpty());
        QVERIFY(oldReader->department.isEmpty());
        QVERIFY(oldReader->contact.isEmpty());

        // A brand-new reader can self-register through the migrated table.
        RegistrationService registration(repository, hasher);
        RegistrationInput registrationInput{QStringLiteral("registered_in_legacy"),
                                             QStringLiteral("Reader456"),
                                             QStringLiteral("Reader456"),
                                             registration.currentCaptchaCode(), true};
        const RegistrationResult registrationResult =
            registration.registerReader(registrationInput);
        QVERIFY2(registrationResult.ok, qPrintable(registrationResult.message));
        const auto registered =
            repository.findByUsername(QStringLiteral("registered_in_legacy"));
        QVERIFY(registered.has_value());
        QCOMPARE(registered->role, UserRole::Reader);
        QVERIFY(registered->isActive);
        QCOMPARE(registered->readerType, QStringLiteral("普通读者"));
        QVERIFY(registered->readerCardNo.isEmpty());
        QVERIFY(auth.login(QStringLiteral("registered_in_legacy"),
                           QStringLiteral("Reader456")).ok);

        ReaderAccountService readerAccounts(repository, hasher, [](int) { return false; });
        ReaderUpdateInput update;
        update.id = oldReader->id;
        update.username = QStringLiteral("legacy_reader");
        update.displayName = QStringLiteral("旧库读者（已补资料）");
        update.readerCardNo = QStringLiteral("LEGACY-001");
        update.department = QStringLiteral("历史学院");
        update.contact = QStringLiteral("legacy@example.com");
        update.readerType = QStringLiteral("教师");
        // A reader session must not be allowed to edit profiles.
        const AccountOperationResult selfEdit =
            readerAccounts.updateReader(oldReaderLogin.session, update);
        QVERIFY(!selfEdit.ok);
        QCOMPARE(selfEdit.error, AccountError::Unauthorized);
        const AccountOperationResult adminEdit =
            readerAccounts.updateReader(adminLogin.session, update);
        QVERIFY2(adminEdit.ok, qPrintable(adminEdit.message));
        const auto migrated = repository.findByUsername(QStringLiteral("legacy_reader"));
        QVERIFY(migrated.has_value());
        QCOMPARE(migrated->displayName, QStringLiteral("旧库读者（已补资料）"));
        QCOMPARE(migrated->readerCardNo, QStringLiteral("LEGACY-001"));
        QCOMPARE(migrated->department, QStringLiteral("历史学院"));
        QCOMPARE(migrated->contact, QStringLiteral("legacy@example.com"));
        QCOMPARE(migrated->readerType, QStringLiteral("教师"));
        // The password hash written before the migration is still accepted.
        QVERIFY(auth.login(QStringLiteral("legacy_reader"), QStringLiteral("Reader123")).ok);
    }

    // Reopening must be idempotent and keep all migrated and newly registered data.
    {
        LibraryDatabase reopened;
        QString error;
        QVERIFY2(reopened.open(databasePath, &error), qPrintable(error));
        const QSqlDatabase database = reopened.database();
        SqliteAccountRepository repository(database);
        const auto releaded = repository.findByUsername(QStringLiteral("legacy_reader"));
        QVERIFY(releaded.has_value());
        QCOMPARE(releaded->readerCardNo, QStringLiteral("LEGACY-001"));
        QCOMPARE(releaded->department, QStringLiteral("历史学院"));
        QCOMPARE(releaded->readerType, QStringLiteral("教师"));
        QVERIFY(repository.findByUsername(QStringLiteral("registered_in_legacy")).has_value());
        QCOMPARE(repository.listActiveReaders().size(), 2);
        QSqlQuery count(database);
        QVERIFY(count.exec(QStringLiteral("SELECT COUNT(*) FROM users")));
        QVERIFY(count.next());
        QCOMPARE(count.value(0).toInt(), 3);

        // A second reader can never take the migrated card number.
        ReaderAccountService readerAccounts(repository, hasher, [](int) { return false; });
        const PasswordHasher verifyHasher(1000);
        const LoginResult admin =
            AuthService(repository, verifyHasher)
                .login(QStringLiteral("admin"), QStringLiteral("Admin123"));
        QVERIFY(admin.ok);
        ReaderProfileInput duplicateProfile;
        duplicateProfile.readerCardNo = QStringLiteral("LEGACY-001");
        const AccountOperationResult conflict =
            readerAccounts.createReader(admin.session, QStringLiteral("card_thief"),
                                        QStringLiteral("重复证号"), QStringLiteral("Reader123"),
                                        duplicateProfile);
        QVERIFY(!conflict.ok);
        QCOMPARE(conflict.error, AccountError::ReaderCardTaken);
    }
}

void AccountsUiTest::previousReleaseGainsReaderCardIndexAfterBackup()
{
    const QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString databasePath = directory.filePath(QStringLiteral("previous_release.sqlite3"));
    const PasswordHasher hasher(1000);

    // 模拟上一版 main：资料字段已在用，但还没有读者证号的部分唯一索引。
    {
        LibraryDatabase previousRelease;
        QString error;
        QVERIFY2(previousRelease.open(databasePath, &error), qPrintable(error));
        const QSqlDatabase database = previousRelease.database();
        QSqlQuery insert(database);
        QVERIFY(insert.prepare(QStringLiteral(
            "INSERT INTO users (username, display_name, password_hash, role, is_active, "
            "reader_card_no, department, contact, reader_type) "
            "VALUES (?, ?, ?, 'reader', 1, ?, ?, ?, ?)")));
        insert.addBindValue(QStringLiteral("existing_reader"));
        insert.addBindValue(QStringLiteral("已有读者"));
        insert.addBindValue(hasher.hashPassword(QStringLiteral("Reader123")));
        insert.addBindValue(QStringLiteral("KEEP-001"));
        insert.addBindValue(QStringLiteral("信息工程学院"));
        insert.addBindValue(QStringLiteral("existing@example.com"));
        insert.addBindValue(QStringLiteral("教师"));
        QVERIFY2(insert.exec(), qPrintable(insert.lastError().text()));
        QSqlQuery drop(database);
        QVERIFY2(drop.exec(QStringLiteral("DROP INDEX idx_users_reader_card_no")),
                 qPrintable(drop.lastError().text()));
    }

    {
        LibraryDatabase upgraded;
        QString error;
        QVERIFY2(upgraded.open(databasePath, &error), qPrintable(error));
        const QString backupPath = upgraded.lastBackupPath();
        QCOMPARE(backupPath, databasePath + QStringLiteral(".pre-upgrade.bak"));
        QVERIFY(QFileInfo(backupPath).isFile());

        // 备份应保留升级前的数据与旧结构，不能把升级后的状态误当作回滚点。
        {
            const QString probeName = QStringLiteral("previous_release_backup_probe");
            {
                QSqlDatabase backup =
                    QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), probeName);
                backup.setDatabaseName(backupPath);
                backup.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
                QVERIFY2(backup.open(), qPrintable(backup.lastError().text()));
                QSqlQuery oldIndex(backup);
                QVERIFY(oldIndex.exec(QStringLiteral(
                    "SELECT 1 FROM sqlite_master WHERE type = 'index' "
                    "AND name = 'idx_users_reader_card_no'")));
                QVERIFY(!oldIndex.next());
                QSqlQuery oldReader(backup);
                QVERIFY(oldReader.exec(QStringLiteral(
                    "SELECT reader_card_no, reader_type FROM users "
                    "WHERE username = 'existing_reader'")));
                QVERIFY(oldReader.next());
                QCOMPARE(oldReader.value(0).toString(), QStringLiteral("KEEP-001"));
                QCOMPARE(oldReader.value(1).toString(), QStringLiteral("教师"));
                backup.close();
            }
            QSqlDatabase::removeDatabase(probeName);
        }

        const QSqlDatabase database = upgraded.database();
        QSqlQuery indexList(database);
        QVERIFY(indexList.exec(QStringLiteral("PRAGMA index_list(users)")));
        bool uniqueIndexFound = false;
        while (indexList.next()) {
            if (indexList.value(1).toString()
                == QStringLiteral("idx_users_reader_card_no")) {
                QCOMPARE(indexList.value(2).toInt(), 1);
                uniqueIndexFound = true;
            }
        }
        QVERIFY(uniqueIndexFound);

        SqliteAccountRepository repository(database);
        const auto preserved = repository.findByUsername(QStringLiteral("existing_reader"));
        QVERIFY(preserved.has_value());
        QCOMPARE(preserved->readerCardNo, QStringLiteral("KEEP-001"));
        QCOMPARE(preserved->department, QStringLiteral("信息工程学院"));
        QCOMPARE(preserved->contact, QStringLiteral("existing@example.com"));
        QCOMPARE(preserved->readerType, QStringLiteral("教师"));

        // 唯一索引也必须保护已有数据，不能只在服务层查重。
        QSqlQuery duplicate(database);
        QVERIFY(duplicate.prepare(QStringLiteral(
            "INSERT INTO users (username, display_name, password_hash, role, is_active, "
            "reader_card_no) VALUES ('duplicate_card', '重复证号', ?, 'reader', 1, 'KEEP-001')")));
        duplicate.addBindValue(hasher.hashPassword(QStringLiteral("Reader456")));
        QVERIFY(!duplicate.exec());
        QVERIFY(duplicate.lastError().text().contains(QStringLiteral("UNIQUE constraint failed")));
    }

    // 再次打开不应产生新备份或丢失已有资料。
    {
        LibraryDatabase reopened;
        QString error;
        QVERIFY2(reopened.open(databasePath, &error), qPrintable(error));
        QVERIFY(reopened.lastBackupPath().isEmpty());
        SqliteAccountRepository repository(reopened.database());
        const auto reader = repository.findByUsername(QStringLiteral("existing_reader"));
        QVERIFY(reader.has_value());
        QCOMPARE(reader->readerCardNo, QStringLiteral("KEEP-001"));
        QCOMPARE(reader->readerType, QStringLiteral("教师"));
        QVERIFY(!repository.findByUsername(QStringLiteral("duplicate_card")).has_value());
    }
}

QTEST_MAIN(AccountsUiTest)

#include "tst_accounts_ui.moc"
