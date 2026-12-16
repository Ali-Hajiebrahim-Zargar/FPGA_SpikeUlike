#pragma once
#include "programming_progress.hpp"
#include "gui_theme.hpp"
#include <QtWidgets/QApplication>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>
#include <array>

namespace guitheme {
// Independent status panel; no configuration editor or transport ownership.
class ProgrammingStatusWidget final:public QFrame {
    using Step=xu5::ProgrammingStep;
    Theme theme_;
    xu5::ProgrammingProgress snapshot_;
    QLabel *outcome_{},*detail_{},*diagnostics_{};
    std::array<QLabel*,5> steps_{};
    std::array<QLabel*,4> metrics_{};
    static QLabel* label(const QString& text){
        auto* l=new QLabel(text);l->setTextFormat(Qt::PlainText);return l;
    }
    static void text(QLabel* label,const QString& value){
        if(label->text()!=value)label->setText(value);
    }
    static void style(QWidget* w,const QString& value){
        if(w->styleSheet()!=value)w->setStyleSheet(value);
    }
    QColor accent(Step step)const{
        switch(step){
        case Step::Complete:return theme_.green();
        case Step::Running:return theme_.blue();
        case Step::Failed:return theme_.red();
        case Step::Unverified:return theme_.orange();
        default:return theme_.muted;
        }
    }
    QString pill(const QColor& color)const{
        const auto tint=QColor::fromRgbF(theme_.panel.redF()*.86+color.redF()*.14,
            theme_.panel.greenF()*.86+color.greenF()*.14,theme_.panel.blueF()*.86+color.blueF()*.14);
        return QString("QLabel {background:%1;color:%2;border:1px solid %3;border-radius:6px;padding:4px 7px;font-size:12px;font-weight:600;}")
            .arg(tint.name(),color.name(),theme_.border.name());
    }
    static QString hex(std::uint32_t v,int width=2){
        return QString("0x%1").arg(qulonglong(v),width,16,QChar('0')).toUpper().replace("0X","0x");
    }
    void render(){
        const auto p=xu5::presentProgramming(snapshot_);const auto& m=snapshot_.monitor;
        const std::array<const char*,5> names{{"Prepare","Send bits","Program","Latch","Verify"}};
        text(outcome_,QString::fromLatin1(p.title));style(outcome_,pill(accent(p.outcome)));
        text(detail_,QString::fromLatin1(p.detail));
        for(std::size_t i=0;i<steps_.size();++i){
            const auto s=p.steps[i];
            const char* state=s==Step::Complete?"Done":s==Step::Running?"In progress":s==Step::Failed?"Failed":s==Step::Unverified?"Unverified":"Pending";
            text(steps_[i],QString("%1 | %2").arg(QString::fromLatin1(names[i]),QString::fromLatin1(state)));
            style(steps_[i],pill(accent(s)));
        }
        const auto busy=m.programmerFlag(0),power=m.programmerFlag(6);
        const auto marker=m.marker();
        const auto count=m.completedLatches;
        const char* unavailable=m.supported?"No fresh data":"Unknown";
        text(metrics_[0],QString("Programmer: %1").arg(!busy?unavailable:*busy?"Busy":"Idle"));
        text(metrics_[1],QString("Bias power: %1").arg(!power?unavailable:*power?"ON":"OFF"));
        text(metrics_[2],QString("Live marker: %1").arg(marker?hex(*marker):!m.programmer&&m.supported?QString("No fresh data"):QString("--")));
        text(metrics_[3],QString("Latch count: %1").arg(count?QString::number(qulonglong(*count)):m.supported?QString("No fresh data"):QString("--")));
        const QString statusTip="Live hardware readback. No fresh data means a reply is pending or has expired (2.5 s).";
        for(auto* metric:metrics_)if(metric->toolTip()!=statusTip)metric->setToolTip(statusTip);
        style(metrics_[0],pill(!busy?theme_.muted:*busy?theme_.blue():theme_.green()));
        style(metrics_[1],pill(!power?theme_.muted:*power?theme_.green():theme_.muted));
        style(metrics_[2],pill(!marker?theme_.muted:p.outcome==Step::Complete&&*marker==0xc5&&m.programmerFlag(2)==true?theme_.green():*marker!=0xc5?theme_.orange():theme_.muted));
        style(metrics_[3],pill(theme_.muted));
        auto flag=[&](unsigned i){const auto f=m.programmerFlag(i);return QString(!f?"--":*f?"Yes":"No");};
        const auto t=snapshot_.transport;
        QString transport="No packet status for this request";
        using T=xu5::ProgrammingPhase;
        if(t.phase!=T::Idle){
            const char* phase=t.phase==T::Queued?"Queued":t.phase==T::Sent?"Sent / awaiting echo":t.phase==T::EchoReceived?"Echo received":t.phase==T::Failed?"Failed":"Timed out";
            transport=QString("Packet: %1 | Sequence: %2 | Transport elapsed: %3 ms").arg(QString::fromLatin1(phase),hex(t.sequence)).arg(qulonglong(t.elapsedMs));
            if(!t.detail.empty())transport+=" | "+QString::fromStdString(t.detail);
        }
        const auto diagnostic=transport+"\n"+QString("BUSY: %1 | DONE: %2 | Marker match: %3 | Error: %4 | Overflow: %5 | Readback valid: %6\nBias power: %7 | First latch: %8 | LATCH high: %9 | ENABLE high: %10")
            .arg(flag(0)).arg(flag(1)).arg(flag(2)).arg(flag(3)).arg(flag(4)).arg(flag(5)).arg(flag(6)).arg(flag(7)).arg(flag(8)).arg(flag(9))
            +"\n"+QString("0xC8 programmer: %1 | 0xCC completed latches: %2").arg(m.programmer?hex(*m.programmer,8):QString("--"),count?hex(*count,8):QString("--"))
            +"\nEcho confirms receipt only. Live hardware flags are polled independently; short transitions may not be observed.";
        text(diagnostics_,diagnostic);
    }
public:
    explicit ProgrammingStatusWidget(QWidget* parent=nullptr):QFrame(parent),
        theme_(QApplication::palette().color(QPalette::Window).lightness()<128){
        setObjectName("programmingProgressPanel");setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Maximum);
        auto* layout=new QVBoxLayout(this);layout->setContentsMargins(8,6,8,6);layout->setSpacing(5);
        auto* header=new QHBoxLayout;header->setSpacing(8);
        auto* title=label("Programming progress");title->setStyleSheet("font-weight:600;");
        header->addWidget(title);detail_=label("No programming request.");detail_->setWordWrap(true);
        header->addWidget(detail_,1);outcome_=label("Idle");header->addWidget(outcome_);
        auto* toggle=new QPushButton("Diagnostics +");toggle->setCheckable(true);toggle->setCursor(Qt::PointingHandCursor);
        header->addWidget(toggle);layout->addLayout(header);
        auto* row=new QHBoxLayout;row->setSpacing(5);
        for(auto*& s:steps_){s=label("");s->setAlignment(Qt::AlignCenter);s->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);row->addWidget(s,1);}
        layout->addLayout(row);
        auto* metrics=new QHBoxLayout;metrics->setSpacing(5);
        for(auto*& m:metrics_){m=label("");m->setAlignment(Qt::AlignCenter);metrics->addWidget(m,1);}
        layout->addLayout(metrics);
        diagnostics_=label("");diagnostics_->setWordWrap(true);diagnostics_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(diagnostics_);diagnostics_->hide();
        connect(toggle,&QPushButton::toggled,this,[this,toggle](bool on){diagnostics_->setVisible(on);toggle->setText(on?"Diagnostics -":"Diagnostics +");});
        setTheme(theme_.dark);
    }
    void setTheme(bool dark){
        theme_=Theme(dark);
        style(this,QString("QFrame#programmingProgressPanel {background:%1;border:1px solid %2;border-radius:8px;}")
            .arg(theme_.panel.name(),theme_.border.name()));
        style(detail_,QString("color:%1;font-size:12px;").arg(theme_.muted.name()));
        style(diagnostics_,QString("color:%1;font-size:12px;padding:4px;").arg(theme_.muted.name()));
        render();
    }
    void setProgress(const xu5::ProgrammingProgress& progress){snapshot_=progress;render();}
};
} // namespace guitheme
