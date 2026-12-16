#pragma once
#include <QtWidgets/QCheckBox>

namespace guitheme {
// Use the complete visible widget, including empty space and padding,
// while retaining Qt's normal press/release, focus and accessibility logic.
class FullAreaCheckBox final : public QCheckBox {
public:
    explicit FullAreaCheckBox(const QString& text,QWidget* parent=nullptr)
        :QCheckBox(text,parent){setCursor(Qt::PointingHandCursor);}
protected:
    bool hitButton(const QPoint& pos)const override{return rect().contains(pos);}
};
}
