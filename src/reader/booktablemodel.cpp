#include "booktablemodel.h"

#include <QBrush>
#include <QColor>

BookTableModel::BookTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void BookTableModel::setBooks(const QList<lib::BookInfo> &books)
{
    beginResetModel();
    m_books = books;
    endResetModel();
}

int BookTableModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return int(m_books.size());
}

int BookTableModel::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return ColumnCount;
}

QVariant BookTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_books.size())
        return QVariant();

    const lib::BookInfo &book = m_books.at(index.row());
    const int column = index.column();

    switch (role) {
    case Qt::DisplayRole:
        switch (column) {
        case ColCode: return book.code;
        case ColTitle: return book.title;
        case ColAuthor: return book.author;
        case ColCategory:
            return book.categoryName.isEmpty() ? QStringLiteral("未分类") : book.categoryName;
        case ColTotal: return book.totalCount;
        case ColAvailable: return book.availableCount;
        default: break;
        }
        break;

    case Qt::EditRole:
        // 供排序使用：数字列返回 int，文本列回退到显示文本
        if (column == ColTotal)
            return book.totalCount;
        if (column == ColAvailable)
            return book.availableCount;
        return data(index, Qt::DisplayRole);

    case Qt::TextAlignmentRole:
        if (column == ColTotal || column == ColAvailable)
            return int(Qt::AlignRight | Qt::AlignVCenter);
        return int(Qt::AlignLeft | Qt::AlignVCenter);

    case Qt::ForegroundRole:
        if (!book.canBorrow())
            return QBrush(QColor(0x9A, 0x9A, 0x9A)); // 无可借库存的行变灰
        return QVariant();

    case Qt::ToolTipRole:
        return QStringLiteral("馆藏 %1 册，可借 %2 册")
            .arg(book.totalCount)
            .arg(book.availableCount);

    case Qt::UserRole:
        return book.id; // 隐藏的内部主键，借书时用

    default:
        break;
    }

    return QVariant();
}

QVariant BookTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return QVariant();

    if (orientation == Qt::Horizontal) {
        switch (section) {
        case ColCode: return QStringLiteral("图书编号");
        case ColTitle: return QStringLiteral("书名");
        case ColAuthor: return QStringLiteral("作者");
        case ColCategory: return QStringLiteral("分类");
        case ColTotal: return QStringLiteral("馆藏");
        case ColAvailable: return QStringLiteral("可借");
        default: break;
        }
        return QVariant();
    }

    return section + 1; // 行号
}

int BookTableModel::bookIdAt(int row) const
{
    if (row < 0 || row >= m_books.size())
        return 0;
    return m_books.at(row).id;
}

const lib::BookInfo *BookTableModel::bookAt(int row) const
{
    if (row < 0 || row >= m_books.size())
        return nullptr;
    return &m_books.at(row);
}
