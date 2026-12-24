#include "accounts/password_hasher.h"
#include "app/library_database.h"
#include "circulation/circulation_service.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QtTest>

namespace {
constexpr int demoReaderId = 3;
const UserSession demoReader{demoReaderId, QStringLiteral("demo-reader-b"), UserRole::Reader, {}};
const UserSession demoAdmin{1, QStringLiteral("demo-admin"), UserRole::Admin,
                            QStringLiteral("演示管理员")};

int scalarInt(const QSqlDatabase &database, const QString &sql)
{
    QSqlQuery query(database);
    if (!query.exec(sql) || !query.next())
        return -1;
    return query.value(0).toInt();
}

void verifyBookAndLoans(const QSqlDatabase &database, int bookId, int availableCount,
                        int loanCount, int returnedCount)
{
    QSqlQuery query(database);
    QVERIFY2(query.prepare(QStringLiteral(
        "SELECT b.available_count, COUNT(l.id), COUNT(l.returned_at) "
        "FROM books b LEFT JOIN loans l ON l.book_id = b.id AND l.reader_id = ? "
        "WHERE b.id = ? GROUP BY b.id")), qPrintable(query.lastError().text()));
    query.addBindValue(demoReaderId);
    query.addBindValue(bookId);
    QVERIFY2(query.exec(), qPrintable(query.lastError().text()));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), availableCount);
    QCOMPARE(query.value(1).toInt(), loanCount);
    QCOMPARE(query.value(2).toInt(), returnedCount);
}
} // namespace

class TestCirculationRollback : public QObject
{
    Q_OBJECT

private slots:
    void failedLoanInsertRollsBackStock();
    void failedStockUpdateRollsBackReturn();
    void failedAdminLoanInsertRollsBackStock();
    void failedAdminReturnStockUpdateRollsBackReturn();
};

void TestCirculationRollback::failedLoanInsertRollsBackStock()
{
    LibraryDatabase storage;
    QString error;
    QVERIFY2(storage.open(QStringLiteral(":memory:"), &error), qPrintable(error));
    QVERIFY2(storage.seedDemo(PasswordHasher(1000), &error), qPrintable(error));
    const auto database = storage.database();
    CirculationService circulation(database);
    QSqlQuery failureInjection(database);
    constexpr int bookId = 1; // DEMO-001 has one copy available to reader B.
    verifyBookAndLoans(database, bookId, 1, 0, 0);

    QVERIFY2(failureInjection.exec(QStringLiteral(
                 "CREATE TEMP TRIGGER fail_loan_insert BEFORE INSERT ON loans "
                 "BEGIN SELECT RAISE(ABORT, 'forced loan insert failure'); END")),
             qPrintable(failureInjection.lastError().text()));
    const auto failure = circulation.borrowBook(demoReader, bookId);
    QCOMPARE(failure.error, BusinessError::DatabaseError);
    verifyBookAndLoans(database, bookId, 1, 0, 0);

    QVERIFY2(failureInjection.exec(QStringLiteral("DROP TRIGGER fail_loan_insert")),
             qPrintable(failureInjection.lastError().text()));
    const auto retry = circulation.borrowBook(demoReader, bookId);
    QVERIFY2(retry.ok(), qPrintable(retry.message));
    verifyBookAndLoans(database, bookId, 0, 1, 0);
}

void TestCirculationRollback::failedStockUpdateRollsBackReturn()
{
    LibraryDatabase storage;
    QString error;
    QVERIFY2(storage.open(QStringLiteral(":memory:"), &error), qPrintable(error));
    QVERIFY2(storage.seedDemo(PasswordHasher(1000), &error), qPrintable(error));
    const auto database = storage.database();
    CirculationService circulation(database);
    QSqlQuery failureInjection(database);
    constexpr int bookId = 2; // DEMO-002 is already held by reader B in loan 2.
    constexpr int loanId = 2;
    verifyBookAndLoans(database, bookId, 0, 1, 0);

    QVERIFY2(failureInjection.exec(QStringLiteral(
                 "CREATE TEMP TRIGGER fail_stock_restore BEFORE UPDATE OF available_count ON books "
                 "BEGIN SELECT RAISE(ABORT, 'forced stock update failure'); END")),
             qPrintable(failureInjection.lastError().text()));
    const auto failure = circulation.returnBook(demoReader, loanId);
    QCOMPARE(failure.error, BusinessError::DatabaseError);
    verifyBookAndLoans(database, bookId, 0, 1, 0);

    QVERIFY2(failureInjection.exec(QStringLiteral("DROP TRIGGER fail_stock_restore")),
             qPrintable(failureInjection.lastError().text()));
    const auto retry = circulation.returnBook(demoReader, loanId);
    QVERIFY2(retry.ok(), qPrintable(retry.message));
    verifyBookAndLoans(database, bookId, 1, 1, 1);
}

void TestCirculationRollback::failedAdminLoanInsertRollsBackStock()
{
    LibraryDatabase storage;
    QString error;
    QVERIFY2(storage.open(QStringLiteral(":memory:"), &error), qPrintable(error));
    QVERIFY2(storage.seedDemo(PasswordHasher(1000), &error), qPrintable(error));
    const auto database = storage.database();
    CirculationService circulation(database);
    QSqlQuery failureInjection(database);
    constexpr int bookId = 1;
    verifyBookAndLoans(database, bookId, 1, 0, 0);

    QVERIFY2(failureInjection.exec(QStringLiteral(
                 "CREATE TEMP TRIGGER fail_admin_loan_insert BEFORE INSERT ON loans "
                 "BEGIN SELECT RAISE(ABORT, 'forced admin loan insert failure'); END")),
             qPrintable(failureInjection.lastError().text()));
    const auto failure = circulation.adminBorrowBook(demoAdmin, demoReaderId, bookId);
    QCOMPARE(failure.error, BusinessError::DatabaseError);
    verifyBookAndLoans(database, bookId, 1, 0, 0);

    QVERIFY2(failureInjection.exec(QStringLiteral("DROP TRIGGER fail_admin_loan_insert")),
             qPrintable(failureInjection.lastError().text()));
    const auto retry = circulation.adminBorrowBook(demoAdmin, demoReaderId, bookId);
    QVERIFY2(retry.ok(), qPrintable(retry.message));
    verifyBookAndLoans(database, bookId, 0, 1, 0);
    QSqlQuery persisted(database);
    QVERIFY(persisted.exec(QStringLiteral(
        "SELECT operator_id, return_operator_id, due_at IS NOT NULL "
        "FROM loans WHERE reader_id = 3 AND book_id = 1 AND returned_at IS NULL")));
    QVERIFY(persisted.next());
    QCOMPARE(persisted.value(0).toInt(), 1);
    QVERIFY(persisted.value(1).isNull());
    QCOMPARE(persisted.value(2).toInt(), 1);
}

void TestCirculationRollback::failedAdminReturnStockUpdateRollsBackReturn()
{
    LibraryDatabase storage;
    QString error;
    QVERIFY2(storage.open(QStringLiteral(":memory:"), &error), qPrintable(error));
    QVERIFY2(storage.seedDemo(PasswordHasher(1000), &error), qPrintable(error));
    const auto database = storage.database();
    CirculationService circulation(database);
    QSqlQuery failureInjection(database);
    constexpr int bookId = 2;
    constexpr int loanId = 2;
    verifyBookAndLoans(database, bookId, 0, 1, 0);

    QVERIFY2(failureInjection.exec(QStringLiteral(
                 "CREATE TEMP TRIGGER fail_admin_stock_restore "
                 "BEFORE UPDATE OF available_count ON books "
                 "BEGIN SELECT RAISE(ABORT, 'forced admin stock update failure'); END")),
             qPrintable(failureInjection.lastError().text()));
    const auto failure = circulation.adminReturnBook(demoAdmin, loanId);
    QCOMPARE(failure.error, BusinessError::DatabaseError);
    verifyBookAndLoans(database, bookId, 0, 1, 0);
    QCOMPARE(scalarInt(database, QStringLiteral(
        "SELECT COUNT(*) FROM loans WHERE id = 2 AND returned_at IS NULL "
        "AND return_operator_id IS NULL")), 1);

    QVERIFY2(failureInjection.exec(QStringLiteral("DROP TRIGGER fail_admin_stock_restore")),
             qPrintable(failureInjection.lastError().text()));
    const auto retry = circulation.adminReturnBook(demoAdmin, loanId);
    QVERIFY2(retry.ok(), qPrintable(retry.message));
    verifyBookAndLoans(database, bookId, 1, 1, 1);
    QCOMPARE(scalarInt(database, QStringLiteral(
        "SELECT COUNT(*) FROM loans WHERE id = 2 AND returned_at IS NOT NULL "
        "AND return_operator_id = 1")), 1);
}

QTEST_GUILESS_MAIN(TestCirculationRollback)
#include "tst_circulation_rollback.moc"
