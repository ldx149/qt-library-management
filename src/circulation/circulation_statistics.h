#pragma once

#include "common/business_error.h"

#include <QString>
#include <QVector>

struct PopularBookStat
{
    int bookId = 0;
    QString bookCode;
    QString bookTitle;
    int borrowCount = 0;
};

struct MonthlyLoanStat
{
    QString month; // UTC 月份 YYYY-MM
    int borrowedCount = 0;
    int returnedCount = 0;
};

struct LibraryStatistics
{
    int totalBorrowCount = 0; // 历史借出总次数（含已归还）
    int outstandingCount = 0; // 当前未归还笔数
    int overdueCount = 0;     // 当前未归还且已超期笔数
    QVector<PopularBookStat> popularBooks; // 借阅次数前 5，次数相同按图书编号升序
    QVector<MonthlyLoanStat> monthlyTrend; // 按 UTC 月份升序，含借出或归还的月份
};

struct StatisticsResult
{
    LibraryStatistics statistics;
    BusinessError error = BusinessError::None;
    QString message;

    bool ok() const { return isSuccess(error); }
};
