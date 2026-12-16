#pragma once
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSizePolicy>

namespace guitheme {
// A persistent independent selection, not a command or radio button.
// Using a checkable push button avoids the native checkbox indicator.
class ChannelToggle final : public QPushButton {
public:
    explicit ChannelToggle(const QString& text,QWidget* parent=nullptr)
        :QPushButton(text,parent){
        setCheckable(true);
        setAutoExclusive(false);
        setAutoDefault(false);
        setDefault(false);
        setProperty("visualRole",QString("channel"));
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    }
};
}
