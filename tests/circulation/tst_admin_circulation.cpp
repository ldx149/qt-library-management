#include "accounts/password_hasher.h"
#include "app/library_database.h"
#include "catalog/admin_circulation_page.h"
#include "catalog/book_service.h"
#include "circulation/circulation_service.h"

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSqlQuery>
#include <QTableWidget>
#include <QtTest>

namespace {

const UserSession adminSession{1, QStringLiteral("demo-admin"), UserRole::Admin,
                               QStringLiteral("演示管理员")};
const UserSession readerASession{2, QStringLiteral("demo-reader-a"), UserRole::Reader,
                                 QStringLiteral("演示读者甲")};
const UserSession readerBSession{3, QStringLiteral("demo-reader-b"), UserRole::Reader,
                                 QStringLiteral("演示读者乙")};

int bookIdByCode(const QSqlDatabase &database, const QString &code)
{
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT id FROM books WHERE code = ?"));
    query.addBindValue(code);
    if (!query.exec() || !query.next())
        return 0;
    return query.value(0).toInt();
}

int latestLoanId(const QSqlDatabase &database, int readerId)
{
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT MAX(id) FROM loans WHERE reader_id = ? AND returned_at IS NULL"));
    query.addBindValue(readerId);
    if (!query.exec() || !query.next())
        return 0;
    return query.value(0).toInt();
}

} // namespace

class TestAdminCirculation : public QObject {
    Q_OBJECT

private slots:
    void adminCanBorrowAndReturnForReader();
    void readerCannotUseAdminApi();
    void rejectsInvalidTargets();
    void pageBorrowsAndRefreshes();
};

void TestAdminCirculation::adminCanBorrowAndReturnForReader()
{
    LibraryDatabase storage;
    QString error;
    QVERIFY2(storage.open(QStringLiteral(":memory:"), &error), qPrintable(error));
    QVERIFY2(storage.seedDemo(PasswordHasher(1000), &error), qPrintable(error));
    const QSqlDatabase database = storage.database();
    CirculationService circulation(database);

    const int bookId = bookIdByCode(database, QStringLiteral("JINYONG-001"));
    QVERIFY(bookId > 0);

    const OperationResult borrowed = circulation.adminBorrowBook(adminSession, 2, bookId);
    QVERIFY2(borrowed.ok(), qPrintable(borrowed.message));

    QSqlQuery check(database);
    QVERIFY(check.exec(QStringLiteral(
        "SELECT available_count FROM books WHERE id = %1").arg(bookId)));
    QVERIFY(check.next());
    QCOMPARE(check.value(0).toInt(), 15);

    const int loanId = latestLoanId(database, 2);
    QVERIFY(loanId > 0);
    QVERIFY(check.exec(QStringLiteral(
        "SELECT borrowed_by, returned_at FROM loans WHERE id = %1").arg(loanId)));
    QVERIFY(check.next());
    QCOMPARE(check.value(0).toInt(), 1);
    QVERIFY(check.value(1).isNull());

    // 读者端能看到管理员代借的记录
    const LoanListResult readerLoans = circulation.listLoans(readerASession);
    QVERIFY(readerLoans.ok());
    bool found = false;
    for (const LoanRecord &loan : readerLoans.loans) {
        if (loan.id == loanId && !loan.isReturned())
            found = true;
    }
    QVERIFY(found);

    const OperationResult returned = circulation.adminReturnBook(adminSession, loanId);
    QVERIFY2(returned.ok(), qPrintable(returned.message));
    QVERIFY(check.exec(QStringLiteral(
        "SELECT available_count FROM books WHERE id = %1").arg(bookId)));
    QVERIFY(check.next());
    QCOMPARE(check.value(0).toInt(), 16);
    QVERIFY(check.exec(QStringLiteral(
        "SELECT returned_by, returned_at IS NOT NULL FROM loans WHERE id = %1").arg(loanId)));
    QVERIFY(check.next());
    QCOMPARE(check.value(0).toInt(), 1);
    QCOMPARE(check.value(1).toInt(), 1);

    // 重复归还被拒绝
    const OperationResult again = circulation.adminReturnBook(adminSession, loanId);
    QCOMPARE(again.error, BusinessError::AlreadyReturned);
}

void TestAdminCirculation::readerCannotUseAdminApi()
{
    LibraryDatabase storage;
    QString error;
    QVERIFY2(storage.open(QStringLiteral(":memory:"), &error), qPrintable(error));
    QVERIFY2(storage.seedDemo(PasswordHasher(1000), &error), qPrintable(error));
    const QSqlDatabase database = storage.database();
    CirculationService circulation(database);

    const int bookId = bookIdByCode(database, QStringLiteral("JINYONG-002"));
    QVERIFY(bookId > 0);

    const OperationResult borrowAttempt =
        circulation.adminBorrowBook(readerBSession, 2, bookId);
    QCOMPARE(borrowAttempt.error, BusinessError::PermissionDenied);

    const OperationResult returnAttempt = circulation.adminReturnBook(readerBSession, 2);
    QCOMPARE(returnAttempt.error, BusinessError::PermissionDenied);
}

void TestAdminCirculation::rejectsInvalidTargets()
{
    LibraryDatabase storage;
    QString error;
    QVERIFY2(storage.open(QStringLiteral(":memory:"), &error), qPrintable(error));
    QVERIFY2(storage.seedDemo(PasswordHasher(1000), &error), qPrintable(error));
    const QSqlDatabase database = storage.database();
    CirculationService circulation(database);

    const int bookId = bookIdByCode(database, QStringLiteral("JINYONG-003"));
    QVERIFY(bookId > 0);

    // 停用读者
    QCOMPARE(circulation.adminBorrowBook(adminSession, 4, bookId).error,
             BusinessError::AccountDisabled);
    // 目标不是读者
    QCOMPARE(circulation.adminBorrowBook(adminSession, 1, bookId).error,
             BusinessError::PermissionDenied);
    // 不存在的读者
    QCOMPARE(circulation.adminBorrowBook(adminSession, 9999, bookId).error,
             BusinessError::NotFound);
    // 不存在的图书
    QCOMPARE(circulation.adminBorrowBook(adminSession, 2, 9999).error,
             BusinessError::NotFound);
    // 下架图书
    const int inactiveBookId = bookIdByCode(database, QStringLiteral("DEMO-003"));
    QCOMPARE(circulation.adminBorrowBook(adminSession, 2, inactiveBookId).error,
             BusinessError::BookInactive);

    // 同一读者重复在借
    QVERIFY(circulation.adminBorrowBook(adminSession, 2, bookId).ok());
    QCOMPARE(circulation.adminBorrowBook(adminSession, 2, bookId).error,
             BusinessError::DuplicateLoan);
}

void TestAdminCirculation::pageBorrowsAndRefreshes()
{
    LibraryDatabase storage;
    QString error;
    QVERIFY2(storage.open(QStringLiteral(":memory:"), &error), qPrintable(error));
    QVERIFY2(storage.seedDemo(PasswordHasher(1000), &error), qPrintable(error));
    const QSqlDatabase database = storage.database();
    CatalogService catalog(database);
    CirculationService circulation(database);

    const AdminCirculationPage::ReaderProvider provider = []() {
        return QVector<ReaderChoice>{
            {2, QStringLiteral("demo-reader-a"), QStringLiteral("演示读者甲"), true},
            {3, QStringLiteral("demo-reader-b"), QStringLiteral("演示读者乙"), true},
            {4, QStringLiteral("demo-reader-disabled"), QStringLiteral("已停用演示读者"), false},
        };
    };

    AdminCirculationPage page(&catalog, &circulation, adminSession, provider);
    page.resize(1100, 800);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));

    auto *readerCombo = page.findChild<QComboBox *>(QStringLiteral("readerCombo"));
    auto *keyword = page.findChild<QLineEdit *>(QStringLiteral("bookKeywordEdit"));
    auto *searchButton = page.findChild<QPushButton *>(QStringLiteral("searchBooksButton"));
    auto *bookTable = page.findChild<QTableWidget *>(QStringLiteral("borrowBookTable"));
    auto *loanTable = page.findChild<QTableWidget *>(QStringLiteral("openLoanTable"));
    auto *borrowButton = page.findChild<QPushButton *>(QStringLiteral("borrowButton"));
    auto *status = page.findChild<QLabel *>(QStringLiteral("circulationStatusLabel"));
    QVERIFY(readerCombo && keyword && searchButton && bookTable && loanTable && borrowButton
            && status);

    // 只列出启用读者
    QCOMPARE(readerCombo->count(), 2);
    readerCombo->setCurrentIndex(1); // demo-reader-b (已有 1 笔未还)

    keyword->setText(QStringLiteral("JINYONG-004"));
    searchButton->click();
    QCOMPARE(bookTable->rowCount(), 1);
    QCOMPARE(bookTable->item(0, 3)->text(), QStringLiteral("16"));
    QCOMPARE(loanTable->rowCount(), 1); // demo-reader-b 初始未还 1 笔

    bookTable->selectRow(0);
    QVERIFY(borrowButton->isEnabled());
    borrowButton->click();

    QCOMPARE(bookTable->item(0, 3)->text(), QStringLiteral("15"));
    QCOMPARE(loanTable->rowCount(), 2);
    QVERIFY2(status->text().contains(QStringLiteral("借出")), qPrintable(status->text()));
}

QTEST_MAIN(TestAdminCirculation)
#include "tst_admin_circulation.moc"
