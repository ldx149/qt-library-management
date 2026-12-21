#ifndef UINOTIFIER_H
#define UINOTIFIER_H

// 读者端的"失败提示"出口。
//
// 界面在借书 / 还书失败时需要弹提示。直接调用 QMessageBox 会让自动化测试
// 卡在模态循环里，所以这里做一层很薄的注入点：
//   - 正常运行：没有注入处理器，行为与原来完全一致（模态 QMessageBox）；
//   - 自动化测试：注入一个记录器，只记录标题和内容，不弹窗。
//
// 这类"把不可测的副作用收口到一个可替换出口"的做法，也让失败提示本身
// 变成可以断言的对象，而不只是靠人工点界面确认。

#include <QString>

#include <functional>

class QWidget;

namespace readerui {

/// 参数：父窗口、标题、正文。
using FailureHandler = std::function<void(QWidget *, const QString &, const QString &)>;

/// 替换失败提示的实现。传入空的 FailureHandler 恢复默认的 QMessageBox。
void setFailureHandler(FailureHandler handler);

/// 显示一条失败提示。默认实现是模态 QMessageBox::warning。
void reportFailure(QWidget *parent, const QString &title, const QString &message);

} // namespace readerui

#endif // UINOTIFIER_H
