#include "searchbookpage.h"

#include "readerservice.h"
#include "uinotifier.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QTableView>
#include <QVBoxLayout>

SearchBookPage::SearchBookPage(ReaderService *service, const lib::UserSession &session,
                               QWidget *parent)
    : QWidget(parent)
    , m_service(service)
    , m_session(session)
{
    buildUi();
}

void SearchBookPage::buildUi()
{
    m_keywordEdit = new QLineEdit(this);
    m_keywordEdit->setPlaceholderText(
        QStringLiteral("输入书名、作者或图书编号，按回车搜索"));
    m_keywordEdit->setClearButtonEnabled(true);

    m_searchButton = new QPushButton(QStringLiteral("搜索"), this);
    m_searchButton->setDefault(true);
    m_resetButton = new QPushButton(QStringLiteral("重置"), this);

    auto *searchRow = new QHBoxLayout;
    searchRow->addWidget(new QLabel(QStringLiteral("关键字："), this));
    searchRow->addWidget(m_keywordEdit, 1);
    searchRow->addWidget(m_searchButton);
    searchRow->addWidget(m_resetButton);

    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(&m_model);
    m_proxy->setSortRole(Qt::EditRole); // 数字列按 int 排序，而不是按字符串

    m_table = new QTableView(this);
    m_table->setModel(m_proxy);
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(BookTableModel::ColCode, Qt::AscendingOrder);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->setDefaultSectionSize(28);
    m_table->horizontalHeader()->setSectionResizeMode(BookTableModel::ColCode,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(BookTableModel::ColTitle,
                                                     QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(BookTableModel::ColAuthor,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(BookTableModel::ColTotal,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(BookTableModel::ColAvailable,
                                                     QHeaderView::ResizeToContents);

    m_borrowButton = new QPushButton(QStringLiteral("借阅选中图书"), this);
    m_borrowButton->setEnabled(false);

    m_status = new QLabel(QStringLiteral("请输入关键字开始查询"), this);

    auto *bottomRow = new QHBoxLayout;
    bottomRow->addWidget(m_status, 1);
    bottomRow->addWidget(m_borrowButton);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(searchRow);
    layout->addWidget(m_table, 1);
    layout->addLayout(bottomRow);

    connect(m_searchButton, &QPushButton::clicked, this, &SearchBookPage::onSearch);
    connect(m_keywordEdit, &QLineEdit::returnPressed, this, &SearchBookPage::onSearch);
    connect(m_resetButton, &QPushButton::clicked, this, &SearchBookPage::onReset);
    connect(m_borrowButton, &QPushButton::clicked, this, &SearchBookPage::onBorrow);
    connect(m_table, &QTableView::doubleClicked, this, [this](const QModelIndex &) {
        if (m_borrowButton->isEnabled())
            onBorrow();
    });
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &SearchBookPage::updateActionState);
}

void SearchBookPage::showStatus(const QString &text)
{
    m_status->setText(text);
}

void SearchBookPage::onSearch()
{
    if (!m_service)
        return;

    const QString keyword = m_keywordEdit->text().trimmed();
    if (keyword.isEmpty()) {
        m_model.setBooks({});
        showStatus(QStringLiteral("请输入关键字"));
        updateActionState();
        return;
    }

    const auto result = m_service->searchBooks(m_session, keyword);
    if (!result.ok) {
        m_model.setBooks({});
        showStatus(result.message.isEmpty() ? QStringLiteral("查询失败") : result.message);
        updateActionState();
        return;
    }

    m_model.setBooks(result.value);

    if (result.value.isEmpty()) {
        showStatus(QStringLiteral("没有找到匹配的图书"));
    } else {
        int borrowable = 0;
        for (const lib::BookInfo &book : result.value) {
            if (book.canBorrow())
                ++borrowable;
        }
        showStatus(QStringLiteral("共 %1 条结果，其中 %2 本可借")
                       .arg(result.value.size())
                       .arg(borrowable));
    }
    updateActionState();
}

void SearchBookPage::onReset()
{
    m_keywordEdit->clear();
    m_model.setBooks({});
    showStatus(QStringLiteral("请输入关键字开始查询"));
    updateActionState();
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

    // 无论成功失败都通知刷新：失败往往说明本地数据是旧的，
    // 必须重新查一次库存，否则用户会反复点同一个失败按钮。
    emit libraryDataChanged();

    if (result.ok) {
        showStatus(QStringLiteral("借阅成功：《%1》").arg(title));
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
    onSearch();
}

void SearchBookPage::reload()
{
    // 关键字为空说明还没查过，不需要发请求
    if (m_keywordEdit->text().trimmed().isEmpty())
        return;
    onSearch();
}
