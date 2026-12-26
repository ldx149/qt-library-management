#include "loantablemodel.h"

#include <QBrush>
#include <QColor>
#include <QLocale>

namespace {

constexpr const char *kDateTimeFormat = "yyyy-MM-dd HH:mm";

bool isCurrentlyOverdue(const lib::LoanInfo &loan, const QDateTime &now)
{
    if (loan.isReturned())
        return false;
    return loan.isOverdue || (loan.dueAt.isValid() && now >= loan.dueAt);
}

int currentOverdueDays(const lib::LoanInfo &loan, const QDateTime &now)
{
    if (!isCurrentlyOverdue(loan, now))
        return 0;
    if (loan.overdueDays > 0)
        return loan.overdueDays;
    if (!loan.dueAt.isValid())
        return 0;
    const qint64 lateSeconds = loan.dueAt.secsTo(now);
    return int(qMax<qint64>(1, (lateSeconds + 86399) / 86400));
}

int remainingDays(const lib::LoanInfo &loan, const QDateTime &now)
{
    if (loan.isReturned() || !loan.dueAt.isValid() || now >= loan.dueAt)
        return 0;
    const qint64 remainingSeconds = now.secsTo(loan.dueAt);
    return int((remainingSeconds + 86399) / 86400);
}

QString dueStatusText(const lib::LoanInfo &loan, const QDateTime &now)
{
    if (loan.isReturned())
        return QStringLiteral("已归还");
    if (isCurrentlyOverdue(loan, now))
        return QStringLiteral("未归还，已超期 %1 天").arg(currentOverdueDays(loan, now));
    if (loan.dueAt.isValid())
        return QStringLiteral("未归还，距离到期还有 %1 天").arg(remainingDays(loan, now));
    return QStringLiteral("未归还");
}

} // namespace

LoanTableModel::LoanTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void LoanTableModel::setLoans(const QList<lib::LoanInfo> &loans)
{
    beginResetModel();
    m_loans = loans;
    endResetModel();
}

int LoanTableModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return int(m_loans.size());
}

int LoanTableModel::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return ColumnCount;
}

QVariant LoanTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_loans.size())
        return QVariant();

    const lib::LoanInfo &loan = m_loans.at(index.row());
    const int column = index.column();

    switch (role) {
    case Qt::DisplayRole:
        switch (column) {
        case ColCode: return loan.bookCode;
        case ColTitle: return loan.bookTitle;
        case ColBorrowedAt:
            return loan.borrowedAt.isValid()
                ? loan.borrowedAt.toString(QString::fromLatin1(kDateTimeFormat))
                : QStringLiteral("-");
        case ColDueAt:
            return loan.dueAt.isValid()
                ? loan.dueAt.toString(QString::fromLatin1(kDateTimeFormat))
                : QStringLiteral("-");
        case ColStatus:
            return loan.isReturned()
                ? QStringLiteral("已归还 %1").arg(
                      loan.returnedAt.toString(QString::fromLatin1(kDateTimeFormat)))
                : dueStatusText(loan, QDateTime::currentDateTime());
        default: break;
        }
        break;

    case Qt::EditRole:
        // 供排序使用：时间列给 QDateTime；期限状态按超期、未还、已还排列。
        if (column == ColBorrowedAt)
            return loan.borrowedAt;
        if (column == ColDueAt)
            return loan.dueAt;
        if (column == ColStatus)
            return loan.isReturned() ? 2
                                    : (isCurrentlyOverdue(loan, QDateTime::currentDateTime()) ? 0 : 1);
        return data(index, Qt::DisplayRole);

    case Qt::TextAlignmentRole:
        if (column == ColBorrowedAt || column == ColDueAt || column == ColStatus)
            return int(Qt::AlignLeft | Qt::AlignVCenter);
        return int(Qt::AlignLeft | Qt::AlignVCenter);

    case Qt::ForegroundRole:
        if (loan.isReturned())
            return QBrush(QColor(0x9A, 0x9A, 0x9A)); // 已归还的历史记录变灰
        if (isCurrentlyOverdue(loan, QDateTime::currentDateTime()))
            return QBrush(QColor(0xB4, 0x23, 0x18)); // 当前超期记录红色高亮
        return QVariant();

    case Qt::ToolTipRole:
        if (loan.isReturned())
            return QStringLiteral("已于 %1 归还，无需再次归还")
                .arg(loan.returnedAt.toString(QString::fromLatin1(kDateTimeFormat)));
        return dueStatusText(loan, QDateTime::currentDateTime())
               + QStringLiteral("，可点击下方按钮归还");

    case Qt::UserRole:
        return loan.id; // 隐藏的借阅记录 ID，还书时用

    default:
        break;
    }

    return QVariant();
}

QVariant LoanTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return QVariant();

    if (orientation == Qt::Horizontal) {
        switch (section) {
        case ColCode: return QStringLiteral("图书编号");
        case ColTitle: return QStringLiteral("书名");
        case ColBorrowedAt: return QStringLiteral("借出时间");
        case ColDueAt: return QStringLiteral("应还时间");
        case ColStatus: return QStringLiteral("期限 / 归还状态");
        default: break;
        }
        return QVariant();
    }

    return section + 1;
}

int LoanTableModel::loanIdAt(int row) const
{
    if (row < 0 || row >= m_loans.size())
        return 0;
    return m_loans.at(row).id;
}

const lib::LoanInfo *LoanTableModel::loanAt(int row) const
{
    if (row < 0 || row >= m_loans.size())
        return nullptr;
    return &m_loans.at(row);
}
