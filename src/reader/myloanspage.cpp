#include "myloanspage.h"

#include "readerservice.h"
#include "uinotifier.h"

#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QStyle>
#include <QTableView>
#include <QVBoxLayout>

namespace {

enum FilterIndex {
    AllRecords = 0,
    UnreturnedOnly = 1,
    OverdueOnly = 2,
    ReturnedOnly = 3
};

bool isOverdue(const lib::LoanInfo &loan)
{
    return !loan.isReturned() && loan.isOverdue;
}

QLabel *makeSummaryLabel(const QString &objectName, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(objectName);
    label->setAlignment(Qt::AlignCenter);
    label->setProperty("role", QStringLiteral("loanSummary"));
    return label;
}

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
    auto *summaryBar = new QFrame(this);
    summaryBar->setObjectName(QStringLiteral("LoanSummaryBar"));
    auto *summaryLayout = new QHBoxLayout(summaryBar);
    summaryLayout->setContentsMargins(16, 10, 16, 10);
    summaryLayout->setSpacing(12);
    m_activeCountLabel =
        makeSummaryLabel(QStringLiteral("ActiveLoanCountLabel"), summaryBar);
    m_overdueCountLabel =
        makeSummaryLabel(QStringLiteral("OverdueLoanCountLabel"), summaryBar);
    m_totalCountLabel =
        makeSummaryLabel(QStringLiteral("TotalLoanCountLabel"), summaryBar);
    summaryLayout->addWidget(m_activeCountLabel, 1);
    summaryLayout->addWidget(m_overdueCountLabel, 1);
    summaryLayout->addWidget(m_totalCountLabel, 1);

    m_filterCombo = new QComboBox(this);
    m_filterCombo->setObjectName(QStringLiteral("LoanFilterCombo"));
    m_filterCombo->addItem(QStringLiteral("全部记录"));
    m_filterCombo->addItem(QStringLiteral("仅未归还"));
    m_filterCombo->addItem(QStringLiteral("仅超期"));
    m_filterCombo->addItem(QStringLiteral("仅已归还"));

    m_refreshButton = new QPushButton(QStringLiteral("刷新"), this);
    m_refreshButton->setObjectName(QStringLiteral("RefreshLoansButton"));

    auto *filterRow = new QHBoxLayout;
    filterRow->addWidget(new QLabel(QStringLiteral("筛选："), this));
    filterRow->addWidget(m_filterCombo);
    filterRow->addStretch(1);
    filterRow->addWidget(m_refreshButton);

    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(&m_model);
    m_proxy->setSortRole(Qt::EditRole);

    m_table = new QTableView(this);
    m_table->setObjectName(QStringLiteral("LoanTable"));
    m_table->setModel(m_proxy);
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(LoanTableModel::ColStatus, Qt::AscendingOrder);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->setDefaultSectionSize(30);
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setSectionResizeMode(LoanTableModel::ColCode,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(LoanTableModel::ColTitle,
                                                     QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(LoanTableModel::ColBorrowedAt,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(LoanTableModel::ColDueAt,
                                                     QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(LoanTableModel::ColStatus,
                                                     QHeaderView::ResizeToContents);

    m_returnButton = new QPushButton(QStringLiteral("归还选中记录"), this);
    m_returnButton->setObjectName(QStringLiteral("ReturnSelectedLoanButton"));
    m_returnButton->setEnabled(false);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("LoanStatusLabel"));
    m_status->setWordWrap(true);

    auto *bottomRow = new QHBoxLayout;
    bottomRow->addWidget(m_status, 1);
    bottomRow->addWidget(m_returnButton);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(summaryBar);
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
        m_activeCountLabel->setText(QStringLiteral("当前在借 0"));
        m_overdueCountLabel->setText(QStringLiteral("当前超期 0"));
        m_totalCountLabel->setText(QStringLiteral("总记录 0"));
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
    int overdue = 0;

    for (const lib::LoanInfo &loan : m_allLoans) {
        if (!loan.isReturned())
            ++unreturned;
        if (isOverdue(loan))
            ++overdue;

        const bool keep = filter == AllRecords
            || (filter == UnreturnedOnly && !loan.isReturned())
            || (filter == OverdueOnly && isOverdue(loan))
            || (filter == ReturnedOnly && loan.isReturned());
        if (keep)
            visible.append(loan);
    }

    m_model.setLoans(visible);
    m_proxy->sort(m_table->horizontalHeader()->sortIndicatorSection(),
                  m_table->horizontalHeader()->sortIndicatorOrder());

    m_activeCountLabel->setText(QStringLiteral("当前在借 %1").arg(unreturned));
    m_overdueCountLabel->setText(QStringLiteral("当前超期 %1").arg(overdue));
    m_overdueCountLabel->setProperty("alert", overdue > 0);
    m_overdueCountLabel->style()->unpolish(m_overdueCountLabel);
    m_overdueCountLabel->style()->polish(m_overdueCountLabel);
    m_totalCountLabel->setText(QStringLiteral("总记录 %1").arg(m_allLoans.size()));

    if (m_allLoans.isEmpty()) {
        showStatus(QStringLiteral("你还没有借阅记录"));
    } else if (visible.isEmpty()) {
        showStatus(QStringLiteral("当前筛选条件下没有记录"));
    } else {
        showStatus(QStringLiteral("显示 %1 条 / 共 %2 条记录，当前在借 %3 本，超期 %4 本")
                       .arg(visible.size())
                       .arg(m_allLoans.size())
                       .arg(unreturned)
                       .arg(overdue));
    }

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

    emit libraryDataChanged();

    if (result.ok) {
        showStatus(QStringLiteral("归还成功：《%1》，可借库存已恢复").arg(title));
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
