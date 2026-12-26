#include "accounts/password_hasher.h"
#include "app/library_database.h"
#include "circulation/circulation_service.h"

#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

namespace {
const UserSession admin{1, QStringLiteral("25334162"), UserRole::Admin,
                        QStringLiteral("张永昌")};
const UserSession readerA{2, QStringLiteral("25334044"), UserRole::Reader,
                          QStringLiteral("洪祥")};
const UserSession readerB{3, QStringLiteral("25334063"), UserRole::Reader,
                          QStringLiteral("梁健飞")};

QString utcIso(const QDateTime &time)
{
    return time.toUTC().toString(Qt::ISODate);
}

bool executeSql(const QSqlDatabase &database, const QString &sql, QString *error = nullptr)
{
    QSqlQuery query(database);
    if (query.exec(sql))
        return true;
    if (error)
        *error = query.lastError().text();
    return false;
}

bool openDemo(LibraryDatabase &storage, QSqlDatabase &database)
{
    QString error;
    if (!storage.open(QStringLiteral(":memory:"), &error)
        || !storage.seedDemo(PasswordHasher(1000), &error)) {
        qWarning("%s", qPrintable(error));
        return false;
    }
    database = storage.database();
    return true;
}

int scalarInt(const QSqlDatabase &database, const QString &sql, const QVariantList &bindings = {})
{
    QSqlQuery query(database);
    query.prepare(sql);
    for (const auto &binding : bindings)
        query.addBindValue(binding);
    if (!query.exec() || !query.next())
        return -1;
    return query.value(0).toInt();
}

const LoanRecord *loanById(const LoanListResult &result, int id)
{
    for (const auto &loan : result.loans) {
        if (loan.id == id)
            return &loan;
    }
    return nullptr;
}

bool containsLoanId(const LoanListResult &result, int id)
{
    return loanById(result, id) != nullptr;
}

bool tableHasColumn(const QSqlDatabase &database, const QString &table, const QString &column)
{
    QSqlQuery query(database);
    if (!query.exec(QStringLiteral("PRAGMA table_info(%1)").arg(table)))
        return false;
    while (query.next()) {
        if (query.value(1).toString() == column)
            return true;
    }
    return false;
}
} // namespace

class TestCirculationDueStatistics : public QObject
{
    Q_OBJECT

private slots:
    void adminProxyBorrowAndReturnRecordsOperator();
    void adminProxyPermissionsAndValidation();
    void dueDateOverdueBoundaryAndReturnStopsOverdue();
    void legacyDatabaseMigrationBackfillsDueDate();
    void pr18DatabaseMigrationBackfillsOperatorFields();
    void statisticsAggregatesAcrossMonths();
};

void TestCirculationDueStatistics::adminProxyBorrowAndReturnRecordsOperator()
{
    LibraryDatabase storage;
    QSqlDatabase database;
    QVERIFY(openDemo(storage, database));
    CirculationService circulation(database);

    QCOMPARE(scalarInt(database, QStringLiteral("SELECT available_count FROM books WHERE id = 1")), 1);
    const auto borrowed = circulation.adminBorrowBook(admin, readerB.userId, 1);
    QVERIFY2(borrowed.ok(), qPrintable(borrowed.message));
    QCOMPARE(scalarInt(database, QStringLiteral("SELECT available_count FROM books WHERE id = 1")), 0);

    QSqlQuery persisted(database);
    QVERIFY(persisted.exec(QStringLiteral(
        "SELECT id, borrowed_at, due_at, operator_id, return_operator_id, borrowed_by, returned_by FROM loans "
        "WHERE reader_id = 3 AND book_id = 1 AND returned_at IS NULL")));
    QVERIFY(persisted.next());
    const int loanId = persisted.value(0).toInt();
    const QString borrowedRaw = persisted.value(1).toString();
    const QString dueRaw = persisted.value(2).toString();
    const int storedOperator = persisted.value(3).toInt();
    const bool storedReturnOperatorIsNull = persisted.value(4).isNull();
    QCOMPARE(persisted.value(5).toInt(), admin.userId);
    QVERIFY(persisted.value(6).isNull());
    QVERIFY(!persisted.next());
    const QDateTime borrowedAt = QDateTime::fromString(borrowedRaw, Qt::ISODate);
    const QDateTime dueAt = QDateTime::fromString(dueRaw, Qt::ISODate);
    QVERIFY(borrowedAt.isValid() && dueAt.isValid());
    QCOMPARE(borrowedAt.secsTo(dueAt), qint64(CirculationService::loanPeriodDays) * 86400);
    QCOMPARE(storedOperator, admin.userId);
    QVERIFY(storedReturnOperatorIsNull);
    persisted.finish();

    const auto readerLoans = circulation.listLoans(readerB);
    QVERIFY2(readerLoans.ok(), qPrintable(readerLoans.message));
    const LoanRecord *record = loanById(readerLoans, loanId);
    QVERIFY(record);
    QCOMPARE(record->readerId, readerB.userId);
    QCOMPARE(record->operatorName, QStringLiteral("张永昌"));
    QVERIFY(record->returnOperatorName.isEmpty());
    QVERIFY(record->returnedAt.isEmpty());
    QCOMPARE(record->dueAt, dueAt.toLocalTime().toString(Qt::ISODate));
    QVERIFY(!record->isOverdue);
    QCOMPARE(record->overdueDays, 0);

    const auto readerOutstanding = circulation.listOutstandingLoans(admin, readerB.userId);
    QVERIFY2(readerOutstanding.ok(), qPrintable(readerOutstanding.message));
    QCOMPARE(readerOutstanding.loans.size(), 2);
    for (const auto &loan : readerOutstanding.loans) {
        QCOMPARE(loan.readerId, readerB.userId);
        QVERIFY(!loan.isReturned());
    }
    const auto allOutstanding = circulation.listOutstandingLoans(admin);
    QVERIFY(allOutstanding.ok());
    QCOMPARE(allOutstanding.loans.size(), 3);
    QCOMPARE(circulation.listOutstandingLoans(admin, readerA.userId).loans.size(), 1);

    const auto returned = circulation.adminReturnBook(admin, loanId);
    QVERIFY2(returned.ok(), qPrintable(returned.message));
    QCOMPARE(scalarInt(database, QStringLiteral("SELECT available_count FROM books WHERE id = 1")), 1);
    QSqlQuery afterReturn(database);
    QVERIFY(afterReturn.exec(QStringLiteral(
        "SELECT returned_at IS NOT NULL, return_operator_id, operator_id, borrowed_by, returned_by "
        "FROM loans WHERE id = %1")
                                    .arg(loanId)));
    QVERIFY(afterReturn.next());
    QCOMPARE(afterReturn.value(0).toInt(), 1);
    QCOMPARE(afterReturn.value(1).toInt(), admin.userId);
    QCOMPARE(afterReturn.value(2).toInt(), admin.userId);
    QCOMPARE(afterReturn.value(3).toInt(), admin.userId);
    QCOMPARE(afterReturn.value(4).toInt(), admin.userId);
    afterReturn.finish();

    const auto returnedRecord = loanById(circulation.listLoans(readerB), loanId);
    QVERIFY(returnedRecord);
    QVERIFY(returnedRecord->isReturned());
    QCOMPARE(returnedRecord->returnOperatorName, QStringLiteral("张永昌"));
    QCOMPARE(returnedRecord->operatorName, QStringLiteral("张永昌"));
    QVERIFY(!returnedRecord->isOverdue);
    QCOMPARE(returnedRecord->overdueDays, 0);

    QCOMPARE(circulation.adminReturnBook(admin, loanId).error, BusinessError::AlreadyReturned);
    QCOMPARE(circulation.adminReturnBook(admin, 3).error, BusinessError::AlreadyReturned);
    QCOMPARE(circulation.adminReturnBook(admin, 999).error, BusinessError::NotFound);
}

void TestCirculationDueStatistics::adminProxyPermissionsAndValidation()
{
    LibraryDatabase storage;
    QSqlDatabase database;
    QVERIFY(openDemo(storage, database));
    CirculationService circulation(database);
    QSqlQuery inactive(database);
    QVERIFY(inactive.exec(QStringLiteral(
        "INSERT INTO users (id, username, display_name, password_hash, role, is_active) "
        "VALUES (5, 'disabled-test-reader', '停用测试读者', '!inactive-test!', 'reader', 0)")));

    QCOMPARE(circulation.adminBorrowBook(readerA, 3, 1).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.adminReturnBook(readerA, 2).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.borrowBook(admin, 1).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.returnBook(admin, 2).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.listOverdueLoans(readerA).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.listOutstandingLoans(readerA).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.getStatistics(readerA).error, BusinessError::PermissionDenied);

    const UserSession disabledAdmin{5, QStringLiteral("disabled-test-reader"), UserRole::Admin, {}};
    QCOMPARE(circulation.adminBorrowBook(disabledAdmin, 2, 1).error,
             BusinessError::AccountDisabled);
    QCOMPARE(circulation.adminReturnBook(disabledAdmin, 2).error,
             BusinessError::AccountDisabled);
    QCOMPARE(circulation.getStatistics(disabledAdmin).error, BusinessError::AccountDisabled);

    const UserSession forgedAdmin{2, QStringLiteral("25334044"), UserRole::Admin, {}};
    QCOMPARE(circulation.adminBorrowBook(forgedAdmin, 3, 1).error,
             BusinessError::PermissionDenied);
    QCOMPARE(circulation.adminReturnBook(forgedAdmin, 2).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.listOverdueLoans(forgedAdmin).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.listOutstandingLoans(forgedAdmin).error,
             BusinessError::PermissionDenied);
    QCOMPARE(circulation.getStatistics(forgedAdmin).error, BusinessError::PermissionDenied);
    const UserSession forgedReader{1, QStringLiteral("25334162"), UserRole::Reader, {}};
    QCOMPARE(circulation.borrowBook(forgedReader, 1).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.returnBook(forgedReader, 2).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.listLoans(forgedReader).error, BusinessError::PermissionDenied);
    const UserSession invalid{1, QStringLiteral("x"), UserRole::Unknown, {}};
    QCOMPARE(circulation.adminReturnBook(invalid, 2).error, BusinessError::NotAuthenticated);

    QCOMPARE(circulation.adminBorrowBook(admin, 0, 1).error, BusinessError::InvalidArgument);
    QCOMPARE(circulation.adminBorrowBook(admin, 3, 0).error, BusinessError::InvalidArgument);
    QCOMPARE(circulation.adminReturnBook(admin, 0).error, BusinessError::InvalidArgument);
    QCOMPARE(circulation.adminBorrowBook(admin, 999, 1).error, BusinessError::NotFound);
    QCOMPARE(circulation.adminBorrowBook(admin, 3, 999).error, BusinessError::NotFound);
    QCOMPARE(circulation.adminBorrowBook(admin, 1, 1).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.adminBorrowBook(admin, 4, 1).error, BusinessError::PermissionDenied);
    QCOMPARE(circulation.adminBorrowBook(admin, 5, 1).error, BusinessError::AccountDisabled);
    QCOMPARE(circulation.adminBorrowBook(admin, 2, 3).error, BusinessError::BookInactive);
    QCOMPARE(circulation.adminBorrowBook(admin, 3, 2).error, BusinessError::DuplicateLoan);
    QCOMPARE(circulation.adminBorrowBook(admin, 2, 2).error, BusinessError::NoStock);
    QCOMPARE(circulation.listOutstandingLoans(admin, -1).error, BusinessError::InvalidArgument);
    QCOMPARE(scalarInt(database, QStringLiteral("SELECT available_count FROM books WHERE id = 1")), 1);
    QCOMPARE(scalarInt(database, QStringLiteral("SELECT COUNT(*) FROM loans")), 3);
}

void TestCirculationDueStatistics::dueDateOverdueBoundaryAndReturnStopsOverdue()
{
    LibraryDatabase storage;
    QSqlDatabase database;
    QVERIFY(openDemo(storage, database));
    CirculationService circulation(database);
    const QDateTime now = QDateTime::currentDateTimeUtc();

    QVERIFY2(executeSql(database, QStringLiteral("UPDATE loans SET due_at = '%1' WHERE id = 1")
                                      .arg(utcIso(now.addDays(2)))),
             qPrintable(database.lastError().text()));
    auto readerLoans = circulation.listLoans(readerA);
    QVERIFY(readerLoans.ok());
    QVERIFY(loanById(readerLoans, 1));
    QVERIFY(!loanById(readerLoans, 1)->isOverdue);
    QCOMPARE(loanById(readerLoans, 1)->overdueDays, 0);
    QVERIFY(!containsLoanId(circulation.listOverdueLoans(admin), 1));

    QVERIFY(executeSql(database, QStringLiteral("UPDATE loans SET due_at = '%1' WHERE id = 1")
                                      .arg(utcIso(now.addSecs(-3600)))));
    readerLoans = circulation.listLoans(readerA);
    QVERIFY(loanById(readerLoans, 1)->isOverdue);
    QCOMPARE(loanById(readerLoans, 1)->overdueDays, 1);
    auto overdue = circulation.listOverdueLoans(admin);
    QVERIFY(overdue.ok());
    QVERIFY(containsLoanId(overdue, 1));

    QVERIFY(executeSql(database, QStringLiteral("UPDATE loans SET due_at = '%1' WHERE id = 2")
                                      .arg(utcIso(now.addSecs(-3 * 86400 - 3600)))));
    auto allLoans = circulation.listLoans(admin);
    QVERIFY(allLoans.ok());
    QVERIFY(loanById(allLoans, 2)->isOverdue);
    QCOMPARE(loanById(allLoans, 2)->overdueDays, 4);
    overdue = circulation.listOverdueLoans(admin);
    QVERIFY(containsLoanId(overdue, 2));

    const auto returned = circulation.returnBook(readerB, 2);
    QVERIFY2(returned.ok(), qPrintable(returned.message));
    const auto readerLoansAfter = circulation.listLoans(readerB);
    const LoanRecord *returnedRecord = loanById(readerLoansAfter, 2);
    QVERIFY(returnedRecord && returnedRecord->isReturned());
    QVERIFY(!returnedRecord->isOverdue);
    QCOMPARE(returnedRecord->overdueDays, 0);
    QVERIFY(returnedRecord->returnOperatorName.isEmpty());
    QVERIFY(!containsLoanId(circulation.listOverdueLoans(admin), 2));
    const auto statistics = circulation.getStatistics(admin);
    QVERIFY2(statistics.ok(), qPrintable(statistics.message));
    QCOMPARE(statistics.statistics.overdueCount, 1);
    QCOMPARE(statistics.statistics.outstandingCount, 1);

    QVERIFY(executeSql(database, QStringLiteral(
        "UPDATE loans SET due_at = NULL, "
        "borrowed_at = strftime('%Y-%m-%dT%H:%M:%SZ', 'now', '-32 days') WHERE id = 1")));
    readerLoans = circulation.listLoans(readerA);
    const LoanRecord *legacy = loanById(readerLoans, 1);
    QVERIFY(legacy);
    QVERIFY(!legacy->dueAt.isEmpty());
    QVERIFY(legacy->isOverdue);
    QVERIFY(legacy->overdueDays >= 2 && legacy->overdueDays <= 3);
    QVERIFY(containsLoanId(circulation.listOverdueLoans(admin), 1));
}

void TestCirculationDueStatistics::legacyDatabaseMigrationBackfillsDueDate()
{
    const QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("legacy.sqlite"));
    {
        const QString connection = QStringLiteral("legacy_seed_connection");
        {
            QSqlDatabase legacy = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
            legacy.setDatabaseName(path);
            QVERIFY2(legacy.open(), qPrintable(legacy.lastError().text()));
            const QStringList statements = {
                QStringLiteral("CREATE TABLE books (id INTEGER PRIMARY KEY, code TEXT NOT NULL UNIQUE, "
                               "title TEXT NOT NULL, author TEXT NOT NULL, total_count INTEGER NOT NULL, "
                               "available_count INTEGER NOT NULL, is_active INTEGER NOT NULL DEFAULT 1)"),
                QStringLiteral("CREATE TABLE users (id INTEGER PRIMARY KEY, username TEXT NOT NULL UNIQUE, "
                               "display_name TEXT NOT NULL, password_hash TEXT NOT NULL, role TEXT NOT NULL, "
                               "is_active INTEGER NOT NULL DEFAULT 1)"),
                QStringLiteral("CREATE TABLE loans (id INTEGER PRIMARY KEY, book_id INTEGER NOT NULL, "
                               "reader_id INTEGER NOT NULL, borrowed_at TEXT NOT NULL, returned_at TEXT)"),
                QStringLiteral("CREATE UNIQUE INDEX loans_one_open_per_reader_book ON loans "
                               "(reader_id, book_id) WHERE returned_at IS NULL"),
                QStringLiteral("INSERT INTO users VALUES "
                               "(1, 'admin', '管理员', 'placeholder', 'admin', 1), "
                               "(2, 'reader', '读者', 'placeholder', 'reader', 1)"),
                QStringLiteral("INSERT INTO books VALUES "
                               "(1, 'OLD-001', '旧书甲', '作者甲', 2, 1, 1), "
                               "(2, 'OLD-002', '旧书乙', '作者乙', 1, 1, 1)"),
                QStringLiteral("INSERT INTO loans VALUES "
                               "(1, 1, 2, '2026-11-01T00:00:00Z', NULL), "
                               "(2, 2, 2, '2026-10-01T00:00:00Z', '2026-10-10T00:00:00Z')"),
            };
            for (const auto &statement : statements) {
                QString error;
                QVERIFY2(executeSql(legacy, statement, &error), qPrintable(error));
            }
            legacy.close();
        }
        QSqlDatabase::removeDatabase(connection);
    }

    QString backupPath;
    {
        LibraryDatabase storage;
        QString error;
        QVERIFY2(storage.open(path, &error), qPrintable(error));
        backupPath = storage.lastBackupPath();
        QVERIFY2(!backupPath.isEmpty() && QFileInfo::exists(backupPath), qPrintable(backupPath));
        {
            const QString connection = QStringLiteral("legacy_backup_check");
            {
                QSqlDatabase backup = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
                backup.setDatabaseName(backupPath);
                QVERIFY2(backup.open(), qPrintable(backup.lastError().text()));
                QCOMPARE(scalarInt(backup, QStringLiteral("SELECT COUNT(*) FROM loans")), 2);
                QCOMPARE(scalarInt(backup, QStringLiteral("SELECT COUNT(*) FROM users")), 2);
                QVERIFY(!tableHasColumn(backup, QStringLiteral("loans"), QStringLiteral("due_at")));
                backup.close();
            }
            QSqlDatabase::removeDatabase(connection);
        }
        const auto database = storage.database();
        for (const QString &column : {QStringLiteral("category_id"), QStringLiteral("isbn"),
                                      QStringLiteral("publisher"), QStringLiteral("publish_year"),
                                      QStringLiteral("location")}) {
            QVERIFY2(tableHasColumn(database, QStringLiteral("books"), column), qPrintable(column));
        }
        for (const QString &column : {QStringLiteral("reader_card_no"), QStringLiteral("department"),
                                      QStringLiteral("contact"), QStringLiteral("reader_type")}) {
            QVERIFY2(tableHasColumn(database, QStringLiteral("users"), column), qPrintable(column));
        }
        for (const QString &column : {QStringLiteral("due_at"), QStringLiteral("operator_id"),
                                      QStringLiteral("return_operator_id"), QStringLiteral("borrowed_by"),
                                      QStringLiteral("returned_by")}) {
            QVERIFY2(tableHasColumn(database, QStringLiteral("loans"), column), qPrintable(column));
        }
        QCOMPARE(scalarInt(database, QStringLiteral("SELECT COUNT(*) FROM categories WHERE id = 1 "
                                                     "AND name = '未分类'")), 1);
        QCOMPARE(scalarInt(database, QStringLiteral("SELECT COUNT(*) FROM books WHERE category_id = 1")), 2);
        QCOMPARE(scalarInt(database, QStringLiteral("SELECT COUNT(*) FROM users WHERE reader_type = '普通读者'")), 2);
        QSqlQuery due(database);
        QVERIFY(due.exec(QStringLiteral(
            "SELECT id, due_at, operator_id, return_operator_id, borrowed_by, returned_by "
            "FROM loans ORDER BY id")));
        QVERIFY(due.next());
        QCOMPARE(due.value(0).toInt(), 1);
        QCOMPARE(due.value(1).toString(), QStringLiteral("2026-12-01T00:00:00Z"));
        QVERIFY(due.value(2).isNull() && due.value(3).isNull());
        QCOMPARE(due.value(4).toInt(), 2);
        QVERIFY(due.value(5).isNull());
        QVERIFY(due.next());
        QCOMPARE(due.value(1).toString(), QStringLiteral("2026-10-31T00:00:00Z"));
        QVERIFY(due.value(2).isNull() && due.value(3).isNull());
        QCOMPARE(due.value(4).toInt(), 2);
        QCOMPARE(due.value(5).toInt(), 2);
        QVERIFY(!due.next());
        QCOMPARE(scalarInt(database, QStringLiteral("SELECT COUNT(*) FROM pragma_integrity_check WHERE integrity_check = 'ok'")), 1);
        QCOMPARE(scalarInt(database, QStringLiteral("SELECT COUNT(*) FROM pragma_foreign_key_check")), 0);
        QCOMPARE(scalarInt(database, QStringLiteral("SELECT COUNT(*) FROM sqlite_master WHERE type = 'index' "
                                                     "AND name = 'loans_due_open'")), 1);

        CirculationService circulation(database);
        const UserSession legacyAdmin{1, QStringLiteral("admin"), UserRole::Admin,
                                      QStringLiteral("管理员")};
        const UserSession legacyReader{2, QStringLiteral("reader"), UserRole::Reader,
                                       QStringLiteral("读者")};
        const auto loans = circulation.listLoans(legacyAdmin);
        QVERIFY2(loans.ok(), qPrintable(loans.message));
        QCOMPARE(loans.loans.size(), 2);
        QVERIFY(loanById(loans, 1)->isOverdue);
        QVERIFY(loanById(loans, 2)->isReturned());
        QVERIFY(!loanById(loans, 2)->isOverdue);

        const auto borrowed = circulation.adminBorrowBook(legacyAdmin, legacyReader.userId, 2);
        QVERIFY2(borrowed.ok(), qPrintable(borrowed.message));
        QCOMPARE(scalarInt(database, QStringLiteral(
            "SELECT COUNT(*) FROM loans WHERE reader_id = 2 AND book_id = 2 AND returned_at IS NULL "
            "AND operator_id = 1 AND due_at IS NOT NULL")), 1);
        const int newLoanId = scalarInt(database, QStringLiteral(
            "SELECT id FROM loans WHERE reader_id = 2 AND book_id = 2 AND returned_at IS NULL"));
        QVERIFY(newLoanId > 0);
        const auto returned = circulation.adminReturnBook(legacyAdmin, newLoanId);
        QVERIFY2(returned.ok(), qPrintable(returned.message));
        QCOMPARE(scalarInt(database, QStringLiteral("SELECT available_count FROM books WHERE id = 2")), 1);
    }

    LibraryDatabase reopened;
    QString error;
    QVERIFY2(reopened.open(path, &error), qPrintable(error));
    QVERIFY(reopened.lastBackupPath().isEmpty());
    const auto database = reopened.database();
    QSqlQuery unchanged(database);
    QVERIFY(unchanged.exec(QStringLiteral(
        "SELECT borrowed_at, due_at FROM loans WHERE id = 1")));
    QVERIFY(unchanged.next());
    QCOMPARE(unchanged.value(0).toString(), QStringLiteral("2026-11-01T00:00:00Z"));
    QCOMPARE(unchanged.value(1).toString(), QStringLiteral("2026-12-01T00:00:00Z"));
    QCOMPARE(scalarInt(database, QStringLiteral("SELECT COUNT(*) FROM loans")), 3);

    // 升级前备份不改写：可以直接作为旧库再次打开迁移，也可以复制回去恢复原始数据。
    const QString restoredPath = directory.filePath(QStringLiteral("restored-from-backup.sqlite"));
    QVERIFY(QFile::copy(backupPath, restoredPath));
    LibraryDatabase restored;
    QVERIFY2(restored.open(restoredPath, &error), qPrintable(error));
    const auto restoredDatabase = restored.database();
    QCOMPARE(scalarInt(restoredDatabase, QStringLiteral("SELECT COUNT(*) FROM loans")), 2);
    QCOMPARE(scalarInt(restoredDatabase, QStringLiteral("SELECT COUNT(*) FROM users WHERE reader_type = '普通读者'")), 2);
    QCOMPARE(scalarInt(restoredDatabase, QStringLiteral(
        "SELECT COUNT(*) FROM loans WHERE id = 1 AND due_at = '2026-12-01T00:00:00Z'")), 1);
}

void TestCirculationDueStatistics::pr18DatabaseMigrationBackfillsOperatorFields()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("pr18.sqlite"));
    const QString connectionName = QStringLiteral("pr18_seed_connection");
    {
        QSqlDatabase legacy = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        legacy.setDatabaseName(path);
        QVERIFY2(legacy.open(), qPrintable(legacy.lastError().text()));
        const QStringList statements = {
            QStringLiteral("CREATE TABLE books (id INTEGER PRIMARY KEY, code TEXT NOT NULL UNIQUE, "
                           "title TEXT NOT NULL, author TEXT NOT NULL, total_count INTEGER NOT NULL, "
                           "available_count INTEGER NOT NULL, is_active INTEGER NOT NULL DEFAULT 1)"),
            QStringLiteral("CREATE TABLE users (id INTEGER PRIMARY KEY, username TEXT NOT NULL UNIQUE, "
                           "display_name TEXT NOT NULL, password_hash TEXT NOT NULL, role TEXT NOT NULL, "
                           "is_active INTEGER NOT NULL DEFAULT 1)"),
            QStringLiteral("CREATE TABLE loans (id INTEGER PRIMARY KEY, book_id INTEGER NOT NULL, "
                           "reader_id INTEGER NOT NULL, borrowed_at TEXT NOT NULL, returned_at TEXT, "
                           "borrowed_by INTEGER REFERENCES users (id) ON DELETE SET NULL, "
                           "returned_by INTEGER REFERENCES users (id) ON DELETE SET NULL)"),
            QStringLiteral("INSERT INTO users VALUES "
                           "(1, 'admin', '管理员', 'placeholder', 'admin', 1), "
                           "(2, 'reader-a', '读者甲', 'placeholder', 'reader', 1), "
                           "(3, 'reader-b', '读者乙', 'placeholder', 'reader', 1)"),
            QStringLiteral("INSERT INTO books VALUES "
                           "(1, 'PR18-001', '图书甲', '作者甲', 2, 1, 1), "
                           "(2, 'PR18-002', '图书乙', '作者乙', 1, 1, 1), "
                           "(3, 'PR18-003', '图书丙', '作者丙', 1, 1, 1)"),
            QStringLiteral("INSERT INTO loans VALUES "
                           "(1, 1, 2, '2026-11-20T00:00:00Z', NULL, 1, NULL), "
                           "(2, 2, 3, '2026-11-10T00:00:00Z', '2026-11-15T00:00:00Z', 3, 1), "
                           "(3, 3, 2, '2026-10-01T00:00:00Z', '2026-10-05T00:00:00Z', 2, 2)"),
        };
        for (const auto &statement : statements) {
            QString error;
            QVERIFY2(executeSql(legacy, statement, &error), qPrintable(error));
        }
        legacy.close();
    }
    QSqlDatabase::removeDatabase(connectionName);

    LibraryDatabase storage;
    QString error;
    QVERIFY2(storage.open(path, &error), qPrintable(error));
    QVERIFY2(!storage.lastBackupPath().isEmpty() && QFileInfo::exists(storage.lastBackupPath()),
             qPrintable(storage.lastBackupPath()));
    const auto database = storage.database();
    for (const QString &column : {QStringLiteral("due_at"), QStringLiteral("operator_id"),
                                  QStringLiteral("return_operator_id"), QStringLiteral("borrowed_by"),
                                  QStringLiteral("returned_by")}) {
        QVERIFY2(tableHasColumn(database, QStringLiteral("loans"), column), qPrintable(column));
    }
    QSqlQuery migrated(database);
    QVERIFY(migrated.exec(QStringLiteral(
        "SELECT id, due_at, operator_id, return_operator_id, borrowed_by, returned_by "
        "FROM loans ORDER BY id")));
    QVERIFY(migrated.next());
    QCOMPARE(migrated.value(0).toInt(), 1);
    QCOMPARE(migrated.value(1).toString(), QStringLiteral("2026-12-20T00:00:00Z"));
    QCOMPARE(migrated.value(2).toInt(), 1);
    QVERIFY(!migrated.value(2).isNull());
    QVERIFY(migrated.value(3).isNull());
    QCOMPARE(migrated.value(4).toInt(), 1);
    QVERIFY(migrated.value(5).isNull());
    QVERIFY(migrated.next());
    QCOMPARE(migrated.value(0).toInt(), 2);
    QCOMPARE(migrated.value(1).toString(), QStringLiteral("2026-12-10T00:00:00Z"));
    QVERIFY(migrated.value(2).isNull());
    QCOMPARE(migrated.value(3).toInt(), 1);
    QVERIFY(!migrated.value(3).isNull());
    QCOMPARE(migrated.value(4).toInt(), 3);
    QCOMPARE(migrated.value(5).toInt(), 1);
    QVERIFY(migrated.next());
    QCOMPARE(migrated.value(0).toInt(), 3);
    QCOMPARE(migrated.value(1).toString(), QStringLiteral("2026-10-31T00:00:00Z"));
    QVERIFY(migrated.value(2).isNull() && migrated.value(3).isNull());
    QCOMPARE(migrated.value(4).toInt(), 2);
    QCOMPARE(migrated.value(5).toInt(), 2);
    QVERIFY(!migrated.next());
    QCOMPARE(scalarInt(database, QStringLiteral(
        "SELECT COUNT(*) FROM pragma_integrity_check WHERE integrity_check = 'ok'")), 1);
    QCOMPARE(scalarInt(database, QStringLiteral("SELECT COUNT(*) FROM pragma_foreign_key_check")), 0);

    CirculationService circulation(database);
    const UserSession legacyAdmin{1, QStringLiteral("admin"), UserRole::Admin,
                                  QStringLiteral("管理员")};
    const auto loans = circulation.listLoans(legacyAdmin);
    QVERIFY2(loans.ok(), qPrintable(loans.message));
    QCOMPARE(loans.loans.size(), 3);
    QCOMPARE(loanById(loans, 1)->operatorName, QStringLiteral("管理员"));
    QCOMPARE(loanById(loans, 2)->returnOperatorName, QStringLiteral("管理员"));
    QVERIFY(loanById(loans, 3)->operatorName.isEmpty());
    QVERIFY(loanById(loans, 3)->returnOperatorName.isEmpty());
}

void TestCirculationDueStatistics::statisticsAggregatesAcrossMonths()
{
    LibraryDatabase storage;
    QString error;
    QVERIFY2(storage.open(QStringLiteral(":memory:"), &error), qPrintable(error));
    const auto database = storage.database();
    QVERIFY(executeSql(database, QStringLiteral(
        "INSERT INTO users (id, username, display_name, password_hash, role, is_active) VALUES "
        "(1, 'admin', '管理员', 'placeholder', 'admin', 1), "
        "(2, 'reader', '读者', 'placeholder', 'reader', 1)")));
    CirculationService circulation(database);
    const UserSession testAdmin{1, QStringLiteral("admin"), UserRole::Admin, QStringLiteral("管理员")};
    const auto empty = circulation.getStatistics(testAdmin);
    QVERIFY2(empty.ok(), qPrintable(empty.message));
    QCOMPARE(empty.statistics.totalBorrowCount, 0);
    QCOMPARE(empty.statistics.outstandingCount, 0);
    QCOMPARE(empty.statistics.overdueCount, 0);
    QVERIFY(empty.statistics.popularBooks.isEmpty());
    QVERIFY(empty.statistics.monthlyTrend.isEmpty());

    for (int id = 1; id <= 7; ++id) {
        QSqlQuery book(database);
        book.prepare(QStringLiteral(
            "INSERT INTO books (id, code, title, author, total_count, available_count, is_active) "
            "VALUES (?, ?, ?, '作者', 2, 1, 1)"));
        book.addBindValue(id);
        book.addBindValue(QStringLiteral("B-%1").arg(id, 2, 10, QLatin1Char('0')));
        book.addBindValue(QStringLiteral("统计图书%1").arg(id));
        QVERIFY2(book.exec(), qPrintable(book.lastError().text()));
    }
    struct SeedLoan { int id; int bookId; const char *borrowed; const char *due; const char *returned; };
    const SeedLoan seed[] = {
        {1, 1, "2026-01-10T08:00:00Z", "2026-02-09T08:00:00Z", "2026-01-15T08:00:00Z"},
        {2, 1, "2026-02-01T08:00:00Z", "2026-03-03T08:00:00Z", nullptr},
        {3, 2, "2026-02-20T08:00:00Z", "2026-03-22T08:00:00Z", "2026-02-25T08:00:00Z"},
        {4, 3, "2026-03-05T08:00:00Z", "2026-04-04T08:00:00Z", nullptr},
        {5, 4, "2026-03-06T08:00:00Z", "2026-04-05T08:00:00Z", "2026-04-01T08:00:00Z"},
        {6, 5, "2026-03-07T08:00:00Z", "2026-04-06T08:00:00Z", nullptr},
        {7, 6, "2026-03-08T08:00:00Z", "2026-04-07T08:00:00Z", nullptr},
        {8, 7, "2026-03-09T08:00:00Z", "2026-04-08T08:00:00Z", nullptr},
    };
    for (const auto &row : seed) {
        QSqlQuery loan(database);
        loan.prepare(QStringLiteral(
            "INSERT INTO loans (id, book_id, reader_id, borrowed_at, due_at, returned_at) "
            "VALUES (?, ?, 2, ?, ?, ?)"));
        loan.addBindValue(row.id);
        loan.addBindValue(row.bookId);
        loan.addBindValue(QString::fromLatin1(row.borrowed));
        loan.addBindValue(QString::fromLatin1(row.due));
        loan.addBindValue(row.returned ? QVariant(QString::fromLatin1(row.returned)) : QVariant());
        QVERIFY2(loan.exec(), qPrintable(loan.lastError().text()));
    }

    const auto result = circulation.getStatistics(testAdmin);
    QVERIFY2(result.ok(), qPrintable(result.message));
    const auto &stats = result.statistics;
    QCOMPARE(stats.totalBorrowCount, 8);
    QCOMPARE(stats.outstandingCount, 5);
    QCOMPARE(stats.overdueCount, 5);
    QCOMPARE(stats.popularBooks.size(), 5);
    const QList<int> expectedBookIds{1, 2, 3, 4, 5};
    const QList<int> expectedCounts{2, 1, 1, 1, 1};
    for (int i = 0; i < 5; ++i) {
        QCOMPARE(stats.popularBooks.at(i).bookId, expectedBookIds.at(i));
        QCOMPARE(stats.popularBooks.at(i).borrowCount, expectedCounts.at(i));
        QCOMPARE(stats.popularBooks.at(i).bookCode,
                 QStringLiteral("B-%1").arg(expectedBookIds.at(i), 2, 10, QLatin1Char('0')));
    }
    QCOMPARE(stats.monthlyTrend.size(), 4);
    const QStringList expectedMonths{QStringLiteral("2026-01"), QStringLiteral("2026-02"),
                                     QStringLiteral("2026-03"), QStringLiteral("2026-04")};
    const QList<int> borrowedCounts{1, 2, 5, 0};
    const QList<int> returnedCounts{1, 1, 0, 1};
    for (int i = 0; i < 4; ++i) {
        QCOMPARE(stats.monthlyTrend.at(i).month, expectedMonths.at(i));
        QCOMPARE(stats.monthlyTrend.at(i).borrowedCount, borrowedCounts.at(i));
        QCOMPARE(stats.monthlyTrend.at(i).returnedCount, returnedCounts.at(i));
    }

    // 新增一笔借阅后总数、未还和排行联动；归还后历史次数不变、未还减少。
    const UserSession testReader{2, QStringLiteral("reader"), UserRole::Reader, QStringLiteral("读者")};
    const auto borrowed = circulation.borrowBook(testReader, 2);
    QVERIFY2(borrowed.ok(), qPrintable(borrowed.message));
    const auto listed = circulation.listLoans(testReader);
    QVERIFY2(listed.ok(), qPrintable(listed.message));
    int newLoanId = 0;
    for (const auto &loan : listed.loans) {
        if (loan.bookId == 2 && !loan.isReturned()) {
            newLoanId = loan.id;
        }
    }
    QVERIFY(newLoanId > 0);
    const auto afterBorrow = circulation.getStatistics(testAdmin);
    QVERIFY2(afterBorrow.ok(), qPrintable(afterBorrow.message));
    const auto &afterBorrowStats = afterBorrow.statistics;
    QCOMPARE(afterBorrowStats.totalBorrowCount, 9);
    QCOMPARE(afterBorrowStats.outstandingCount, 6);
    QCOMPARE(afterBorrowStats.overdueCount, 5);
    QCOMPARE(afterBorrowStats.popularBooks.size(), 5);
    const QList<int> afterBorrowIds{1, 2, 3, 4, 5};
    const QList<int> afterBorrowCounts{2, 2, 1, 1, 1};
    for (int i = 0; i < 5; ++i) {
        QCOMPARE(afterBorrowStats.popularBooks.at(i).bookId, afterBorrowIds.at(i));
        QCOMPARE(afterBorrowStats.popularBooks.at(i).borrowCount, afterBorrowCounts.at(i));
    }
    const QString currentMonth = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM"));
    const auto monthRow = [&](const LibraryStatistics &value, const QString &month) -> const MonthlyLoanStat * {
        for (const auto &row : value.monthlyTrend) {
            if (row.month == month)
                return &row;
        }
        return nullptr;
    };
    const MonthlyLoanStat *borrowMonth = monthRow(afterBorrowStats, currentMonth);
    QVERIFY(borrowMonth);
    QCOMPARE(borrowMonth->borrowedCount, 1);
    QCOMPARE(borrowMonth->returnedCount, 0);

    const auto returned = circulation.returnBook(testReader, newLoanId);
    QVERIFY2(returned.ok(), qPrintable(returned.message));
    const auto afterReturn = circulation.getStatistics(testAdmin);
    QVERIFY2(afterReturn.ok(), qPrintable(afterReturn.message));
    const auto &afterReturnStats = afterReturn.statistics;
    QCOMPARE(afterReturnStats.totalBorrowCount, 9);
    QCOMPARE(afterReturnStats.outstandingCount, 5);
    QCOMPARE(afterReturnStats.overdueCount, 5);
    QCOMPARE(afterReturnStats.popularBooks.at(1).bookId, 2);
    QCOMPARE(afterReturnStats.popularBooks.at(1).borrowCount, 2);
    const MonthlyLoanStat *returnMonth = monthRow(afterReturnStats, currentMonth);
    QVERIFY(returnMonth);
    QCOMPARE(returnMonth->borrowedCount, 1);
    QCOMPARE(returnMonth->returnedCount, 1);

    const UserSession forged{2, QStringLiteral("reader"), UserRole::Admin, {}};
    QCOMPARE(circulation.getStatistics(forged).error, BusinessError::PermissionDenied);
}

QTEST_GUILESS_MAIN(TestCirculationDueStatistics)
#include "tst_circulation_due_statistics.moc"
