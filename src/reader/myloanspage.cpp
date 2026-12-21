#include "myloanspage.h"

#include "readerservice.h"
#include "uinotifier.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QTableView>
#include <QVBoxLayout>

namespace {

enum FilterIndex { AllRecords = 0, UnreturnedOnly = 1, ReturnedOnly = 2 };

} // namespace

MyLoansPage::MyLoansPage(ReaderService *service, const lib::UserSession &session,
                         QWidget *parent)
    : QWidget(parent)
    , m_service(service)
    , m_session(session)
{
    buildUi();
    reload();
}

void MyLoansPage::buildUi()
{
    m_filterCombo = new QComboBox(this);
    m_filterCombo->addItem(QStringLiteral("全部记录"));
    m_filterCombo->addItem(QStringLiteral("仅未归还"));
    m_filterCombo->addItem(QStringLiteral("仅已归还"));

    m_refreshButton = new QPushButton(QStringLiteral("刷新"), this);

    auto *filterRow = new QHBoxLayout;
    filterRow->addWidget(new QLabel(QStringLiteral("筛选："), this));
    filterRow->addWidget(m_filterCombo);
    filterRow->addStretch(1);
    filterRow->addWidget(m_refreshButton);

    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(&m_model);
    m_proxy->setSortRole(Qt::EditRole);

    m_table = new QTableView(this);
    m_table->setModel(m_proxy);
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(LoanTableModel::ColBorrowedAt, Qt::DescendingOrder);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->setDefaultSectionSize(28);
    m_table->horizontalHeader()->setSectionResizeMode(LoanTableModel::ColCode,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(LoanTableModel::ColTitle,
                                                     QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(LoanTableModel::ColBorrowedAt,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(LoanTableModel::ColStatus,
                                                     QHeaderView::ResizeToContents);

    m_returnButton = new QPushButton(QStringLiteral("归还选中记录"), this);
    m_returnButton->setEnabled(false);

    m_status = new QLabel(this);

    auto *bottomRow = new QHBoxLayout;
    bottomRow->addWidget(m_status, 1);
    bottomRow->addWidget(m_returnButton);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(filterRow);
    layout->addWidget(m_table, 1);
    layout->addLayout(bottomRow);

    connect(m_refreshButton, &QPushButton::clicked, this, &MyLoansPage::reload);
    connect(m_filterCombo, &QComboBox::currentIndexChanged, this,
            &MyLoansPage::onFilterChanged);
    connect(m_returnButton, &QPushButton::clicked, this, &MyLoansPage::onReturn);
    connect(m_table, &QTableView::doubleClicked, this, [this](const QModelIndex &) {
        if (m_returnButton->isEnabled())
            onReturn();
    });
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &MyLoansPage::updateActionState);
}

void MyLoansPage::showStatus(const QString &text)
{
    m_status->setText(text);
}

void MyLoansPage::reload()
{
    if (!m_service)
        return;

    const auto result = m_service->listLoans(m_session);
    if (!result.ok) {
        m_allLoans.clear();
        m_model.setLoans({});
        showStatus(result.message.isEmpty() ? QStringLiteral("读取借阅记录失败")
                                            : result.message);
        updateActionState();
        return;
    }

    m_allLoans = result.value;
    applyFilter();
}

void MyLoansPage::applyFilter()
{
    const int filter = m_filterCombo->currentIndex();
    QList<lib::LoanInfo> visible;
    int unreturned = 0;

    for (const lib::LoanInfo &loan : m_allLoans) {
        if (!loan.isReturned())
            ++unreturned;
        const bool keep = (filter == AllRecords)
            || (filter == UnreturnedOnly && !loan.isReturned())
            || (filter == ReturnedOnly && loan.isReturned());
        if (keep)
            visible.append(loan);
    }

    m_model.setLoans(visible);

    if (m_allLoans.isEmpty())
        showStatus(QStringLiteral("你还没有借阅记录"));
    else
        showStatus(QStringLiteral("共 %1 条记录，其中未归还 %2 本")
                       .arg(m_allLoans.size())
                       .arg(unreturned));

    updateActionState();
}

void MyLoansPage::onFilterChanged()
{
    applyFilter();
}

void MyLoansPage::onReturn()
{
    if (!m_service || !m_table->selectionModel())
        return;

    const QModelIndexList selected = m_table->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
        showStatus(QStringLiteral("请先选择一条借阅记录"));
        return;
    }

    const QModelIndex sourceIndex = m_proxy->mapToSource(selected.first());
    const lib::LoanInfo *loan = m_model.loanAt(sourceIndex.row());
    if (!loan)
        return;

    if (loan->isReturned()) {
        showStatus(QStringLiteral("该记录已归还，无需重复归还"));
        return;
    }

    const QString title = loan->bookTitle;
    const int loanId = loan->id;

    const lib::VoidResult result = m_service->returnBook(m_session, loanId);

    // 归还成功会改变库存，归还失败说明本地状态旧了，两种情况都重新拉一次
    emit libraryDataChanged();

    if (result.ok) {
        showStatus(QStringLiteral("归还成功：《%1》").arg(title));
    } else {
        showStatus(result.message);
        readerui::reportFailure(this, QStringLiteral("归还失败"), result.message);
    }
}

void MyLoansPage::updateActionState()
{
    bool enabled = false;
    if (m_table->selectionModel()) {
        const QModelIndexList selected = m_table->selectionModel()->selectedRows();
        if (!selected.isEmpty()) {
            const QModelIndex sourceIndex = m_proxy->mapToSource(selected.first());
            const lib::LoanInfo *loan = m_model.loanAt(sourceIndex.row());
            enabled = loan && !loan->isReturned();
        }
    }
    m_returnButton->setEnabled(enabled);
}
