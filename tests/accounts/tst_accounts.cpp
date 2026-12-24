#include "accounts/account_repository.h"
#include "accounts/auth_service.h"
#include "accounts/in_memory_account_repository.h"
#include "accounts/password_hasher.h"
#include "accounts/reader_account_service.h"
#include "accounts/registration_service.h"
#include "accounts/sqlite_account_repository.h"

#include <QtTest>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace {
AccountRecord makeAccount(int id,
                          const QString &username,
                          const QString &displayName,
                          UserRole role,
                          bool isActive,
                          const PasswordHasher &passwordHasher,
                          const QString &password)
{
    return {id,
            username,
            displayName,
            passwordHasher.hashPassword(password),
            role,
            isActive};
}
} // namespace

class AccountsTest : public QObject
{
    Q_OBJECT

private slots:
    void passwordHashRoundTrip();
    void loginFlow();
    void readerManagementPermissionsAndRules();
    void registrationFlowAndCaptcha();
    void sqliteRepositoryIntegration();
};

void AccountsTest::passwordHashRoundTrip()
{
    const PasswordHasher hasher(2000);
    const QString encoded = hasher.hashPassword(QStringLiteral("Reader123"));

    QVERIFY(encoded.startsWith(QStringLiteral("pbkdf2_sha256$2000$")));
    QVERIFY(hasher.verifyPassword(QStringLiteral("Reader123"), encoded));
    QVERIFY(!hasher.verifyPassword(QStringLiteral("reader123"), encoded));
    QVERIFY(!hasher.verifyPassword(QStringLiteral("Reader123"),
                                   QStringLiteral("not-a-password-hash")));
}

void AccountsTest::loginFlow()
{
    const PasswordHasher hasher(2000);
    InMemoryAccountRepository repository({
        makeAccount(1, QStringLiteral("admin"), QStringLiteral("管理员"),
                    UserRole::Admin, true, hasher, QStringLiteral("Admin123")),
        makeAccount(2, QStringLiteral("disabled"), QStringLiteral("停用账号"),
                    UserRole::Reader, false, hasher, QStringLiteral("Reader123")),
    });
    const AuthService authService(repository, hasher);

    const LoginResult success =
        authService.login(QStringLiteral("admin"), QStringLiteral("Admin123"));
    QVERIFY(success.ok);
    QCOMPARE(success.session.userId, 1);
    QVERIFY(success.session.role == UserRole::Admin);
    QVERIFY(success.session.isValid());

    const LoginResult wrongPassword =
        authService.login(QStringLiteral("admin"), QStringLiteral("wrong"));
    QVERIFY(!wrongPassword.ok);
    QVERIFY(wrongPassword.error == AccountError::InvalidCredentials);

    const LoginResult missingFields = authService.login({}, {});
    QVERIFY(!missingFields.ok);
    QVERIFY(missingFields.error == AccountError::InvalidInput);

    const LoginResult disabled =
        authService.login(QStringLiteral("disabled"), QStringLiteral("Reader123"));
    QVERIFY(!disabled.ok);
    QVERIFY(disabled.error == AccountError::AccountDisabled);
}

void AccountsTest::readerManagementPermissionsAndRules()
{
    const PasswordHasher hasher(2000);
    InMemoryAccountRepository repository({
        makeAccount(1, QStringLiteral("admin"), QStringLiteral("管理员"),
                    UserRole::Admin, true, hasher, QStringLiteral("Admin123")),
        makeAccount(2, QStringLiteral("reader"), QStringLiteral("读者一"),
                    UserRole::Reader, true, hasher, QStringLiteral("Reader123")),
    });

    bool hasActiveLoan = false;
    ReaderAccountService service(repository, hasher, [&hasActiveLoan](int readerId) {
        return hasActiveLoan && readerId == 2;
    });

    UserSession adminSession;
    adminSession.userId = 1;
    adminSession.username = QStringLiteral("admin");
    adminSession.displayName = QStringLiteral("管理员");
    adminSession.role = UserRole::Admin;

    const ReaderListResult initial = service.listReaders(adminSession);
    QVERIFY(initial.ok);
    QCOMPARE(initial.readers.size(), 1);

    const AccountOperationResult created =
        service.createReader(adminSession, QStringLiteral("reader_two"),
                             QStringLiteral("读者二"), QStringLiteral("Reader456"));
    QVERIFY(created.ok);

    const auto createdRecord =
        repository.findByUsername(QStringLiteral("reader_two"));
    QVERIFY(createdRecord.has_value());
    QCOMPARE(createdRecord->role, UserRole::Reader);
    QVERIFY(createdRecord->isActive);
    QVERIFY(createdRecord->readerCardNo.isEmpty());
    QVERIFY(createdRecord->department.isEmpty());
    QVERIFY(createdRecord->contact.isEmpty());
    QCOMPARE(createdRecord->readerType, QStringLiteral("普通读者"));

    ReaderProfileInput profile;
    profile.readerCardNo = QStringLiteral("  R-2024-001  ");
    profile.department = QStringLiteral("  信息工程学院  ");
    profile.contact = QStringLiteral("  reader3@example.com  ");
    profile.readerType = QStringLiteral("  教师  ");
    const AccountOperationResult profileCreated =
        service.createReader(adminSession, QStringLiteral("reader_three"),
                             QStringLiteral("读者三"), QStringLiteral("Reader789"), profile);
    QVERIFY2(profileCreated.ok, qPrintable(profileCreated.message));
    const auto readerThree =
        repository.findByUsername(QStringLiteral("reader_three"));
    QVERIFY(readerThree.has_value());
    QCOMPARE(readerThree->readerCardNo, QStringLiteral("R-2024-001"));
    QCOMPARE(readerThree->department, QStringLiteral("信息工程学院"));
    QCOMPARE(readerThree->contact, QStringLiteral("reader3@example.com"));
    QCOMPARE(readerThree->readerType, QStringLiteral("教师"));

    profile.readerCardNo = QStringLiteral("R-2024-001");
    const AccountOperationResult cardTaken =
        service.createReader(adminSession, QStringLiteral("reader_four"),
                             QStringLiteral("读者四"), QStringLiteral("Reader000"), profile);
    QVERIFY(!cardTaken.ok);
    QVERIFY(cardTaken.error == AccountError::ReaderCardTaken);
    QVERIFY(!repository.findByUsername(QStringLiteral("reader_four")));

    ReaderProfileInput blankCard;
    blankCard.readerCardNo = QStringLiteral("   ");
    QVERIFY2(service.createReader(adminSession, QStringLiteral("reader_five"),
                                  QStringLiteral("读者五"), QStringLiteral("Reader000"),
                                  blankCard).ok,
             "multiple readers without a card number must be allowed");
    QVERIFY(repository.findByUsername(QStringLiteral("reader_five"))->readerCardNo.isEmpty());
    QCOMPARE(repository.findByUsername(QStringLiteral("reader_five"))->readerType,
             QStringLiteral("普通读者"));

    const ReaderListResult cardSearch =
        service.listReaders(adminSession, QStringLiteral("r-2024-001"));
    QVERIFY(cardSearch.ok);
    QCOMPARE(cardSearch.readers.size(), 1);
    QCOMPARE(cardSearch.readers.first().username, QStringLiteral("reader_three"));
    const ReaderListResult nameSearch =
        service.listReaders(adminSession, QStringLiteral("读者三"));
    QCOMPARE(nameSearch.readers.size(), 1);
    QCOMPARE(nameSearch.readers.first().username, QStringLiteral("reader_three"));
    const ReaderListResult profileFieldNotSearchable =
        service.listReaders(adminSession, QStringLiteral("reader3@example.com"));
    QVERIFY(profileFieldNotSearchable.ok);
    QVERIFY(profileFieldNotSearchable.readers.isEmpty());

    const AccountOperationResult duplicate =
        service.createReader(adminSession, QStringLiteral("reader_two"),
                             QStringLiteral("重复读者"), QStringLiteral("Reader456"));
    QVERIFY(!duplicate.ok);
    QVERIFY(duplicate.error == AccountError::UsernameTaken);

    ReaderUpdateInput update;
    update.id = createdRecord->id;
    update.username = QStringLiteral("reader_two");
    update.displayName = QStringLiteral("读者二号");
    QVERIFY(service.updateReader(adminSession, update).ok);
    QCOMPARE(repository.findById(createdRecord->id)->displayName,
             QStringLiteral("读者二号"));
    QCOMPARE(repository.findById(createdRecord->id)->readerType, QStringLiteral("普通读者"));
    QVERIFY(repository.findById(createdRecord->id)->readerCardNo.isEmpty());

    update.readerCardNo = QStringLiteral("R-2024-001");
    const AccountOperationResult updateCardTaken =
        service.updateReader(adminSession, update);
    QVERIFY(!updateCardTaken.ok);
    QVERIFY(updateCardTaken.error == AccountError::ReaderCardTaken);
    QVERIFY(repository.findById(createdRecord->id)->readerCardNo.isEmpty());

    update.readerCardNo = QStringLiteral("R-2024-002");
    update.department = QStringLiteral("计算机学院");
    update.contact = QStringLiteral("020-12345678");
    update.readerType = QStringLiteral("研究生");
    QVERIFY2(service.updateReader(adminSession, update).ok, "own card update failed");
    auto updatedRecord = repository.findById(createdRecord->id);
    QCOMPARE(updatedRecord->readerCardNo, QStringLiteral("R-2024-002"));
    QCOMPARE(updatedRecord->department, QStringLiteral("计算机学院"));
    QCOMPARE(updatedRecord->contact, QStringLiteral("020-12345678"));
    QCOMPARE(updatedRecord->readerType, QStringLiteral("研究生"));

    // Saving the same card number for its own owner must not be treated as a conflict.
    update.displayName = QStringLiteral("读者二号改名");
    QVERIFY2(service.updateReader(adminSession, update).ok, "same owner card should be allowed");
    QCOMPARE(repository.findById(createdRecord->id)->displayName, QStringLiteral("读者二号改名"));

    QCOMPARE(repository.listActiveReaders().size(), 4);
    for (const AccountRecord &active : repository.listActiveReaders()) {
        QVERIFY(active.role == UserRole::Reader);
        QVERIFY(active.isActive);
    }

    hasActiveLoan = true;
    const AccountOperationResult blocked =
        service.setReaderActive(adminSession, 2, false);
    QVERIFY(!blocked.ok);
    QVERIFY(blocked.error == AccountError::ActiveLoans);

    hasActiveLoan = false;
    QVERIFY(service.setReaderActive(adminSession, 2, false).ok);
    QVERIFY(!repository.findById(2)->isActive);
    QCOMPARE(repository.listActiveReaders().size(), 3);
    for (const AccountRecord &active : repository.listActiveReaders()) {
        QVERIFY(active.id != 2);
    }
    QVERIFY(service.setReaderActive(adminSession, 2, true).ok);
    QVERIFY(repository.findById(2)->isActive);
    QCOMPARE(repository.listActiveReaders().size(), 4);

    UserSession readerSession = adminSession;
    readerSession.userId = 2;
    readerSession.role = UserRole::Reader;
    const ReaderListResult unauthorized = service.listReaders(readerSession);
    QVERIFY(!unauthorized.ok);
    QVERIFY(unauthorized.error == AccountError::Unauthorized);
    const auto allActive = repository.listActiveReaders();
    for (const AccountRecord &record : allActive) {
        QVERIFY(record.role == UserRole::Reader);
    }
}

void AccountsTest::registrationFlowAndCaptcha()
{
    const PasswordHasher hasher(2000);
    InMemoryAccountRepository repository({
        makeAccount(1, QStringLiteral("admin"), QStringLiteral("管理员"),
                    UserRole::Admin, true, hasher, QStringLiteral("Admin123")),
    });
    QDateTime now(QDate(2026, 12, 24), QTime(12, 0, 0), QTimeZone::UTC);
    RegistrationService service(repository, hasher, [&now] { return now; });

    const QString initialCode = service.currentCaptchaCode();
    QCOMPARE(initialCode.size(), RegistrationCaptcha::kCodeLength);
    auto validInput = [&service] {
        RegistrationInput input;
        input.username = QStringLiteral("new_reader");
        input.password = QStringLiteral("Reader123");
        input.confirmPassword = QStringLiteral("Reader123");
        input.captcha = service.currentCaptchaCode();
        input.agreedToTerms = true;
        return input;
    };

    // Input validation problems must not burn the captcha.
    RegistrationInput input = validInput();
    input.username = QStringLiteral("ab");
    RegistrationResult result = service.registerReader(input);
    QVERIFY(!result.ok);
    QCOMPARE(result.error, AccountError::InvalidInput);
    QCOMPARE(result.field, RegistrationField::Username);
    QCOMPARE(service.currentCaptchaCode(), initialCode);

    input = validInput();
    input.username = QStringLiteral("bad name");
    result = service.registerReader(input);
    QCOMPARE(result.field, RegistrationField::Username);
    QCOMPARE(service.currentCaptchaCode(), initialCode);

    input = validInput();
    input.username = QString(33, QLatin1Char('a'));
    result = service.registerReader(input);
    QCOMPARE(result.field, RegistrationField::Username);

    input = validInput();
    input.password = QStringLiteral("12345");
    input.confirmPassword = QStringLiteral("12345");
    result = service.registerReader(input);
    QCOMPARE(result.field, RegistrationField::Password);
    QCOMPARE(service.currentCaptchaCode(), initialCode);

    input = validInput();
    input.password = QString(73, QLatin1Char('a'));
    input.confirmPassword = input.password;
    result = service.registerReader(input);
    QCOMPARE(result.field, RegistrationField::Password);

    input = validInput();
    input.confirmPassword = QStringLiteral("Reader124");
    result = service.registerReader(input);
    QCOMPARE(result.field, RegistrationField::ConfirmPassword);
    QCOMPARE(service.currentCaptchaCode(), initialCode);

    input = validInput();
    input.captcha.clear();
    result = service.registerReader(input);
    QVERIFY(!result.ok);
    QCOMPARE(result.field, RegistrationField::Captcha);
    QCOMPARE(result.message, QStringLiteral("请输入验证码"));
    QCOMPARE(service.currentCaptchaCode(), initialCode);

    // A wrong captcha is consumed and replaced immediately.
    const QString oldCode = service.currentCaptchaCode();
    input = validInput();
    input.captcha = oldCode == QStringLiteral("AAAA") ? QStringLiteral("BBBB")
                                                       : QStringLiteral("AAAA");
    result = service.registerReader(input);
    QVERIFY(!result.ok);
    QCOMPARE(result.field, RegistrationField::Captcha);
    QVERIFY(result.message.contains(QStringLiteral("验证码错误")));
    QVERIFY(!service.currentCaptchaCode().isEmpty());
    input = validInput();
    input.captcha = oldCode;
    result = service.registerReader(input);
    QCOMPARE(result.field, RegistrationField::Captcha);
    QVERIFY(!repository.findByUsername(QStringLiteral("new_reader")));

    // Uppercase/lowercase and surrounding username whitespace are normalized.
    input = validInput();
    input.username = QStringLiteral("  new_reader  ");
    input.captcha = service.currentCaptchaCode().toLower();
    result = service.registerReader(input);
    QVERIFY2(result.ok, qPrintable(result.message));
    const auto registered = repository.findByUsername(QStringLiteral("new_reader"));
    QVERIFY(registered.has_value());
    QCOMPARE(registered->role, UserRole::Reader);
    QVERIFY(registered->isActive);
    QCOMPARE(registered->displayName, QStringLiteral("new_reader"));
    QCOMPARE(registered->readerType, QStringLiteral("普通读者"));
    QVERIFY(registered->readerCardNo.isEmpty());
    QVERIFY(hasher.verifyPassword(QStringLiteral("Reader123"), registered->passwordHash));
    QVERIFY(!service.currentCaptchaCode().isEmpty());

    // The successful attempt's code is single-use.
    const QString consumedCode = input.captcha;
    input = validInput();
    input.username = QStringLiteral("second_reader");
    input.captcha = consumedCode;
    result = service.registerReader(input);
    QVERIFY(!result.ok);
    QCOMPARE(result.field, RegistrationField::Captcha);

    // Duplicate usernames are rejected only after the captcha was valid; the code rotates again.
    input = validInput();
    input.username = QStringLiteral("new_reader");
    result = service.registerReader(input);
    QVERIFY(!result.ok);
    QCOMPARE(result.error, AccountError::UsernameTaken);
    QCOMPARE(result.field, RegistrationField::Username);
    QVERIFY(result.message.contains(QStringLiteral("已被使用")));

    // Missing agreement consumes the captcha but creates nothing.
    input = validInput();
    input.username = QStringLiteral("agree_reader");
    input.agreedToTerms = false;
    result = service.registerReader(input);
    QVERIFY(!result.ok);
    QCOMPARE(result.field, RegistrationField::Agreement);
    QVERIFY(!repository.findByUsername(QStringLiteral("agree_reader")));

    // Five-minute boundary: still valid at +300s, expired at +301s.
    now = now.addSecs(300);
    input = validInput();
    input.username = QStringLiteral("boundary_reader");
    result = service.registerReader(input);
    QVERIFY2(result.ok, qPrintable(result.message));
    QVERIFY(repository.findByUsername(QStringLiteral("boundary_reader")));

    now = now.addSecs(301);
    input = validInput();
    input.username = QStringLiteral("late_reader");
    result = service.registerReader(input);
    QVERIFY(!result.ok);
    QCOMPARE(result.field, RegistrationField::Captcha);
    QVERIFY(result.message.contains(QStringLiteral("已过期")));
    QVERIFY(result.message.contains(QStringLiteral("刷新")));
    QVERIFY(!repository.findByUsername(QStringLiteral("late_reader")));

    input = validInput();
    input.username = QStringLiteral("late_reader");
    result = service.registerReader(input);
    QVERIFY2(result.ok, qPrintable(result.message));
    QCOMPARE(repository.findByUsername(QStringLiteral("late_reader"))->role, UserRole::Reader);
    QVERIFY(AuthService(repository, hasher)
                .login(QStringLiteral("late_reader"), QStringLiteral("Reader123"))
                .ok);
}

void AccountsTest::sqliteRepositoryIntegration()
{
    const QString connectionName =
        QStringLiteral("accounts_test_%1")
            .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));

    {
        QSqlDatabase database =
            QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        database.setDatabaseName(QStringLiteral(":memory:"));
        QVERIFY2(database.open(), qPrintable(database.lastError().text()));

        QSqlQuery schema(database);
        QVERIFY2(
            schema.exec(QStringLiteral(
                "CREATE TABLE users ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "username TEXT NOT NULL UNIQUE,"
                "display_name TEXT NOT NULL,"
                "password_hash TEXT NOT NULL,"
                "role TEXT NOT NULL CHECK (role IN ('admin', 'reader')),"
                "is_active INTEGER NOT NULL DEFAULT 1 "
                "CHECK (is_active IN (0, 1)),"
                "reader_card_no TEXT NOT NULL DEFAULT '' CHECK (length(reader_card_no) <= 32),"
                "department TEXT NOT NULL DEFAULT '' CHECK (length(department) <= 50),"
                "contact TEXT NOT NULL DEFAULT '' CHECK (length(contact) <= 64),"
                "reader_type TEXT NOT NULL DEFAULT '普通读者' CHECK (length(reader_type) <= 20)"
                ")")),
            qPrintable(schema.lastError().text()));
        QVERIFY2(schema.exec(QStringLiteral(
                     "CREATE UNIQUE INDEX idx_users_reader_card_no "
                     "ON users (reader_card_no) WHERE reader_card_no <> ''")),
                 qPrintable(schema.lastError().text()));

        const PasswordHasher hasher(2000);
        QSqlQuery adminInsert(database);
        adminInsert.prepare(QStringLiteral(
            "INSERT INTO users "
            "(username, display_name, password_hash, role, is_active) "
            "VALUES (?, ?, ?, 'admin', 1)"));
        adminInsert.addBindValue(QStringLiteral("admin"));
        adminInsert.addBindValue(QStringLiteral("数据库管理员"));
        adminInsert.addBindValue(hasher.hashPassword(QStringLiteral("Admin123")));
        QVERIFY2(adminInsert.exec(), qPrintable(adminInsert.lastError().text()));

        SqliteAccountRepository repository(database);
        const AuthService authService(repository, hasher);
        const LoginResult login =
            authService.login(QStringLiteral("admin"), QStringLiteral("Admin123"));
        QVERIFY(login.ok);
        QCOMPARE(login.session.userId, 1);

        bool hasActiveLoan = false;
        ReaderAccountService readerService(repository, hasher,
                                           [&hasActiveLoan](int readerId) {
            return hasActiveLoan && readerId == 2;
        });
        ReaderProfileInput profile;
        profile.readerCardNo = QStringLiteral(" DB-CARD-001 ");
        profile.department = QStringLiteral(" 计算机学院 ");
        profile.contact = QStringLiteral(" 13800000000 ");
        profile.readerType = QStringLiteral(" 研究生 ");
        const AccountOperationResult created =
            readerService.createReader(login.session, QStringLiteral("reader"),
                                       QStringLiteral("数据库读者"),
                                       QStringLiteral("Reader123"), profile);
        QVERIFY(created.ok);

        const auto reader = repository.findByUsername(QStringLiteral("reader"));
        QVERIFY(reader.has_value());
        QCOMPARE(reader->id, 2);
        QCOMPARE(reader->readerCardNo, QStringLiteral("DB-CARD-001"));
        QCOMPARE(reader->department, QStringLiteral("计算机学院"));
        QCOMPARE(reader->contact, QStringLiteral("13800000000"));
        QCOMPARE(reader->readerType, QStringLiteral("研究生"));

        ReaderProfileInput anotherProfile;
        anotherProfile.readerCardNo = QStringLiteral("DB-CARD-001");
        const AccountOperationResult duplicateCard =
            readerService.createReader(login.session, QStringLiteral("other_reader"),
                                       QStringLiteral("另一读者"),
                                       QStringLiteral("Reader123"), anotherProfile);
        QVERIFY(!duplicateCard.ok);
        QCOMPARE(duplicateCard.error, AccountError::ReaderCardTaken);

        anotherProfile.readerCardNo = QStringLiteral(" DB-CARD-003 ");
        const AccountOperationResult distinctCard =
            readerService.createReader(login.session, QStringLiteral("other_reader"),
                                       QStringLiteral("另一读者"),
                                       QStringLiteral("Reader123"), anotherProfile);
        QVERIFY2(distinctCard.ok, qPrintable(distinctCard.message));
        QCOMPARE(repository.findByUsername(QStringLiteral("other_reader"))->readerCardNo,
                 QStringLiteral("DB-CARD-003"));

        ReaderProfileInput noCardProfile;
        const AccountOperationResult createdWithoutCard =
            readerService.createReader(login.session, QStringLiteral("no_card"),
                                       QStringLiteral("无证读者"),
                                       QStringLiteral("Reader123"), noCardProfile);
        QVERIFY2(createdWithoutCard.ok, qPrintable(createdWithoutCard.message));
        const AccountOperationResult secondWithoutCard =
            readerService.createReader(login.session, QStringLiteral("no_card_two"),
                                       QStringLiteral("无证读者二"),
                                       QStringLiteral("Reader123"), noCardProfile);
        QVERIFY2(secondWithoutCard.ok, qPrintable(secondWithoutCard.message));
        QSqlQuery cardRows(database);
        QVERIFY(cardRows.exec(QStringLiteral(
            "SELECT COUNT(*) FROM users WHERE role = 'reader' AND reader_card_no = ''")));
        QVERIFY(cardRows.next());
        QCOMPARE(cardRows.value(0).toInt(), 2);

        const AccountOperationResult duplicate =
            readerService.createReader(login.session, QStringLiteral("reader"),
                                       QStringLiteral("重复读者"),
                                       QStringLiteral("Reader123"));
        QVERIFY(!duplicate.ok);
        QVERIFY(duplicate.error == AccountError::UsernameTaken);

        const ReaderListResult readers = readerService.listReaders(login.session);
        QVERIFY(readers.ok);
        QCOMPARE(readers.readers.size(), 4);
        const auto readerListed = repository.findByUsername(QStringLiteral("reader"));
        QCOMPARE(readerListed->department, QStringLiteral("计算机学院"));
        const ReaderListResult byCard =
            readerService.listReaders(login.session, QStringLiteral("db-card-001"));
        QCOMPARE(byCard.readers.size(), 1);
        QCOMPARE(byCard.readers.first().username, QStringLiteral("reader"));

        ReaderUpdateInput update;
        update.id = reader->id;
        update.username = QStringLiteral("reader");
        update.displayName = QStringLiteral("数据库读者二号");
        update.newPassword = QStringLiteral("Reader456");
        update.readerCardNo = QStringLiteral("DB-CARD-002");
        update.department = QStringLiteral("外国语学院");
        update.contact = QStringLiteral("reader@example.com");
        update.readerType = QStringLiteral("教师");
        QVERIFY(readerService.updateReader(login.session, update).ok);
        QVERIFY(authService
                    .login(QStringLiteral("reader"), QStringLiteral("Reader456"))
                    .ok);
        auto persisted = repository.findById(reader->id);
        QCOMPARE(persisted->readerCardNo, QStringLiteral("DB-CARD-002"));
        QCOMPARE(persisted->department, QStringLiteral("外国语学院"));
        QCOMPARE(persisted->contact, QStringLiteral("reader@example.com"));
        QCOMPARE(persisted->readerType, QStringLiteral("教师"));

        // Clearing optional fields writes empty strings; blank reader type falls back to default.
        update.readerCardNo.clear();
        update.department.clear();
        update.contact.clear();
        update.readerType.clear();
        update.newPassword.clear();
        QVERIFY(readerService.updateReader(login.session, update).ok);
        persisted = repository.findById(reader->id);
        QVERIFY(persisted->readerCardNo.isEmpty());
        QVERIFY(persisted->department.isEmpty());
        QVERIFY(persisted->contact.isEmpty());
        QCOMPARE(persisted->readerType, QStringLiteral("普通读者"));
        QVERIFY(authService
                    .login(QStringLiteral("reader"), QStringLiteral("Reader456"))
                    .ok);

        // A card number owned by another row is rejected, both by the service and by the DB.
        update.readerCardNo = QStringLiteral("DB-CARD-003");
        const AccountOperationResult updateConflict =
            readerService.updateReader(login.session, update);
        QVERIFY(!updateConflict.ok);
        QCOMPARE(updateConflict.error, AccountError::ReaderCardTaken);
        QSqlQuery directConflict(database);
        QVERIFY(directConflict.exec(QStringLiteral(
            "UPDATE users SET reader_card_no = 'DB-CARD-003' WHERE username = 'reader'")) == false);
        QVERIFY(directConflict.lastError().text().contains(QStringLiteral("UNIQUE")));

        const auto activeRecords = repository.listActiveReaders();
        QCOMPARE(activeRecords.size(), 4);
        for (const AccountRecord &active : activeRecords) {
            QCOMPARE(active.role, UserRole::Reader);
            QVERIFY(active.isActive);
        }

        hasActiveLoan = true;
        const AccountOperationResult blocked =
            readerService.setReaderActive(login.session, reader->id, false);
        QVERIFY(!blocked.ok);
        QVERIFY(blocked.error == AccountError::ActiveLoans);

        hasActiveLoan = false;
        QVERIFY(readerService.setReaderActive(login.session, reader->id, false).ok);
        QVERIFY(!repository.findById(reader->id)->isActive);

        database.close();
    }

    QSqlDatabase::removeDatabase(connectionName);
}

QTEST_GUILESS_MAIN(AccountsTest)

#include "tst_accounts.moc"
