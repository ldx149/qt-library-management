#include "captcha_widget.h"

#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPaintEvent>
#include <QRandomGenerator>

namespace {
constexpr int kCaptchaWidth = 104;
constexpr int kCaptchaHeight = 40;
}

CaptchaWidget::CaptchaWidget(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("CaptchaWidget"));
    setFixedSize(kCaptchaWidth, kCaptchaHeight);
    setAccessibleName(QStringLiteral("图形验证码"));
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
}

void CaptchaWidget::setCode(const QString &code)
{
    m_code = code;
    setAccessibleDescription(code.isEmpty() ? QStringLiteral("验证码为空")
                                            : QStringLiteral("验证码字符：%1").arg(code));
    setToolTip(QStringLiteral("请输入右侧图片中的四位字符（不区分大小写）"));
    update();
}

QSize CaptchaWidget::sizeHint() const
{
    return QSize(kCaptchaWidth, kCaptchaHeight);
}

void CaptchaWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QLinearGradient background(bounds.topLeft(), bounds.bottomRight());
    background.setColorAt(0.0, QColor(QStringLiteral("#f6eddc")));
    background.setColorAt(0.55, QColor(QStringLiteral("#efe3cd")));
    background.setColorAt(1.0, QColor(QStringLiteral("#e7d9c1")));
    painter.setPen(QPen(QColor(QStringLiteral("#c8b594")), 1));
    painter.setBrush(background);
    painter.drawRoundedRect(bounds, 4, 4);

    painter.save();
    painter.setClipRect(bounds.adjusted(1, 1, -1, -1));
    QRandomGenerator generator(QRandomGenerator::global()->generate());

    // 干扰线与噪点只增加机器识别难度，不影响人眼辨认。
    for (int index = 0; index < 5; ++index) {
        const QColor color(130 + generator.bounded(80), 90 + generator.bounded(70),
                           60 + generator.bounded(70), 80);
        painter.setPen(QPen(color, 1.0 + generator.bounded(2) * 0.4));
        painter.drawLine(QPointF(generator.bounded(width()), generator.bounded(height())),
                         QPointF(generator.bounded(width()), generator.bounded(height())));
    }
    for (int index = 0; index < 36; ++index) {
        const QColor color(90 + generator.bounded(90), 80 + generator.bounded(70),
                           60 + generator.bounded(60), 110);
        painter.setPen(QPen(color, 1.2));
        painter.drawPoint(generator.bounded(width()), generator.bounded(height()));
    }

    QFont font(QStringLiteral("Consolas"));
    font.setBold(true);
    font.setPixelSize(24);
    painter.setFont(font);
    const QList<QColor> inkColors{
        QColor(QStringLiteral("#8c2f2a")),
        QColor(QStringLiteral("#1f5b78")),
        QColor(QStringLiteral("#2f5d3a")),
        QColor(QStringLiteral("#7a4b1e")),
    };
    const int count = qMax(1, m_code.size());
    const qreal cellWidth = double(width()) / count;
    for (int index = 0; index < m_code.size(); ++index) {
        painter.save();
        const qreal centerX = cellWidth * index + cellWidth / 2.0;
        const qreal centerY = height() / 2.0 + generator.bounded(3) - 1;
        painter.translate(centerX, centerY);
        painter.rotate(generator.bounded(25) - 12);
        painter.setPen(inkColors.at(generator.bounded(inkColors.size())));
        painter.drawText(QRectF(-cellWidth / 2.0, -12, cellWidth, 24), Qt::AlignCenter,
                         QString(m_code.at(index)));
        painter.restore();
    }
    painter.restore();
}
