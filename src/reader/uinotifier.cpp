#include "uinotifier.h"

#include <QMessageBox>
#include <QWidget>

#include <utility>

namespace readerui {

namespace {

FailureHandler &handlerSlot()
{
    static FailureHandler handler;
    return handler;
}

} // namespace

void setFailureHandler(FailureHandler handler)
{
    handlerSlot() = std::move(handler);
}

void reportFailure(QWidget *parent, const QString &title, const QString &message)
{
    const FailureHandler current = handlerSlot();
    if (current) {
        current(parent, title, message);
        return;
    }
    QMessageBox::warning(parent, title, message);
}

} // namespace readerui
