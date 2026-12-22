#pragma once
#include <QtCore/QLocale>
#include <clocale>

namespace xu5 {
// Both frontends use the same decimal convention for numeric entry and output.
// Keep the process's numeric C locale aligned with Qt (e.g. std::stod).
// Call at application startup, before constructing widgets or worker threads.
inline void configureFrontendNumericLocale(){
    std::setlocale(LC_NUMERIC,"C");
    auto locale=QLocale::c();
    locale.setNumberOptions(QLocale::OmitGroupSeparator|QLocale::RejectGroupSeparator);
    QLocale::setDefault(locale);
}
}
