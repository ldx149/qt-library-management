#include "accounts/password_hasher.h"
#include "app/library_database.h"
#include "catalog/book_service.h"
#include "circulation/circulation_service.h"

#include <QStringList>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>

namespace {
const UserSession admin{1, QStringLiteral("demo-admin"), UserRole::Admin, {}};
const UserSession reader{3, QStringLiteral("demo-reader-b"), UserRole::Reader, {}};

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

QTEST_GUILESS_MAIN(TestDemoCatalog)
#include "tst_demo_catalog.moc"
