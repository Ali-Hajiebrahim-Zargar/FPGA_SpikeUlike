#pragma once
#include <QtGui/QWheelEvent>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QDoubleSpinBox>

namespace guitheme {
// Numeric entry is explicit: typing, keyboard stepping and the arrow buttons.
// Ignore wheel events even with keyboard focus; allow the enclosing scroll
// area to receive the ignored event. Do not change plot zoom or other widgets.
template<class Base>
class NoWheelSpinBoxBase final : public Base {
public:
    using Base::Base;
protected:
    void wheelEvent(QWheelEvent* event) override { event->ignore(); }
};
using NoWheelSpinBox = NoWheelSpinBoxBase<QSpinBox>;
using NoWheelDoubleSpinBox = NoWheelSpinBoxBase<QDoubleSpinBox>;
}
