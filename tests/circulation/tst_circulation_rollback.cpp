#include "accounts/password_hasher.h"
#include "app/library_database.h"
#include "circulation/circulation_service.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QtTest>

namespace {
constexpr int demoReaderId = 3;
const UserSession demoReader{demoReaderId, QStringLiteral("demo-reader-b"), UserRole::Reader, {}};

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

QTEST_GUILESS_MAIN(TestCirculationRollback)
#include "tst_circulation_rollback.moc"
