#ifndef LOANTABLEMODEL_H
#define LOANTABLEMODEL_H

// 借阅记录表格模型：把 QList<LoanInfo> 变成只读表格
//
// 注意：归还操作只使用 loans.id（Qt::UserRole 里带出去），
// 界面不拿 bookId 去还书，避免还错记录。

#include "common/librarytypes.h"

#include <QAbstractTableModel>

class LoanTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        ColCode = 0,   // 图书编号
        ColTitle,      // 书名
        ColBorrowedAt, // 借出时间
        ColDueAt,      // 应还时间
        ColStatus,     // 期限 / 归还状态
        ColumnCount
    };

    explicit LoanTableModel(QObject *parent = nullptr);

    void setLoans(const QList<lib::LoanInfo> &loans);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    /// 行号 → 借阅记录 ID；越界返回 0。
    int loanIdAt(int row) const;
    /// 行号 → 借阅记录；越界返回 nullptr。
    const lib::LoanInfo *loanAt(int row) const;

private:
    QList<lib::LoanInfo> m_loans;
};

#endif // LOANTABLEMODEL_H
