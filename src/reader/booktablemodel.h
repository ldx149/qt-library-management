#ifndef BOOKTABLEMODEL_H
#define BOOKTABLEMODEL_H

// 书目表格模型：把 QList<BookInfo> 变成只读表格
//
// 用 Model/View 而不是 QTableWidget 的原因：
//   1) 数据结构与显示分离，改列不影响业务数据；
//   2) 内部 ID 可以放在 Qt::UserRole，表格里不显示但点行能取到；
//   3) 配合 QSortFilterProxyModel 得到正确的大小排序（按数字不按字符串）。

#include "common/librarytypes.h"

#include <QAbstractTableModel>

class BookTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        ColCode = 0,   // 图书编号
        ColTitle,      // 书名
        ColAuthor,     // 作者
        ColCategory,   // 分类
        ColTotal,      // 馆藏
        ColAvailable,  // 可借
        ColumnCount
    };

    explicit BookTableModel(QObject *parent = nullptr);

    void setBooks(const QList<lib::BookInfo> &books);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    /// 行号 → 内部图书 ID；越界返回 0。
    int bookIdAt(int row) const;
    /// 行号 → 书目数据；越界返回 nullptr。
    const lib::BookInfo *bookAt(int row) const;

private:
    QList<lib::BookInfo> m_books;
};

#endif // BOOKTABLEMODEL_H
