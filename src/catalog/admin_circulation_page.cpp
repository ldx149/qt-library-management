#include "catalog/admin_circulation_page.h"

#include "catalog/book_service.h"
#include "circulation/circulation_service.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <utility>

namespace {

QTableWidgetItem *readOnlyItem(const QString &text, int alignment = Qt::AlignLeft | Qt::AlignVCenter)
{
    auto *item = new QTableWidgetItem(text);
    item->setTextAlignment(alignment);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    return item;
}

QTableWidget *makeTable(QWidget *parent, const QString &objectName, const QStringList &headers)
{
    auto *table = new QTableWidget(0, headers.size(), parent);
    table->setObjectName(objectName);
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->setVisible(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    return table;
}

} // namespace

AdminCirculationPage::AdminCirculationPage(CatalogService *catalogService,
                                           CirculationService *circulationService,
                                           const UserSession &session,
                                           ReaderProvider readerProvider,
                                           QWidget *parent)
    : QWidget(parent)
    , m_catalogService(catalogService)
    , m_circulationService(circulationService)
    , m_session(session)
    , m_readerProvider(std::move(readerProvider))
{
    setObjectName(QStringLiteral("adminCirculationPage"));

    auto *readerLabel = new QLabel(QStringLiteral("读者"), this);
    m_readerCombo = new QComboBox(this);
    m_readerCombo->setObjectName(QStringLiteral("readerCombo"));
    m_readerCombo->setMinimumWidth(280);
    auto *refreshReadersButton = new QPushButton(QStringLiteral("刷新读者"), this);
    refreshReadersButton->setObjectName(QStringLiteral("refreshReadersButton"));

    auto *readerRow = new QHBoxLayout;
    readerRow->addWidget(readerLabel);
    readerRow->addWidget(m_readerCombo);
    readerRow->addWidget(refreshReadersButton);
    readerRow->addStretch();

    auto *borrowTitle = new QLabel(QStringLiteral("借出办理"), this);
    borrowTitle->setStyleSheet(QStringLiteral("font-weight: bold; color: #222;"));

    m_keyword = new QLineEdit(this);
    m_keyword->setObjectName(QStringLiteral("bookKeywordEdit"));
    m_keyword->setPlaceholderText(QStringLiteral("按书名、作者或图书编号搜索可借图书"));
    m_keyword->setClearButtonEnabled(true);
    auto *searchButton = new QPushButton(QStringLiteral("搜索"), this);
    searchButton->setObjectName(QStringLiteral("searchBooksButton"));

    auto *searchRow = new QHBoxLayout;
    searchRow->addWidget(m_keyword, 1);
    searchRow->addWidget(searchButton);

    m_bookTable = makeTable(this,
                            QStringLiteral("borrowBookTable"),
                            {QStringLiteral("编号"), QStringLiteral("书名"),
                             QStringLiteral("作者"), QStringLiteral("可借")});
    m_bookTable->setMinimumHeight(70);

    m_borrowButton = new QPushButton(QStringLiteral("借出所选图书"), this);
    m_borrowButton->setObjectName(QStringLiteral("borrowButton"));

    auto *borrowButtonRow = new QHBoxLayout;
    borrowButtonRow->addWidget(m_borrowButton);
    borrowButtonRow->addStretch();

    auto *returnTitle = new QLabel(QStringLiteral("归还办理"), this);
    returnTitle->setStyleSheet(QStringLiteral("font-weight: bold; color: #222;"));

    m_allLoans = new QCheckBox(QStringLiteral("显示全部读者的未还记录"), this);
    m_allLoans->setObjectName(QStringLiteral("allLoansCheck"));

    m_loanTable = makeTable(this,
                            QStringLiteral("openLoanTable"),
                            {QStringLiteral("记录号"), QStringLiteral("图书编号"),
                             QStringLiteral("书名"), QStringLiteral("读者"),
                             QStringLiteral("借出时间")});
    m_loanTable->setMinimumHeight(60);

    m_returnButton = new QPushButton(QStringLiteral("归还所选记录"), this);
    m_returnButton->setObjectName(QStringLiteral("returnButton"));

    auto *returnButtonRow = new QHBoxLayout;
    returnButtonRow->addWidget(m_returnButton);
    returnButtonRow->addStretch();

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("circulationStatusLabel"));
    m_status->setWordWrap(true);
    m_status->setStyleSheet(QStringLiteral("color: #555;"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addLayout(readerRow);
    layout->addWidget(borrowTitle);
    layout->addLayout(searchRow);
    layout->addWidget(m_bookTable, 2);
    layout->addLayout(borrowButtonRow);
    layout->addWidget(returnTitle);
    layout->addWidget(m_allLoans);
    layout->addWidget(m_loanTable, 1);
    layout->addLayout(returnButtonRow);
    layout->addWidget(m_status);

    connect(refreshReadersButton, &QPushButton::clicked, this, &AdminCirculationPage::reloadReaders);
    connect(searchButton, &QPushButton::clicked, this, &AdminCirculationPage::refreshBooks);
    connect(m_keyword, &QLineEdit::returnPressed, this, &AdminCirculationPage::refreshBooks);
    connect(m_readerCombo, &QComboBox::currentIndexChanged, this,
            &AdminCirculationPage::onReaderChanged);
    connect(m_allLoans, &QCheckBox::toggled, this, &AdminCirculationPage::refreshLoans);
    connect(m_borrowButton, &QPushButton::clicked, this, &AdminCirculationPage::onBorrow);
    connect(m_returnButton, &QPushButton::clicked, this, &AdminCirculationPage::onReturn);
    connect(m_bookTable, &QTableWidget::itemSelectionChanged, this,
            &AdminCirculationPage::onSelectionChanged);
    connect(m_loanTable, &QTableWidget::itemSelectionChanged, this,
            &AdminCirculationPage::onSelectionChanged);

    refresh();
}

void AdminCirculationPage::refresh()
{
    reloadReaders();
    refreshBooks();
    refreshLoans();
}

void AdminCirculationPage::reloadReaders()
{
    const int previous = selectedReaderId();
    m_readerCombo->blockSignals(true);
    m_readerCombo->clear();

    int restoreIndex = -1;
    if (m_readerProvider) {
        for (const ReaderChoice &reader : m_readerProvider()) {
            if (!reader.isActive)
                continue; // 停用读者不可办理借阅
            m_readerCombo->addItem(
                QStringLiteral("%1（%2）").arg(reader.displayName, reader.username), reader.id);
            if (reader.id == previous)
                restoreIndex = m_readerCombo->count() - 1;
        }
    }
    if (m_readerCombo->count() == 0)
        m_readerCombo->addItem(QStringLiteral("（暂无可用读者）"), 0);
    if (restoreIndex >= 0)
        m_readerCombo->setCurrentIndex(restoreIndex);

    m_readerCombo->blockSignals(false);
    onSelectionChanged();
}

void AdminCirculationPage::refreshBooks()
{
    if (!m_catalogService)
        return;

    const BookListResult result =
        m_catalogService->searchBooks(m_session, m_keyword->text(), false);
    if (!result.ok()) {
        m_bookTable->setRowCount(0);
        m_status->setStyleSheet(QStringLiteral("color: #c62828;"));
        m_status->setText(result.message);
        onSelectionChanged();
        return;
    }

    m_bookTable->setRowCount(result.books.size());
    for (int row = 0; row < result.books.size(); ++row) {
        const BookRecord &book = result.books.at(row);
        auto *codeItem = readOnlyItem(book.code);
        codeItem->setData(Qt::UserRole, book.id);
        codeItem->setToolTip(book.code);
        m_bookTable->setItem(row, 0, codeItem);

        auto *titleItem = readOnlyItem(book.title);
        titleItem->setToolTip(book.title);
        m_bookTable->setItem(row, 1, titleItem);

        auto *authorItem = readOnlyItem(book.author);
        authorItem->setToolTip(book.author);
        m_bookTable->setItem(row, 2, authorItem);

        auto *availableItem = readOnlyItem(QString::number(book.availableCount), Qt::AlignCenter);
        if (book.availableCount == 0)
            availableItem->setForeground(QColor(QStringLiteral("#c62828")));
        m_bookTable->setItem(row, 3, availableItem);
    }
    onSelectionChanged();
}

void AdminCirculationPage::refreshLoans()
{
    if (!m_circulationService)
        return;

    const LoanListResult result = m_circulationService->listLoans(m_session);
    m_loans.clear();
    if (!result.ok()) {
        m_loanTable->setRowCount(0);
        m_status->setStyleSheet(QStringLiteral("color: #c62828;"));
        m_status->setText(result.message);
        onSelectionChanged();
        return;
    }

    const int readerId = selectedReaderId();
    const bool allReaders = m_allLoans->isChecked();
    for (const LoanRecord &loan : result.loans) {
        if (loan.isReturned())
            continue;
        if (!allReaders && loan.readerId != readerId)
            continue;
        m_loans.append(loan);
    }

    m_loanTable->setRowCount(m_loans.size());
    for (int row = 0; row < m_loans.size(); ++row) {
        const LoanRecord &loan = m_loans.at(row);
        auto *idItem = readOnlyItem(QString::number(loan.id), Qt::AlignCenter);
        idItem->setData(Qt::UserRole, loan.id);
        m_loanTable->setItem(row, 0, idItem);
        m_loanTable->setItem(row, 1, readOnlyItem(loan.bookCode));
        m_loanTable->setItem(row, 2, readOnlyItem(loan.bookTitle));
        m_loanTable->setItem(row, 3, readOnlyItem(loan.readerName));
        m_loanTable->setItem(row, 4, readOnlyItem(loan.borrowedAt));
    }
    onSelectionChanged();
}

void AdminCirculationPage::onReaderChanged()
{
    refreshLoans();
}

void AdminCirculationPage::onSelectionChanged()
{
    m_borrowButton->setEnabled(selectedReaderId() > 0 && selectedBookId() > 0);
    m_returnButton->setEnabled(selectedLoanId() > 0);
}

int AdminCirculationPage::selectedReaderId() const
{
    return m_readerCombo ? m_readerCombo->currentData().toInt() : 0;
}

int AdminCirculationPage::selectedBookId() const
{
    if (!m_bookTable)
        return 0;
    const QList<QTableWidgetItem *> selected = m_bookTable->selectedItems();
    if (selected.isEmpty())
        return 0;
    const QTableWidgetItem *codeItem = m_bookTable->item(selected.first()->row(), 0);
    return codeItem ? codeItem->data(Qt::UserRole).toInt() : 0;
}

int AdminCirculationPage::selectedLoanId() const
{
    if (!m_loanTable)
        return 0;
    const QList<QTableWidgetItem *> selected = m_loanTable->selectedItems();
    if (selected.isEmpty())
        return 0;
    const QTableWidgetItem *idItem = m_loanTable->item(selected.first()->row(), 0);
    return idItem ? idItem->data(Qt::UserRole).toInt() : 0;
}

void AdminCirculationPage::onBorrow()
{
    const int readerId = selectedReaderId();
    const int bookId = selectedBookId();
    if (readerId <= 0 || bookId <= 0) {
        showFailure(QStringLiteral("无法办理"), QStringLiteral("请先选择读者和要借出的图书"));
        return;
    }

    const OperationResult result =
        m_circulationService->adminBorrowBook(m_session, readerId, bookId);
    if (!result.ok()) {
        showFailure(QStringLiteral("借出失败"), result.message);
        return;
    }

    refreshBooks();
    refreshLoans();
    m_status->setStyleSheet(QStringLiteral("color: #2e7d32;"));
    m_status->setText(QStringLiteral("已办理借出，库存与借阅记录已更新。"));
}

void AdminCirculationPage::onReturn()
{
    const int loanId = selectedLoanId();
    if (loanId <= 0) {
        showFailure(QStringLiteral("无法办理"), QStringLiteral("请先选择要归还的未还记录"));
        return;
    }

    const auto answer = QMessageBox::question(
        this, QStringLiteral("确认归还"), QStringLiteral("确定为所选借阅记录办理归还吗？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    const OperationResult result = m_circulationService->adminReturnBook(m_session, loanId);
    if (!result.ok()) {
        showFailure(QStringLiteral("归还失败"), result.message);
        return;
    }

    refreshBooks();
    refreshLoans();
    m_status->setStyleSheet(QStringLiteral("color: #2e7d32;"));
    m_status->setText(QStringLiteral("已办理归还，库存与借阅记录已更新。"));
}

void AdminCirculationPage::showFailure(const QString &title, const QString &message)
{
    m_status->setStyleSheet(QStringLiteral("color: #c62828;"));
    m_status->setText(message);
    QMessageBox::warning(this, title, message);
}
