#ifndef MYLOANSPAGE_H
#define MYLOANSPAGE_H

// 我的借阅页：只显示当前登录读者自己的借阅记录，并可归还
//
// 安全边界：页面不持有也不传递 readerId。
// 记录范围完全由业务层按会话收敛，界面拿到的就是"我的"。

#include "common/librarytypes.h"
#include "loantablemodel.h"

#include <QWidget>

class ReaderService;

class QComboBox;
class QLabel;
class QPushButton;
class QSortFilterProxyModel;
class QTableView;

class MyLoansPage : public QWidget
{
    Q_OBJECT

public:
    MyLoansPage(ReaderService *service, const lib::UserSession &session,
                QWidget *parent = nullptr);

    /// 重新拉取借阅记录。
    void reload();

signals:
    /// 归还成功后库存可能变化，通知外层刷新所有页面。
    void libraryDataChanged();

private slots:
    void onReturn();
    void onFilterChanged();
    void updateActionState();

private:
    void buildUi();
    void applyFilter();
    void showStatus(const QString &text);

    ReaderService *m_service = nullptr;
    lib::UserSession m_session;

    QComboBox *m_filterCombo = nullptr;
    QPushButton *m_refreshButton = nullptr;
    QPushButton *m_returnButton = nullptr;
    QTableView *m_table = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_activeCountLabel = nullptr;
    QLabel *m_overdueCountLabel = nullptr;
    QLabel *m_totalCountLabel = nullptr;

    LoanTableModel m_model;
    QSortFilterProxyModel *m_proxy = nullptr;

    QList<lib::LoanInfo> m_allLoans; // 未过滤的完整记录
};

#endif // MYLOANSPAGE_H
