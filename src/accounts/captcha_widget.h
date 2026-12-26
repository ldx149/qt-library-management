#pragma once

#include <QWidget>

// 只负责绘制注册卡片上的图形验证码；验证码的生成、过期与校验都属于 RegistrationCaptcha。
class CaptchaWidget : public QWidget
{
public:
    explicit CaptchaWidget(QWidget *parent = nullptr);

    void setCode(const QString &code);
    QString code() const { return m_code; }

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_code;
};
