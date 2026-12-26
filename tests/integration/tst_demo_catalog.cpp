#include "accounts/password_hasher.h"
#include "app/library_database.h"
#include "catalog/book_service.h"
#include "circulation/circulation_service.h"

#include <QStringList>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>

namespace {
const UserSession admin{1, QStringLiteral("25334162"), UserRole::Admin, {}};
const UserSession reader{3, QStringLiteral("25334063"), UserRole::Reader, {}};

struct DemoAccountExpectation {
    int id;
    const char *username;
    const char *displayName;
    const char *role;
};

constexpr DemoAccountExpectation expectedDemoAccounts[] = {
    {1, "25334162", "张永昌", "admin"},
    {2, "25334044", "洪祥", "reader"},
    {3, "25334063", "梁健飞", "reader"},
    {4, "24322075", "廖达雄", "admin"},
};

// 把刚初始化的库改写为上一版长期使用的演示库形态，用于验证原地升级。
bool convertDemoToLegacyAccounts(const QSqlDatabase &database)
{
    struct LegacyAccount {
        int id;
        const char *username;
        const char *displayName;
        const char *role;
        int isActive;
    };
    constexpr LegacyAccount legacyAccounts[] = {
        {1, "demo-admin", "演示管理员", "admin", 1},
        {2, "demo-reader-a", "演示读者甲", "reader", 1},
        {3, "demo-reader-b", "演示读者乙", "reader", 1},
        {4, "demo-reader-disabled", "已停用演示读者", "reader", 0},
    };
    for (const auto &account : legacyAccounts) {
        QSqlQuery update(database);
        if (!update.prepare(QStringLiteral(
                "UPDATE users SET username = ?, display_name = ?, password_hash = ?, role = ?, "
                "is_active = ? WHERE id = ?"))) {
            return false;
        }
        update.addBindValue(QString::fromUtf8(account.username));
        update.addBindValue(QString::fromUtf8(account.displayName));
        update.addBindValue(QStringLiteral("!demo-login-unconfigured!"));
        update.addBindValue(QString::fromUtf8(account.role));
        update.addBindValue(account.isActive);
        update.addBindValue(account.id);
        if (!update.exec()) {
            return false;
        }
    }
    QSqlQuery legacyLoan(database);
    return legacyLoan.exec(QStringLiteral(
        "UPDATE loans SET reader_id = 4, borrowed_by = 4, operator_id = NULL, "
        "return_operator_id = 1, returned_by = 1 WHERE id = 3"));
}

QStringList bilingualParts(const QString &label)
{
    const auto separator = label.indexOf(QStringLiteral("（"));
    if (separator <= 0 || !label.endsWith(QStringLiteral("）")))
        return {};
    return {label.left(separator), label.mid(separator + 1).chopped(1)};
}
} // namespace

class TestDemoCatalog : public QObject
{
    Q_OBJECT

private slots:
    void seedsAndSearchesBilingualCatalog();
    void reopeningAndReseedingPreserveBorrowing();
    void seedsNamedStudentDemoAccounts();
    void upgradesLegacyDemoAccountsWithoutLosingData();
    void legacyUpgradeRejectsOccupiedUsernameAtomically();
};

void TestDemoCatalog::seedsAndSearchesBilingualCatalog()
{
    const QTemporaryDir directory;
    QVERIFY(directory.isValid());
    LibraryDatabase storage;
    const PasswordHasher hasher(1000);
    QString error;
    QVERIFY2(storage.open(directory.filePath(QStringLiteral("demo.sqlite3")), &error), qPrintable(error));
    QVERIFY2(storage.seedDemo(hasher, &error), qPrintable(error));

    CatalogService catalog(storage.database());
    const auto result = catalog.searchBooks(admin, {}, true);
    QVERIFY2(result.ok(), qPrintable(result.message));
    QCOMPARE(result.books.size(), 68);

    int copies = 0;
    int available = 0;
    int wuxiaTitles = 0;
    int classicTitles = 0;
    for (const auto &book : result.books) {
        copies += book.totalCount;
        available += book.availableCount;
        if (book.code == QStringLiteral("DEMO-001")) {
            QVERIFY(book.isActive);
            QCOMPARE(book.totalCount, 2);
            QCOMPARE(book.availableCount, 1);
            continue;
        }
        if (book.code == QStringLiteral("DEMO-002")) {
            QVERIFY(book.isActive);
            QCOMPARE(book.totalCount, 1);
            QCOMPARE(book.availableCount, 0);
            continue;
        }
        if (book.code == QStringLiteral("DEMO-003")) {
            QVERIFY(!book.isActive);
            QCOMPARE(book.totalCount, 1);
            QCOMPARE(book.availableCount, 1);
            continue;
        }

        wuxiaTitles += book.code.startsWith(QStringLiteral("JINYONG-"));
        classicTitles += book.code.startsWith(QStringLiteral("CLASSIC-"));
        QVERIFY(book.isActive);
        QVERIFY(book.totalCount > 0);
        QCOMPARE(book.availableCount, book.totalCount);

        const auto titles = bilingualParts(book.title);
        const auto authors = bilingualParts(book.author);
        QCOMPARE(titles.size(), 2);
        QCOMPARE(authors.size(), 2);
        for (const QString &term : titles + authors) {
            QVERIFY(!term.trimmed().isEmpty());
            const auto matches = catalog.searchBooks(reader, term);
            QVERIFY2(matches.ok(), qPrintable(matches.message));
            const auto found = std::find_if(matches.books.cbegin(), matches.books.cend(),
                                            [&book](const BookRecord &match) { return match.code == book.code; });
            QVERIFY2(found != matches.books.cend(), qPrintable(book.code + QStringLiteral(" / ") + term));
        }
    }
    QCOMPARE(copies, 1000);
    QCOMPARE(available, 998);
    QCOMPARE(wuxiaTitles, 15);
    QCOMPARE(classicTitles, 50);

    CirculationService circulation(storage.database());
    const auto loans = circulation.listLoans(admin);
    QVERIFY2(loans.ok(), qPrintable(loans.message));
    QCOMPARE(loans.loans.size(), 3);
    QStringList openCodes;
    QStringList returnedCodes;
    for (const auto &loan : loans.loans) {
        if (loan.isReturned())
            returnedCodes.append(loan.bookCode);
        else
            openCodes.append(loan.bookCode);
    }
    openCodes.sort();
    const QStringList expectedOpen{QStringLiteral("DEMO-001"), QStringLiteral("DEMO-002")};
    QCOMPARE(openCodes, expectedOpen);
    QCOMPARE(returnedCodes, QStringList{QStringLiteral("DEMO-003")});
}

void TestDemoCatalog::reopeningAndReseedingPreserveBorrowing()
{
    const QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto path = directory.filePath(QStringLiteral("demo.sqlite3"));
    const PasswordHasher hasher(1000);
    QString error;
    BookRecord book;
    LoanRecord borrowed;
    {
        LibraryDatabase storage;
        QVERIFY2(storage.open(path, &error), qPrintable(error));
        QVERIFY2(storage.seedDemo(hasher, &error), qPrintable(error));

        CatalogService catalog(storage.database());
        const auto matches = catalog.searchBooks(reader, QStringLiteral("JINYONG-001"));
        QVERIFY2(matches.ok(), qPrintable(matches.message));
        QCOMPARE(matches.books.size(), 1);
        book = matches.books.first();

        CirculationService circulation(storage.database());
        const auto checkout = circulation.borrowBook(reader, book.id);
        QVERIFY2(checkout.ok(), qPrintable(checkout.message));
        const auto loans = circulation.listLoans(reader);
        QVERIFY2(loans.ok(), qPrintable(loans.message));
        const auto found = std::find_if(loans.loans.cbegin(), loans.loans.cend(),
                                        [&book](const LoanRecord &loan) { return loan.bookId == book.id; });
        QVERIFY(found != loans.loans.cend());
        borrowed = *found;
        QVERIFY(!borrowed.isReturned());
    }

    LibraryDatabase reopened;
    QVERIFY2(reopened.open(path, &error), qPrintable(error));
    QVERIFY2(reopened.seedDemo(hasher, &error), qPrintable(error));
    QVERIFY2(reopened.seedDemo(hasher, &error), qPrintable(error));

    CatalogService catalog(reopened.database());
    const auto inventory = catalog.getBook(reader, book.id);
    QVERIFY2(inventory.ok(), qPrintable(inventory.message));
    QCOMPARE(inventory.book.code, book.code);
    QCOMPARE(inventory.book.totalCount, book.totalCount);
    QCOMPARE(inventory.book.availableCount, book.availableCount - 1);
    const auto books = catalog.searchBooks(admin, {}, true);
    QVERIFY2(books.ok(), qPrintable(books.message));
    QCOMPARE(books.books.size(), 68);

    CirculationService circulation(reopened.database());
    const auto loans = circulation.listLoans(admin);
    QVERIFY2(loans.ok(), qPrintable(loans.message));
    QCOMPARE(loans.loans.size(), 4);
    const auto found = std::find_if(loans.loans.cbegin(), loans.loans.cend(),
                                    [&borrowed](const LoanRecord &loan) { return loan.id == borrowed.id; });
    QVERIFY(found != loans.loans.cend());
    QCOMPARE(found->bookId, book.id);
    QCOMPARE(found->readerId, reader.userId);
    QCOMPARE(found->borrowedAt, borrowed.borrowedAt);
    QVERIFY(!found->isReturned());
    QVERIFY(std::any_of(loans.loans.cbegin(), loans.loans.cend(), [](const LoanRecord &loan) {
        return loan.bookCode == QStringLiteral("DEMO-003") && loan.isReturned();
    }));
}

void TestDemoCatalog::seedsNamedStudentDemoAccounts()
{
    LibraryDatabase storage;
    const PasswordHasher hasher(1000);
    QString error;
    QVERIFY2(storage.open(QStringLiteral(":memory:"), &error), qPrintable(error));
    QVERIFY2(storage.seedDemo(hasher, &error), qPrintable(error));
    const QSqlDatabase database = storage.database();

    QSqlQuery rows(database);
    QVERIFY(rows.exec(QStringLiteral(
        "SELECT id, username, display_name, role, is_active, password_hash, "
        "reader_card_no, department, contact, reader_type FROM users ORDER BY id")));
    for (const auto &expected : expectedDemoAccounts) {
        QVERIFY(rows.next());
        const QString username = QString::fromUtf8(expected.username);
        QCOMPARE(rows.value(0).toInt(), expected.id);
        QCOMPARE(rows.value(1).toString(), username);
        QCOMPARE(rows.value(2).toString(), QString::fromUtf8(expected.displayName));
        QCOMPARE(rows.value(3).toString(), QString::fromUtf8(expected.role));
        QCOMPARE(rows.value(4).toInt(), 1);
        QVERIFY(hasher.verifyPassword(username, rows.value(5).toString()));
        QVERIFY(!hasher.verifyPassword(QStringLiteral("Admin123"), rows.value(5).toString()));
        QVERIFY(rows.value(6).toString().isEmpty());
        QVERIFY(rows.value(7).toString().isEmpty());
        QVERIFY(rows.value(8).toString().isEmpty());
        QCOMPARE(rows.value(9).toString(), QStringLiteral("普通读者"));
    }
    QVERIFY(!rows.next());

    QSqlQuery loan(database);
    QVERIFY(loan.exec(QStringLiteral(
        "SELECT reader_id, borrowed_by, returned_by FROM loans WHERE id = 3")));
    QVERIFY(loan.next());
    QCOMPARE(loan.value(0).toInt(), 2);
    QCOMPARE(loan.value(1).toInt(), 2);
    QCOMPARE(loan.value(2).toInt(), 1);
    loan.finish();
    QVERIFY(loan.exec(QStringLiteral(
        "SELECT COUNT(*) FROM loans WHERE reader_id = 4 OR borrowed_by = 4 OR returned_by = 4")));
    QVERIFY(loan.next());
    QCOMPARE(loan.value(0).toInt(), 0);
}

void TestDemoCatalog::upgradesLegacyDemoAccountsWithoutLosingData()
{
    const QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("upgrade-demo.sqlite3"));
    const PasswordHasher hasher(1000);
    const QString extraPassword = QStringLiteral("extra-reader-secret");
    const QString changedPassword = QStringLiteral("changed-after-upgrade");
    const QString extraHash = hasher.hashPassword(extraPassword);
    const QString changedHash = hasher.hashPassword(changedPassword);
    QString error;

    {
        LibraryDatabase storage;
        QVERIFY2(storage.open(path, &error), qPrintable(error));
        QVERIFY2(storage.seedDemo(hasher, &error), qPrintable(error));
        const QSqlDatabase database = storage.database();
        QSqlQuery extra(database);
        QVERIFY(extra.prepare(QStringLiteral(
            "INSERT INTO users (id, username, display_name, password_hash, role, is_active) "
            "VALUES (10, '20261234', '测试新增读者', ?, 'reader', 1)")));
        extra.addBindValue(extraHash);
        QVERIFY2(extra.exec(), qPrintable(extra.lastError().text()));
        QVERIFY(convertDemoToLegacyAccounts(database));
    }

    LibraryDatabase reopened;
    QVERIFY2(reopened.open(path, &error), qPrintable(error));
    QVERIFY2(reopened.seedDemo(hasher, &error), qPrintable(error));
    QVERIFY2(reopened.seedDemo(hasher, &error), qPrintable(error));
    const QSqlDatabase database = reopened.database();

    QSqlQuery rows(database);
    QVERIFY(rows.exec(QStringLiteral(
        "SELECT id, username, display_name, role, is_active, password_hash FROM users "
        "WHERE id <= 4 ORDER BY id")));
    for (const auto &expected : expectedDemoAccounts) {
        QVERIFY(rows.next());
        const QString username = QString::fromUtf8(expected.username);
        QCOMPARE(rows.value(0).toInt(), expected.id);
        QCOMPARE(rows.value(1).toString(), username);
        QCOMPARE(rows.value(2).toString(), QString::fromUtf8(expected.displayName));
        QCOMPARE(rows.value(3).toString(), QString::fromUtf8(expected.role));
        QCOMPARE(rows.value(4).toInt(), 1);
        QVERIFY(hasher.verifyPassword(username, rows.value(5).toString()));
    }
    QVERIFY(!rows.next());

    QSqlQuery preserved(database);
    QVERIFY(preserved.exec(QStringLiteral(
        "SELECT username, display_name, role, is_active, password_hash FROM users WHERE id = 10")));
    QVERIFY(preserved.next());
    QCOMPARE(preserved.value(0).toString(), QStringLiteral("20261234"));
    QCOMPARE(preserved.value(1).toString(), QStringLiteral("测试新增读者"));
    QCOMPARE(preserved.value(2).toString(), QStringLiteral("reader"));
    QCOMPARE(preserved.value(3).toInt(), 1);
    QVERIFY(hasher.verifyPassword(extraPassword, preserved.value(4).toString()));
    preserved.finish();

    QSqlQuery loan(database);
    QVERIFY(loan.exec(QStringLiteral(
        "SELECT reader_id, borrowed_by, returned_by, operator_id, return_operator_id "
        "FROM loans WHERE id = 3")));
    QVERIFY(loan.next());
    QCOMPARE(loan.value(0).toInt(), 2);
    QCOMPARE(loan.value(1).toInt(), 2);
    QCOMPARE(loan.value(2).toInt(), 1);
    QVERIFY(loan.value(3).isNull());
    QCOMPARE(loan.value(4).toInt(), 1);
    loan.finish();

    QSqlQuery change(database);
    QVERIFY(change.prepare(QStringLiteral("UPDATE users SET password_hash = ? WHERE id = 2")));
    change.addBindValue(changedHash);
    QVERIFY(change.exec());
    QVERIFY2(reopened.seedDemo(hasher, &error), qPrintable(error));
    QSqlQuery afterReseed(database);
    QVERIFY(afterReseed.exec(QStringLiteral("SELECT password_hash FROM users WHERE id = 2")));
    QVERIFY(afterReseed.next());
    QCOMPARE(afterReseed.value(0).toString(), changedHash);
    QVERIFY(hasher.verifyPassword(changedPassword, afterReseed.value(0).toString()));
    QVERIFY(!hasher.verifyPassword(QStringLiteral("25334044"), afterReseed.value(0).toString()));
}

void TestDemoCatalog::legacyUpgradeRejectsOccupiedUsernameAtomically()
{
    const QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("upgrade-collision.sqlite3"));
    const PasswordHasher hasher(1000);
    QString error;
    {
        LibraryDatabase storage;
        QVERIFY2(storage.open(path, &error), qPrintable(error));
        QVERIFY2(storage.seedDemo(hasher, &error), qPrintable(error));
        const QSqlDatabase database = storage.database();
        QVERIFY(convertDemoToLegacyAccounts(database));
        QSqlQuery collision(database);
        QVERIFY2(collision.exec(QStringLiteral(
                     "INSERT INTO users (id, username, display_name, password_hash, role, is_active) "
                     "VALUES (99, '25334162', '占用学号的已有账号', '!existing!', 'reader', 1)")),
                 qPrintable(collision.lastError().text()));
    }

    LibraryDatabase reopened;
    QVERIFY2(reopened.open(path, &error), qPrintable(error));
    error.clear();
    QVERIFY(!reopened.seedDemo(hasher, &error));
    QVERIFY2(error.contains(QStringLiteral("25334162")), qPrintable(error));
    QVERIFY2(error.contains(QStringLiteral("已被其他账号占用")), qPrintable(error));
    const QSqlDatabase database = reopened.database();
    QSqlQuery unchanged(database);
    QVERIFY(unchanged.exec(QStringLiteral(
        "SELECT COUNT(*) FROM users WHERE id <= 4 AND username IN "
        "('demo-admin','demo-reader-a','demo-reader-b','demo-reader-disabled')")));
    QVERIFY(unchanged.next());
    QCOMPARE(unchanged.value(0).toInt(), 4);
    unchanged.finish();
    QVERIFY(unchanged.exec(QStringLiteral(
        "SELECT display_name, role, is_active, password_hash FROM users WHERE id = 4")));
    QVERIFY(unchanged.next());
    QCOMPARE(unchanged.value(0).toString(), QStringLiteral("已停用演示读者"));
    QCOMPARE(unchanged.value(1).toString(), QStringLiteral("reader"));
    QCOMPARE(unchanged.value(2).toInt(), 0);
    QCOMPARE(unchanged.value(3).toString(), QStringLiteral("!demo-login-unconfigured!"));
    unchanged.finish();
    QVERIFY(unchanged.exec(QStringLiteral(
        "SELECT reader_id, borrowed_by FROM loans WHERE id = 3")));
    QVERIFY(unchanged.next());
    QCOMPARE(unchanged.value(0).toInt(), 4);
    QCOMPARE(unchanged.value(1).toInt(), 4);
    unchanged.finish();

    QSqlQuery remove(database);
    QVERIFY(remove.exec(QStringLiteral("DELETE FROM users WHERE id = 99")));
    QVERIFY2(reopened.seedDemo(hasher, &error), qPrintable(error));
    QVERIFY(unchanged.exec(QStringLiteral(
        "SELECT username, display_name, role, is_active FROM users WHERE id = 4")));
    QVERIFY(unchanged.next());
    QCOMPARE(unchanged.value(0).toString(), QStringLiteral("24322075"));
    QCOMPARE(unchanged.value(1).toString(), QStringLiteral("廖达雄"));
    QCOMPARE(unchanged.value(2).toString(), QStringLiteral("admin"));
    QCOMPARE(unchanged.value(3).toInt(), 1);
}

QTEST_GUILESS_MAIN(TestDemoCatalog)
#include "tst_demo_catalog.moc"
