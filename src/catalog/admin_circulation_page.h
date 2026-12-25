#pragma once

#include "catalog/loan_query.h"
#include "common/session.h"

#include <QVector>
#include <QWidget>

#include <functional>

class CatalogService;
class CirculationService;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

// 管理员借还办理页：代读者借出、代读者归还，并保留可选的“全部未还记录”视图。
struct ReaderChoice {
    int id = 0;
    QString username;
    QString displayName;
    bool isActive = true;
};

class AdminCirculationPage : public QWidget {
    Q_OBJECT

public:
    using ReaderProvider = std::function<QVector<ReaderChoice>()>;

    AdminCirculationPage(CatalogService *catalogService,
                         CirculationService *circulationService,
                         const UserSession &session,
                         ReaderProvider readerProvider,
                         QWidget *parent = nullptr);

    void refresh();

private slots:
    void reloadReaders();
    void refreshBooks();
    void refreshLoans();
    void onBorrow();
    void onReturn();
    void onReaderChanged();
    void onSelectionChanged();

private:
    int selectedReaderId() const;
    int selectedBookId() const;
    int selectedLoanId() const;
    void showFailure(const QString &title, const QString &message);

    CatalogService *m_catalogService = nullptr;
    CirculationService *m_circulationService = nullptr;
    UserSession m_session;
    ReaderProvider m_readerProvider;

    QComboBox *m_readerCombo = nullptr;
    QLineEdit *m_keyword = nullptr;
    QTableWidget *m_bookTable = nullptr;
    QTableWidget *m_loanTable = nullptr;
    QCheckBox *m_allLoans = nullptr;
    QPushButton *m_borrowButton = nullptr;
    QPushButton *m_returnButton = nullptr;
    QLabel *m_status = nullptr;

    QVector<LoanRecord> m_loans;
};
