#pragma once

#include "common/business_error.h"

#include <QString>
#include <QVector>

// 书目记录：字段与 project-plan.md 中 books 表草案一一对应。
struct BookRecord {
    int id = 0;
    QString code;     // 唯一业务编号
    QString title;
    QString author;
    int totalCount = 0;     // 馆藏总量
    int availableCount = 0; // 可借数量
    bool isActive = true;   // 是否在架
    int categoryId = 1;
    QString categoryName = QStringLiteral("未分类");

    int borrowedCount() const { return totalCount - availableCount; }
};

// 新增 / 编辑图书时界面提交的数据（不含可借量，可借量由规则推导）。
struct BookDraft {
    QString code;
    QString title;
    QString author;
    int totalCount = 0;
};

struct BookResult {
    BookRecord book;
    BusinessError error = BusinessError::None;
    QString message;

    bool ok() const { return isSuccess(error); }
};

struct BookListResult {
    QVector<BookRecord> books;
    BusinessError error = BusinessError::None;
    QString message;

    bool ok() const { return isSuccess(error); }
};
