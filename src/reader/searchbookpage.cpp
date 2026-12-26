#include "searchbookpage.h"

#include "readerservice.h"
#include "uinotifier.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QTableView>
#include <QVBoxLayout>

#include <algorithm>

namespace {
constexpr int kPageSize = 10;
constexpr int kAllCategoriesIndex = 0;
}

SearchBookPage::SearchBookPage(ReaderService *service, const lib::UserSession &session,
                               QWidget *parent)
    : QWidget(parent)
    , m_service(service)
    , m_session(session)
{
    buildUi();
    loadCategoryOptions();
    reload();
}

void SearchBookPage::buildUi()
{
    m_keywordEdit = new QLineEdit(this);
    m_keywordEdit->setObjectName(QStringLiteral("BookKeywordEdit"));
    m_keywordEdit->setPlaceholderText(
        QStringLiteral("输入书名、作者或图书编号；留空浏览全部在架图书"));
    m_keywordEdit->setClearButtonEnabled(true);

    m_searchButton = new QPushButton(QStringLiteral("搜索"), this);
    m_searchButton->setObjectName(QStringLiteral("BookSearchButton"));
    m_searchButton->setDefault(true);
    m_resetButton = new QPushButton(QStringLiteral("重置"), this);
    m_resetButton->setObjectName(QStringLiteral("BookResetButton"));

    auto *searchRow = new QHBoxLayout;
    searchRow->addWidget(new QLabel(QStringLiteral("关键字："), this));
    searchRow->addWidget(m_keywordEdit, 1);
    searchRow->addWidget(m_searchButton);
    searchRow->addWidget(m_resetButton);

    m_categoryCombo = new QComboBox(this);
    m_categoryCombo->setObjectName(QStringLiteral("CategoryFilterCombo"));
    m_availableOnlyCheck = new QCheckBox(QStringLiteral("仅看可借"), this);
    m_availableOnlyCheck->setObjectName(QStringLiteral("AvailableOnlyCheckBox"));

    auto *filterRow = new QHBoxLayout;
    filterRow->addWidget(new QLabel(QStringLiteral("分类："), this));
    filterRow->addWidget(m_categoryCombo);
    filterRow->addSpacing(12);
    filterRow->addWidget(m_availableOnlyCheck);
    filterRow->addStretch(1);

    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(&m_model);
    m_proxy->setSortRole(Qt::EditRole);

    m_table = new QTableView(this);
    m_table->setObjectName(QStringLiteral("BookResultTable"));
    m_table->setModel(m_proxy);
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(BookTableModel::ColCode, Qt::AscendingOrder);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->setDefaultSectionSize(28);
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setSectionResizeMode(BookTableModel::ColCode,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(BookTableModel::ColTitle,
                                                     QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(BookTableModel::ColAuthor,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(BookTableModel::ColCategory,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(BookTableModel::ColTotal,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(BookTableModel::ColAvailable,
                                                     QHeaderView::ResizeToContents);

    m_borrowButton = new QPushButton(QStringLiteral("借阅选中图书"), this);
    m_borrowButton->setObjectName(QStringLiteral("BorrowSelectedBookButton"));
    m_borrowButton->setEnabled(false);
    m_previousPageButton = new QPushButton(QStringLiteral("上一页"), this);
    m_previousPageButton->setObjectName(QStringLiteral("PreviousPageButton"));
    m_nextPageButton = new QPushButton(QStringLiteral("下一页"), this);
    m_nextPageButton->setObjectName(QStringLiteral("NextPageButton"));
    m_pageLabel = new QLabel(this);
    m_pageLabel->setObjectName(QStringLiteral("PageIndicatorLabel"));

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("BookResultStatusLabel"));
    m_status->setWordWrap(true);

    auto *pageRow = new QHBoxLayout;
    pageRow->addWidget(m_status, 1);
    pageRow->addWidget(m_previousPageButton);
    pageRow->addWidget(m_pageLabel);
    pageRow->addWidget(m_nextPageButton);
    pageRow->addWidget(m_borrowButton);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(searchRow);
    layout->addLayout(filterRow);
    layout->addWidget(m_table, 1);
    layout->addLayout(pageRow);

    connect(m_searchButton, &QPushButton::clicked, this, &SearchBookPage::onSearch);
    connect(m_keywordEdit, &QLineEdit::returnPressed, this, &SearchBookPage::onSearch);
    connect(m_resetButton, &QPushButton::clicked, this, &SearchBookPage::onReset);
    connect(m_borrowButton, &QPushButton::clicked, this, &SearchBookPage::onBorrow);
    connect(m_previousPageButton, &QPushButton::clicked, this,
            &SearchBookPage::onPagePrevious);
    connect(m_nextPageButton, &QPushButton::clicked, this,
            &SearchBookPage::onPageNext);
    connect(m_categoryCombo, &QComboBox::currentIndexChanged, this,
            &SearchBookPage::onFiltersChanged);
    connect(m_availableOnlyCheck, &QCheckBox::toggled, this,
            &SearchBookPage::onFiltersChanged);
    connect(m_table->horizontalHeader(), &QHeaderView::sortIndicatorChanged, this,
            &SearchBookPage::onSortChanged);
    connect(m_table, &QTableView::doubleClicked, this, [this](const QModelIndex &) {
        if (m_borrowButton->isEnabled())
            onBorrow();
    });
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &SearchBookPage::updateActionState);
}

void SearchBookPage::loadCategoryOptions()
{
    QString selectedCategory;
    if (m_categoryCombo->currentIndex() > kAllCategoriesIndex)
        selectedCategory = m_categoryCombo->currentText();

    QSet<QString> categories;
    if (m_service) {
        const auto result = m_service->searchBooks(m_session, QString());
        if (result.ok) {
            for (const lib::BookInfo &book : result.value) {
                categories.insert(book.categoryName.trimmed().isEmpty()
                                      ? QStringLiteral("未分类")
                                      : book.categoryName.trimmed());
            }
        }
    }

    QStringList sortedCategories = categories.values();
    std::sort(sortedCategories.begin(), sortedCategories.end(),
              [](const QString &left, const QString &right) {
        return QString::localeAwareCompare(left, right) < 0;
    });

    const QSignalBlocker blocker(m_categoryCombo);
    m_categoryCombo->clear();
    m_categoryCombo->addItem(QStringLiteral("全部分类"), QString());
    for (const QString &category : sortedCategories)
        m_categoryCombo->addItem(category, category);
    const int restored = m_categoryCombo->findText(selectedCategory);
    m_categoryCombo->setCurrentIndex(restored >= 0 ? restored : kAllCategoriesIndex);
}

void SearchBookPage::showStatus(const QString &text)
{
    m_status->setText(text);
}

void SearchBookPage::onSearch()
{
    executeSearch(false);
}

void SearchBookPage::executeSearch(bool preservePage)
{
    if (!m_service) {
        m_sourceBooks.clear();
        applyView();
        return;
    }

    if (!preservePage)
        m_currentPage = 1;

    const QString keyword = m_keywordEdit->text().trimmed();
    const auto result = m_service->searchBooks(m_session, keyword);
    if (!result.ok) {
        m_sourceBooks.clear();
        showStatus(result.message.isEmpty() ? QStringLiteral("查询失败") : result.message);
        applyView();
        return;
    }

    m_sourceBooks = result.value;
    applyView();
}

void SearchBookPage::onFiltersChanged()
{
    m_currentPage = 1;
    applyView();
}

static int compareBooks(const lib::BookInfo &left,
                        const lib::BookInfo &right,
                        int column)
{
    switch (column) {
    case BookTableModel::ColCode:
        return QString::compare(left.code, right.code, Qt::CaseInsensitive);
    case BookTableModel::ColTitle:
        return QString::localeAwareCompare(left.title, right.title);
    case BookTableModel::ColAuthor:
        return QString::localeAwareCompare(left.author, right.author);
    case BookTableModel::ColCategory: {
        const QString leftCategory =
            left.categoryName.isEmpty() ? QStringLiteral("未分类") : left.categoryName;
        const QString rightCategory =
            right.categoryName.isEmpty() ? QStringLiteral("未分类") : right.categoryName;
        return QString::localeAwareCompare(leftCategory, rightCategory);
    }
    case BookTableModel::ColTotal:
        return left.totalCount < right.totalCount ? -1 : (left.totalCount > right.totalCount ? 1 : 0);
    case BookTableModel::ColAvailable:
        return left.availableCount < right.availableCount
            ? -1
            : (left.availableCount > right.availableCount ? 1 : 0);
    default:
        return 0;
    }
}

void SearchBookPage::sortFilteredBooks()
{
    std::stable_sort(m_filteredBooks.begin(), m_filteredBooks.end(),
                     [this](const lib::BookInfo &left, const lib::BookInfo &right) {
        int comparison = compareBooks(left, right, m_sortColumn);
        if (comparison == 0)
            comparison = QString::compare(left.code, right.code, Qt::CaseInsensitive);
        if (m_sortOrder == Qt::DescendingOrder)
            comparison = -comparison;
        return comparison < 0;
    });
}

void SearchBookPage::applyView()
{
    const QString selectedCategory =
        m_categoryCombo->currentIndex() == kAllCategoriesIndex
            ? QString()
            : m_categoryCombo->currentData().toString();
    const bool availableOnly = m_availableOnlyCheck->isChecked();

    m_filteredBooks.clear();
    for (const lib::BookInfo &book : m_sourceBooks) {
        const QString category =
            book.categoryName.isEmpty() ? QStringLiteral("未分类") : book.categoryName;
        if (!selectedCategory.isEmpty() && category != selectedCategory)
            continue;
        if (availableOnly && !book.canBorrow())
            continue;
        m_filteredBooks.append(book);
    }

    sortFilteredBooks();

    const int total = int(m_filteredBooks.size());
    const int pageCount = total == 0 ? 0 : (total + kPageSize - 1) / kPageSize;
    if (pageCount == 0)
        m_currentPage = 1;
    else
        m_currentPage = qBound(1, m_currentPage, pageCount);

    QList<lib::BookInfo> pageBooks;
    if (pageCount > 0) {
        const int first = (m_currentPage - 1) * kPageSize;
        const int last = qMin(first + kPageSize, total);
        for (int index = first; index < last; ++index)
            pageBooks.append(m_filteredBooks.at(index));
    }
    m_model.setBooks(pageBooks);
    m_proxy->sort(m_sortColumn, m_sortOrder);

    int borrowable = 0;
    for (const lib::BookInfo &book : m_filteredBooks) {
        if (book.canBorrow())
            ++borrowable;
    }

    if (total == 0)
        showStatus(QStringLiteral("没有找到匹配的图书"));
    else
        showStatus(QStringLiteral("共 %1 条结果，其中 %2 本可借")
                       .arg(total)
                       .arg(borrowable));

    if (pageCount == 0)
        m_pageLabel->setText(QStringLiteral("第 0 / 0 页"));
    else
        m_pageLabel->setText(QStringLiteral("第 %1 / %2 页")
                                 .arg(m_currentPage)
                                 .arg(pageCount));
    m_previousPageButton->setEnabled(pageCount > 1 && m_currentPage > 1);
    m_nextPageButton->setEnabled(pageCount > 1 && m_currentPage < pageCount);
    updateActionState();
}

void SearchBookPage::onPagePrevious()
{
    if (m_currentPage > 1) {
        --m_currentPage;
        applyView();
    }
}

void SearchBookPage::onPageNext()
{
    ++m_currentPage;
    applyView();
}

void SearchBookPage::onSortChanged(int column, Qt::SortOrder order)
{
    if (column < 0 || column >= BookTableModel::ColumnCount)
        return;
    m_sortColumn = column;
    m_sortOrder = order;
    applyView();
}

void SearchBookPage::onReset()
{
    {
        const QSignalBlocker keywordBlocker(m_keywordEdit);
        const QSignalBlocker categoryBlocker(m_categoryCombo);
        const QSignalBlocker availableBlocker(m_availableOnlyCheck);
        m_keywordEdit->clear();
        m_categoryCombo->setCurrentIndex(kAllCategoriesIndex);
        m_availableOnlyCheck->setChecked(false);
    }
    m_currentPage = 1;
    m_sortColumn = BookTableModel::ColCode;
    m_sortOrder = Qt::AscendingOrder;
    m_table->sortByColumn(m_sortColumn, m_sortOrder);
    executeSearch(false);
    m_keywordEdit->setFocus();
}

void SearchBookPage::onBorrow()
{
    if (!m_service || !m_table->selectionModel())
        return;

    const QModelIndexList selected = m_table->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
        showStatus(QStringLiteral("请先选择一本图书"));
        return;
    }

    const QModelIndex sourceIndex = m_proxy->mapToSource(selected.first());
    const lib::BookInfo *book = m_model.bookAt(sourceIndex.row());
    if (!book)
        return;

    if (!book->canBorrow()) {
        showStatus(QStringLiteral("《%1》已无可借库存").arg(book->title));
        return;
    }

    const QString title = book->title;
    const int bookId = book->id;
    const lib::VoidResult result = m_service->borrowBook(m_session, bookId);

    // 成功或失败都刷新，避免界面继续显示过期库存。
    emit libraryDataChanged();

    if (result.ok) {
        showStatus(QStringLiteral("借阅成功：《%1》，已加入“我的借阅”").arg(title));
    } else {
        showStatus(result.message);
        readerui::reportFailure(this, QStringLiteral("借阅失败"), result.message);
    }
}

void SearchBookPage::updateActionState()
{
    bool enabled = false;
    if (m_table->selectionModel()) {
        const QModelIndexList selected = m_table->selectionModel()->selectedRows();
        if (!selected.isEmpty()) {
            const QModelIndex sourceIndex = m_proxy->mapToSource(selected.first());
            const lib::BookInfo *book = m_model.bookAt(sourceIndex.row());
            enabled = book && book->canBorrow();
        }
    }
    m_borrowButton->setEnabled(enabled);
}

void SearchBookPage::search(const QString &keyword)
{
    m_keywordEdit->setText(keyword);
    executeSearch(false);
}

void SearchBookPage::reload()
{
    executeSearch(true);
}
