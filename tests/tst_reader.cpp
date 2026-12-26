// 读者端验收测试（2 号模块）
//
// 覆盖两层的两个关注点：
//   1) 服务层：ReaderServiceAdapter 把 1 号 CatalogService / 3 号 CirculationService
//      的错误码映射到 lib::ErrorCode 是否正确 —— 决定界面拿到的是哪种失败；
//   2) 界面层：SearchBookPage / MyLoansPage 的提示、按钮状态、两页刷新是否同步。
//
// 数据：每个用例都用 LibraryDatabase::seedDemo 起一个全新的临时库，
// 演示书目见 db/demo-data.sql（DEMO-001 可借 1、DEMO-002 可借 0、DEMO-003 已下架）。
// 中英文双语检索用用例内自建书目验证，不依赖千册演示数据是否已合入。

#include "accounts/password_hasher.h"
#include "app/library_database.h"
#include "app/reader_service_adapter.h"
#include "catalog/book_service.h"
#include "circulation/circulation_service.h"
#include "reader/booktablemodel.h"
#include "reader/loantablemodel.h"
#include "reader/myloanspage.h"
#include "reader/searchbookpage.h"
#include "reader/uinotifier.h"

#include <QDir>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSqlQuery>
#include <QTableView>
#include <QtTest>

#include <memory>

namespace {

// db/demo-data.sql 里的固定演示读者账号
constexpr int kReaderAId = 2;
constexpr int kReaderBId = 3;

lib::UserSession makeReader(int userId, const QString &username, const QString &displayName)
{
    lib::UserSession session;
    session.userId = userId;
    session.username = username;
    session.displayName = displayName;
    session.role = lib::Role::Reader;
    return session;
}

lib::UserSession readerA()
{
    return makeReader(kReaderAId, QStringLiteral("25334044"), QStringLiteral("洪祥"));
}

lib::UserSession readerB()
{
    return makeReader(kReaderBId, QStringLiteral("25334063"), QStringLiteral("梁健飞"));
}

QPushButton *buttonWithText(QWidget &widget, const QString &text)
{
    for (auto *button : widget.findChildren<QPushButton *>()) {
        if (button->text() == text)
            return button;
    }
    return nullptr;
}

int rowForCode(const QAbstractItemModel &model, int codeColumn, const QString &code)
{
    for (int row = 0; row < model.rowCount(); ++row) {
        if (model.index(row, codeColumn).data().toString() == code)
            return row;
    }
    return -1;
}

bool modelContainsText(const QWidget &widget, const QString &text)
{
    for (const auto *label : widget.findChildren<QLabel *>()) {
        if (label->text().contains(text))
            return true;
    }
    return false;
}

} // namespace

class TestReader : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    // ---- 服务层：检索 ----
    void searchesChineseTitleAndAuthor();
    void searchesEnglishTitleAndAuthorIgnoringCase();
    void searchesByCodeIgnoringCase();
    void emptyResultIsOk();
    void hidesInactiveBooks();

    // ---- 服务层：借还异常 ----
    void borrowRejectsNoStock();
    void borrowRejectsDuplicateBorrow();
    void borrowRejectsInactiveBook();
    void returnRejectsAlreadyReturned();
    void returnRejectsForeignLoan();
    void disabledReaderIsRejected();
    void invalidSessionIsRejected();

    // ---- 界面层 ----
    void defaultBrowseShowsActiveBooksByPage();
    void searchSupportsCategoryAvailabilityAndPaging();
    void noStockRowDisablesBorrowButton();
    void borrowRefreshesBothPages();
    void returnUpdatesStatusAndRestoresStock();
    void failureIsReportedAndStockStillRefreshes();
    void loanTermsSummaryAndOverdueFilter();

private:
    int insertBook(const QString &code, const QString &title, const QString &author,
                   int total, int available, bool active = true);
    bool forceAvailableCount(int bookId, int available);
    int firstLoanIdFor(const QString &bookCode);

    QString workRoot() const;
    QString m_databasePath;
    int m_counter = 0;
    std::unique_ptr<LibraryDatabase> m_storage;
    std::unique_ptr<CatalogService> m_catalog;
    std::unique_ptr<CirculationService> m_circulation;
    std::unique_ptr<ReaderServiceAdapter> m_adapter;
    QStringList m_reported;
};

QString TestReader::workRoot() const
{
    // 与 1 号的测试保持一致：库文件放在构建目录下的 .test-work，
    // 不用系统临时目录（部分受限环境会限制在临时目录里新建文件）。
    const QString root = QDir::currentPath() + QStringLiteral("/.test-work/reader");
    QDir().mkpath(root);
    return root;
}

void TestReader::init()
{
    m_databasePath = QStringLiteral("%1/reader_%2.sqlite").arg(workRoot()).arg(++m_counter);
    QFile::remove(m_databasePath);
    QFile::remove(m_databasePath + QStringLiteral("-journal"));

    m_storage = std::make_unique<LibraryDatabase>();
    QString error;
    QVERIFY2(m_storage->open(m_databasePath, &error), qPrintable(error));

    const PasswordHasher hasher(1000);
    QVERIFY2(m_storage->seedDemo(hasher, &error), qPrintable(error));

    m_catalog = std::make_unique<CatalogService>(m_storage->database());
    m_circulation = std::make_unique<CirculationService>(m_storage->database());
    m_adapter = std::make_unique<ReaderServiceAdapter>(*m_catalog, *m_circulation);

    // 失败提示改成记录，避免模态弹窗卡住测试
    m_reported.clear();
    readerui::setFailureHandler([this](QWidget *, const QString &title, const QString &message) {
        m_reported.append(title + QStringLiteral("｜") + message);
    });
}

void TestReader::cleanup()
{
    readerui::setFailureHandler(readerui::FailureHandler());
    m_adapter.reset();
    m_circulation.reset();
    m_catalog.reset();
    m_storage.reset();
    QFile::remove(m_databasePath);
    QFile::remove(m_databasePath + QStringLiteral("-journal"));
    QFile::remove(m_databasePath + QStringLiteral("-wal"));
}

int TestReader::insertBook(const QString &code, const QString &title, const QString &author,
                           int total, int available, bool active)
{
    QSqlQuery query(m_storage->database());
    query.prepare(QStringLiteral(
        "INSERT INTO books (code, title, author, total_count, available_count, is_active) "
        "VALUES (?, ?, ?, ?, ?, ?)"));
    query.addBindValue(code);
    query.addBindValue(title);
    query.addBindValue(author);
    query.addBindValue(total);
    query.addBindValue(available);
    query.addBindValue(active ? 1 : 0);
    if (!query.exec())
        return 0;
    return query.lastInsertId().toInt();
}

bool TestReader::forceAvailableCount(int bookId, int available)
{
    QSqlQuery query(m_storage->database());
    query.prepare(QStringLiteral("UPDATE books SET available_count = ? WHERE id = ?"));
    query.addBindValue(available);
    query.addBindValue(bookId);
    return query.exec();
}

int TestReader::firstLoanIdFor(const QString &bookCode)
{
    const auto loans = m_adapter->listLoans(readerA());
    if (!loans.ok)
        return 0;
    for (const lib::LoanInfo &loan : loans.value) {
        if (loan.bookCode == bookCode && !loan.isReturned())
            return loan.id;
    }
    return 0;
}

// ---------------- 服务层：检索 ----------------

void TestReader::searchesChineseTitleAndAuthor()
{
    const auto byTitle = m_adapter->searchBooks(readerA(), QStringLiteral("星港"));
    QVERIFY2(byTitle.ok, qPrintable(byTitle.message));
    QCOMPARE(byTitle.value.size(), 1);
    QCOMPARE(byTitle.value.first().code, QStringLiteral("DEMO-001"));
    QCOMPARE(byTitle.value.first().totalCount, 2);
    QCOMPARE(byTitle.value.first().availableCount, 1);
    QCOMPARE(byTitle.value.first().categoryName, QStringLiteral("科幻文学"));

    const auto byAuthor = m_adapter->searchBooks(readerA(), QStringLiteral("顾小舟"));
    QVERIFY2(byAuthor.ok, qPrintable(byAuthor.message));
    QCOMPARE(byAuthor.value.size(), 1);
    QCOMPARE(byAuthor.value.first().code, QStringLiteral("DEMO-001"));
}

void TestReader::searchesEnglishTitleAndAuthorIgnoringCase()
{
    // 书名与作者都使用演示库里不存在的唯一值，避免与千册演示数据中的
    // 《老人与海（The Old Man and the Sea）》/ Ernest Hemingway 撞车。
    QVERIFY(insertBook(QStringLiteral("ENG-001"), QStringLiteral("The Quiet Orchard"),
                       QStringLiteral("Mirabel Thornton"), 1, 1) > 0);

    const auto byTitle = m_adapter->searchBooks(readerA(), QStringLiteral("Quiet Orchard"));
    QVERIFY2(byTitle.ok, qPrintable(byTitle.message));
    QCOMPARE(byTitle.value.size(), 1);
    QCOMPARE(byTitle.value.first().code, QStringLiteral("ENG-001"));

    const auto byLowerAuthor = m_adapter->searchBooks(readerA(), QStringLiteral("thornton"));
    QVERIFY(byLowerAuthor.ok);
    QCOMPARE(byLowerAuthor.value.size(), 1);
    QCOMPARE(byLowerAuthor.value.first().code, QStringLiteral("ENG-001"));

    const auto byUpperAuthor = m_adapter->searchBooks(readerA(), QStringLiteral("THORNTON"));
    QVERIFY(byUpperAuthor.ok);
    QCOMPARE(byUpperAuthor.value.size(), 1);
    QCOMPARE(byUpperAuthor.value.first().code, QStringLiteral("ENG-001"));
}

void TestReader::searchesByCodeIgnoringCase()
{
    const auto upper = m_adapter->searchBooks(readerA(), QStringLiteral("DEMO-001"));
    QVERIFY2(upper.ok, qPrintable(upper.message));
    QCOMPARE(upper.value.size(), 1);

    const auto lower = m_adapter->searchBooks(readerA(), QStringLiteral("demo-001"));
    QCOMPARE(lower.value.size(), 1);
    QCOMPARE(lower.value.first().code, QStringLiteral("DEMO-001"));
}

void TestReader::emptyResultIsOk()
{
    const auto result = m_adapter->searchBooks(readerA(), QStringLiteral("这本书不存在xyz"));
    QVERIFY2(result.ok, qPrintable(result.message));
    QVERIFY(result.value.isEmpty());
}

void TestReader::hidesInactiveBooks()
{
    // DEMO-003 旧城书房 is_active = 0
    const auto byTitle = m_adapter->searchBooks(readerA(), QStringLiteral("旧城"));
    QVERIFY2(byTitle.ok, qPrintable(byTitle.message));
    QVERIFY(byTitle.value.isEmpty());

    // 含千册演示数据后，在架书目 = DEMO-001、DEMO-002 + 新增 65 种 = 67 种。
    // 从同一测试库独立查在架计数，并保留对已知在架代码和下限的独立验证。
    QSqlQuery countQuery(m_storage->database());
    QVERIFY(countQuery.exec(QStringLiteral("SELECT COUNT(*) FROM books WHERE is_active = 1")));
    QVERIFY(countQuery.next());
    const int activeCount = countQuery.value(0).toInt();
    QVERIFY2(activeCount >= 67, "演示库应至少有 67 种在架书目（含千册双语演示数据）");

    const auto all = m_adapter->searchBooks(readerA(), QString());
    QVERIFY(all.ok);
    QCOMPARE(all.value.size(), activeCount);

    bool hasDemo1 = false;
    bool hasDemo2 = false;
    for (const lib::BookInfo &book : all.value) {
        QVERIFY(book.isActive);
        QVERIFY(book.code != QStringLiteral("DEMO-003"));
        if (book.code == QStringLiteral("DEMO-001"))
            hasDemo1 = true;
        if (book.code == QStringLiteral("DEMO-002"))
            hasDemo2 = true;
    }
    QVERIFY(hasDemo1);
    QVERIFY(hasDemo2);
}

// ---------------- 服务层：借还异常 ----------------

void TestReader::borrowRejectsNoStock()
{
    // DEMO-002 可借 0
    const auto result = m_adapter->borrowBook(readerA(), 2);
    QVERIFY(!result.ok);
    QCOMPARE(result.code, lib::ErrorCode::NoStock);
    QVERIFY(!result.message.isEmpty());
}

void TestReader::borrowRejectsDuplicateBorrow()
{
    // 读者甲已借 DEMO-001 未归还（loans.id = 1）
    const auto result = m_adapter->borrowBook(readerA(), 1);
    QVERIFY(!result.ok);
    QCOMPARE(result.code, lib::ErrorCode::AlreadyBorrowed);
}

void TestReader::borrowRejectsInactiveBook()
{
    // DEMO-003 已下架
    const auto result = m_adapter->borrowBook(readerA(), 3);
    QVERIFY(!result.ok);
    QVERIFY(result.code == lib::ErrorCode::BookInactive
            || result.code == lib::ErrorCode::NotFound);
}

void TestReader::returnRejectsAlreadyReturned()
{
    const int bookId = insertBook(QStringLiteral("RTN-001"), QStringLiteral("归还两次"),
                                  QStringLiteral("作者"), 1, 1);
    QVERIFY(bookId > 0);
    QVERIFY(m_adapter->borrowBook(readerA(), bookId).ok);

    const int loanId = firstLoanIdFor(QStringLiteral("RTN-001"));
    QVERIFY(loanId > 0);

    QVERIFY(m_adapter->returnBook(readerA(), loanId).ok);
    const auto second = m_adapter->returnBook(readerA(), loanId);
    QVERIFY(!second.ok);
    QCOMPARE(second.code, lib::ErrorCode::AlreadyReturned);
}

void TestReader::returnRejectsForeignLoan()
{
    // loans.id = 2 属于读者乙（DEMO-002，未归还）
    const auto result = m_adapter->returnBook(readerA(), 2);
    QVERIFY(!result.ok);
    QCOMPARE(result.code, lib::ErrorCode::NotOwner);
}

void TestReader::disabledReaderIsRejected()
{
    // 演示库不再预置停用账号；单独插入一个停用读者，继续覆盖服务层拦截。
    QSqlQuery insert(m_storage->database());
    QVERIFY(insert.exec(QStringLiteral(
        "INSERT INTO users (id, username, display_name, password_hash, role, is_active) "
        "VALUES (5, 'disabled-test-reader', '停用测试读者', '!inactive-test!', 'reader', 0)")));
    const auto session =
        makeReader(5, QStringLiteral("disabled-test-reader"), QStringLiteral("停用测试读者"));
    const auto result = m_adapter->borrowBook(session, 1);
    QVERIFY(!result.ok);
    QVERIFY(result.code == lib::ErrorCode::AccountInactive
            || result.code == lib::ErrorCode::NoPermission);
}

void TestReader::invalidSessionIsRejected()
{
    const lib::UserSession empty;

    const auto search = m_adapter->searchBooks(empty, QStringLiteral("星港"));
    QVERIFY(!search.ok);
    QCOMPARE(search.code, lib::ErrorCode::NoPermission);

    const auto borrow = m_adapter->borrowBook(empty, 1);
    QVERIFY(!borrow.ok);
    QCOMPARE(borrow.code, lib::ErrorCode::NoPermission);

    const auto loans = m_adapter->listLoans(empty);
    QVERIFY(!loans.ok);
    QCOMPARE(loans.code, lib::ErrorCode::NoPermission);
}

// ---------------- 界面层 ----------------

void TestReader::defaultBrowseShowsActiveBooksByPage()
{
    SearchBookPage page(m_adapter.get(), readerA());
    auto *table = page.findChild<QTableView *>(QStringLiteral("BookResultTable"));
    auto *status = page.findChild<QLabel *>(QStringLiteral("BookResultStatusLabel"));
    auto *pageLabel = page.findChild<QLabel *>(QStringLiteral("PageIndicatorLabel"));
    auto *next = page.findChild<QPushButton *>(QStringLiteral("NextPageButton"));
    QVERIFY(table && status && pageLabel && next);

    QSqlQuery countQuery(m_storage->database());
    QVERIFY(countQuery.exec(QStringLiteral("SELECT COUNT(*) FROM books WHERE is_active = 1")));
    QVERIFY(countQuery.next());
    const int activeCount = countQuery.value(0).toInt();

    QCOMPARE(table->model()->rowCount(), 10);
    QVERIFY(status->text().contains(QStringLiteral("共 %1 条结果").arg(activeCount)));
    QVERIFY(pageLabel->text().startsWith(QStringLiteral("第 1 / ")));
    QVERIFY(next->isEnabled());
}

void TestReader::searchSupportsCategoryAvailabilityAndPaging()
{
    SearchBookPage page(m_adapter.get(), readerA());
    auto *table = page.findChild<QTableView *>(QStringLiteral("BookResultTable"));
    auto *category = page.findChild<QComboBox *>(QStringLiteral("CategoryFilterCombo"));
    auto *availableOnly = page.findChild<QCheckBox *>(QStringLiteral("AvailableOnlyCheckBox"));
    auto *keyword = page.findChild<QLineEdit *>(QStringLiteral("BookKeywordEdit"));
    auto *searchButton = page.findChild<QPushButton *>(QStringLiteral("BookSearchButton"));
    auto *resetButton = page.findChild<QPushButton *>(QStringLiteral("BookResetButton"));
    auto *status = page.findChild<QLabel *>(QStringLiteral("BookResultStatusLabel"));
    auto *pageLabel = page.findChild<QLabel *>(QStringLiteral("PageIndicatorLabel"));
    auto *next = page.findChild<QPushButton *>(QStringLiteral("NextPageButton"));
    QVERIFY(table && category && availableOnly && keyword && searchButton && resetButton
            && status && pageLabel && next);

    int jinYongIndex = category->findText(QStringLiteral("武侠"));
    QVERIFY(jinYongIndex >= 0);
    category->setCurrentIndex(jinYongIndex);
    QCOMPARE(table->model()->rowCount(), 10);
    QVERIFY(status->text().contains(QStringLiteral("共 15 条结果")));
    QVERIFY(pageLabel->text() == QStringLiteral("第 1 / 2 页"));
    for (int row = 0; row < table->model()->rowCount(); ++row) {
        QCOMPARE(table->model()
                     ->index(row, BookTableModel::ColCategory)
                     .data()
                     .toString(),
                 QStringLiteral("武侠"));
    }
    next->click();
    QCOMPARE(table->model()->rowCount(), 5);
    QVERIFY(pageLabel->text() == QStringLiteral("第 2 / 2 页"));

    resetButton->click();
    QCOMPARE(table->model()->rowCount(), 10);

    int literatureIndex = category->findText(QStringLiteral("文学"));
    QVERIFY(literatureIndex >= 0);
    category->setCurrentIndex(literatureIndex);
    QCOMPARE(table->model()->rowCount(), 1);
    QCOMPARE(table->model()->index(0, BookTableModel::ColCode).data().toString(),
             QStringLiteral("DEMO-002"));
    availableOnly->setChecked(true);
    QCOMPARE(table->model()->rowCount(), 0);
    QVERIFY(status->text().contains(QStringLiteral("没有找到匹配的图书")));

    resetButton->click();
    keyword->setText(QStringLiteral("星港"));
    searchButton->click();
    QCOMPARE(table->model()->rowCount(), 1);
    category->setCurrentIndex(category->findText(QStringLiteral("武侠")));
    QCOMPARE(table->model()->rowCount(), 0);
    category->setCurrentIndex(category->findText(QStringLiteral("科幻文学")));
    QCOMPARE(table->model()->rowCount(), 1);
    QCOMPARE(table->model()->index(0, BookTableModel::ColCode).data().toString(),
             QStringLiteral("DEMO-001"));
}

void TestReader::noStockRowDisablesBorrowButton()
{
    SearchBookPage page(m_adapter.get(), readerA());
    auto *table = page.findChild<QTableView *>();
    auto *borrow = buttonWithText(page, QStringLiteral("借阅选中图书"));
    QVERIFY(table && borrow);

    // DEMO-002 可借 0
    page.search(QStringLiteral("DEMO-002"));
    const int row = rowForCode(*table->model(), BookTableModel::ColCode, QStringLiteral("DEMO-002"));
    QVERIFY(row >= 0);
    QCOMPARE(table->model()->index(row, BookTableModel::ColAvailable).data().toInt(), 0);

    table->selectRow(row);
    QVERIFY(!borrow->isEnabled());
}

void TestReader::borrowRefreshesBothPages()
{
    QVERIFY(insertBook(QStringLiteral("TST-001"), QStringLiteral("联调测试书"),
                       QStringLiteral("测试作者"), 2, 2) > 0);

    SearchBookPage searchPage(m_adapter.get(), readerA());
    MyLoansPage loansPage(m_adapter.get(), readerA());

    // 与 MainWindow::refreshReaderPages 相同：任一页数据变化，两页一起刷新
    const auto refreshAll = [&searchPage, &loansPage] {
        searchPage.reload();
        loansPage.reload();
    };
    connect(&searchPage, &SearchBookPage::libraryDataChanged, &searchPage, refreshAll);
    connect(&loansPage, &MyLoansPage::libraryDataChanged, &loansPage, refreshAll);

    auto *books = searchPage.findChild<QTableView *>();
    auto *loans = loansPage.findChild<QTableView *>();
    auto *borrow = buttonWithText(searchPage, QStringLiteral("借阅选中图书"));
    QVERIFY(books && loans && borrow);

    // 读者甲有 1 条未归还（DEMO-001）和 1 条已归还历史（DEMO-003）。
    QCOMPARE(loans->model()->rowCount(), 2);

    searchPage.search(QStringLiteral("TST-001"));
    const int row = rowForCode(*books->model(), BookTableModel::ColCode, QStringLiteral("TST-001"));
    QVERIFY(row >= 0);
    QCOMPARE(books->model()->index(row, BookTableModel::ColAvailable).data().toInt(), 2);

    books->selectRow(row);
    QVERIFY(borrow->isEnabled());
    borrow->click();

    // 查书页库存 -1，我的借阅多出一条未归还（含历史共 3 条）
    QCOMPARE(books->model()->index(row, BookTableModel::ColAvailable).data().toInt(), 1);
    QCOMPARE(loans->model()->rowCount(), 3);
    const int loanRow = rowForCode(*loans->model(), LoanTableModel::ColCode, QStringLiteral("TST-001"));
    QVERIFY(loanRow >= 0);
    QVERIFY(loans->model()->index(loanRow, LoanTableModel::ColStatus).data().toString()
                .startsWith(QStringLiteral("未归还")));
}

void TestReader::returnUpdatesStatusAndRestoresStock()
{
    QVERIFY(insertBook(QStringLiteral("TST-002"), QStringLiteral("归还测试书"),
                       QStringLiteral("测试作者"), 1, 1) > 0);

    SearchBookPage searchPage(m_adapter.get(), readerA());
    MyLoansPage loansPage(m_adapter.get(), readerA());
    const auto refreshAll = [&searchPage, &loansPage] {
        searchPage.reload();
        loansPage.reload();
    };
    connect(&searchPage, &SearchBookPage::libraryDataChanged, &searchPage, refreshAll);
    connect(&loansPage, &MyLoansPage::libraryDataChanged, &loansPage, refreshAll);

    auto *books = searchPage.findChild<QTableView *>();
    auto *loans = loansPage.findChild<QTableView *>();
    auto *borrow = buttonWithText(searchPage, QStringLiteral("借阅选中图书"));
    auto *returnBook = buttonWithText(loansPage, QStringLiteral("归还选中记录"));
    QVERIFY(books && loans && borrow && returnBook);

    searchPage.search(QStringLiteral("TST-002"));
    const int bookRow = rowForCode(*books->model(), BookTableModel::ColCode, QStringLiteral("TST-002"));
    QVERIFY(bookRow >= 0);
    books->selectRow(bookRow);
    borrow->click();
    QCOMPARE(books->model()->index(bookRow, BookTableModel::ColAvailable).data().toInt(), 0);

    const int loanRow = rowForCode(*loans->model(), LoanTableModel::ColCode, QStringLiteral("TST-002"));
    QVERIFY(loanRow >= 0);
    loans->selectRow(loanRow);
    QVERIFY(returnBook->isEnabled());
    returnBook->click();

    // 归还后期限状态排序会把记录移到已归还区域，需按编号重新定位。
    const int returnedLoanRow =
        rowForCode(*loans->model(), LoanTableModel::ColCode, QStringLiteral("TST-002"));
    QVERIFY(returnedLoanRow >= 0);
    QVERIFY(loans->model()->index(returnedLoanRow, LoanTableModel::ColStatus).data().toString()
                .startsWith(QStringLiteral("已归还")));
    QVERIFY(!returnBook->isEnabled());
    QCOMPARE(books->model()->index(bookRow, BookTableModel::ColAvailable).data().toInt(), 1);
}

void TestReader::failureIsReportedAndStockStillRefreshes()
{
    const int bookId = insertBook(QStringLiteral("TST-003"), QStringLiteral("抢借测试书"),
                                  QStringLiteral("测试作者"), 1, 1);
    QVERIFY(bookId > 0);

    SearchBookPage searchPage(m_adapter.get(), readerA());
    auto *books = searchPage.findChild<QTableView *>();
    auto *borrow = buttonWithText(searchPage, QStringLiteral("借阅选中图书"));
    QVERIFY(books && borrow);

    // 与 MainWindow 一样接线，并额外监听"是否发了刷新信号"
    connect(&searchPage, &SearchBookPage::libraryDataChanged, &searchPage,
            [&searchPage] { searchPage.reload(); });
    QSignalSpy refreshSpy(&searchPage, &SearchBookPage::libraryDataChanged);

    searchPage.search(QStringLiteral("TST-003"));
    const int row = rowForCode(*books->model(), BookTableModel::ColCode, QStringLiteral("TST-003"));
    QVERIFY(row >= 0);
    QCOMPARE(books->model()->index(row, BookTableModel::ColAvailable).data().toInt(), 1);

    // 模拟"最后一册刚被别人借走"：绕过界面直接把库存改 0
    QVERIFY(forceAvailableCount(bookId, 0));

    books->selectRow(row);
    QVERIFY(borrow->isEnabled());
    borrow->click();

    // 提示被捕获（没弹模态框），且文案可读
    QCOMPARE(m_reported.size(), 1);
    QVERIFY(m_reported.first().startsWith(QStringLiteral("借阅失败")));
    QVERIFY(!m_reported.first().isEmpty());

    // 失败也必须发出刷新信号：本地数据旧了，不刷新会反复失败
    QCOMPARE(refreshSpy.count(), 1);

    // 关键行为：失败也要刷新，界面上的可借量必须变成真实值 0，按钮随之禁用
    QCOMPARE(books->model()->index(row, BookTableModel::ColAvailable).data().toInt(), 0);
    QVERIFY(!borrow->isEnabled());
}

void TestReader::loanTermsSummaryAndOverdueFilter()
{
    const int bookId = insertBook(QStringLiteral("TERM-001"), QStringLiteral("超期测试书"),
                                  QStringLiteral("测试作者"), 1, 1);
    QVERIFY(bookId > 0);
    QVERIFY(m_adapter->borrowBook(readerA(), bookId).ok);
    const int overdueLoanId = firstLoanIdFor(QStringLiteral("TERM-001"));
    QVERIFY(overdueLoanId > 0);

    const QDateTime now = QDateTime::currentDateTimeUtc();
    auto updateDue = [this](int loanId,
                            const QDateTime &borrowedAt,
                            const QDateTime &dueAt) {
        QSqlQuery query(m_storage->database());
        query.prepare(QStringLiteral(
            "UPDATE loans SET borrowed_at = ?, due_at = ? WHERE id = ?"));
        query.addBindValue(borrowedAt.toUTC().toString(Qt::ISODate));
        query.addBindValue(dueAt.toUTC().toString(Qt::ISODate));
        query.addBindValue(loanId);
        return query.exec();
    };

    // 固定三条记录：正常在借、确定超期、已归还但原到期日已过。
    QVERIFY(updateDue(1, now.addDays(-5), now.addDays(10)));
    QVERIFY(updateDue(3, now.addDays(-40), now.addDays(-10)));
    QVERIFY(updateDue(overdueLoanId, now.addDays(-40), now.addDays(-5).addSecs(60)));

    MyLoansPage page(m_adapter.get(), readerA());
    auto *table = page.findChild<QTableView *>(QStringLiteral("LoanTable"));
    auto *filter = page.findChild<QComboBox *>(QStringLiteral("LoanFilterCombo"));
    auto *active = page.findChild<QLabel *>(QStringLiteral("ActiveLoanCountLabel"));
    auto *overdue = page.findChild<QLabel *>(QStringLiteral("OverdueLoanCountLabel"));
    auto *total = page.findChild<QLabel *>(QStringLiteral("TotalLoanCountLabel"));
    QVERIFY(table && filter && active && overdue && total);

    QCOMPARE(active->text(), QStringLiteral("当前在借 2"));
    QCOMPARE(overdue->text(), QStringLiteral("当前超期 1"));
    QCOMPARE(total->text(), QStringLiteral("总记录 3"));

    const int overdueRow =
        rowForCode(*table->model(), LoanTableModel::ColCode, QStringLiteral("TERM-001"));
    QVERIFY(overdueRow >= 0);
    const QModelIndex statusIndex = table->model()->index(overdueRow, LoanTableModel::ColStatus);
    const QModelIndex dueIndex = table->model()->index(overdueRow, LoanTableModel::ColDueAt);
    QVERIFY(statusIndex.data().toString().contains(QStringLiteral("已超期")));
    QVERIFY(!dueIndex.data().toString().isEmpty());
    QCOMPARE(statusIndex.data(Qt::ForegroundRole).value<QBrush>().color(),
             QColor(0xB4, 0x23, 0x18));

    // 默认按期限状态排序，超期记录位于已归还记录之前。
    QVERIFY(table->model()->index(0, LoanTableModel::ColStatus).data().toString()
                .contains(QStringLiteral("已超期")));

    filter->setCurrentIndex(filter->findText(QStringLiteral("仅超期")));
    QCOMPARE(table->model()->rowCount(), 1);
    QCOMPARE(table->model()->index(0, LoanTableModel::ColCode).data().toString(),
             QStringLiteral("TERM-001"));

    filter->setCurrentIndex(filter->findText(QStringLiteral("仅未归还")));
    QCOMPARE(table->model()->rowCount(), 2);

    filter->setCurrentIndex(filter->findText(QStringLiteral("仅已归还")));
    QCOMPARE(table->model()->rowCount(), 1);
    QVERIFY(table->model()->index(0, LoanTableModel::ColStatus).data().toString()
                .startsWith(QStringLiteral("已归还")));
}

QTEST_MAIN(TestReader)
#include "tst_reader.moc"
