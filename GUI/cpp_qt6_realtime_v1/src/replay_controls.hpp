#pragma once
#include <QtWidgets/QLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QWidget>
#include <QtGui/QPainter>
#include <QtCore/QRectF>
#include <algorithm>
#include <cmath>
#include <vector>

namespace xu5 {
// Small replay toolbars wrap as soon as the controls no longer fit at their
// natural (style/font-dependent) sizes. No fixed pixel widths for buttons.
class ReplayFlowLayout final : public QLayout {
    std::vector<QLayoutItem*> items_;
    int gap_;
    struct Entry {QLayoutItem* item;QSize size;};
    int arrange(const QRect& geometry,bool place)const{
        const auto m=contentsMargins();
        const int available=std::max(0,geometry.width()-m.left()-m.right());
        std::vector<Entry> row;
        int used=0,rowHeight=0,y=geometry.y()+m.top();
        auto flush=[&](){
            if(row.empty())return;
            int x=geometry.x()+m.left();
            const int spare=std::max(0,available-used);
            int expanding=0;
            for(const auto& e:row)if(e.item->expandingDirections()&Qt::Horizontal)++expanding;
            int extraLeft=spare,remaining=expanding;
            for(const auto& e:row){
                int extra=0;
                if((e.item->expandingDirections()&Qt::Horizontal)&&remaining){
                    extra=extraLeft/remaining;extraLeft-=extra;--remaining;
                }
                const int w=e.size.width()+extra;
                if(place){
                    const QRect bounds(x,y+(rowHeight-e.size.height())/2,w,e.size.height());
                    if(auto* widget=e.item->widget())widget->setGeometry(bounds);
                    else e.item->setGeometry(bounds);
                }
                x+=w+gap_;
            }
            y+=rowHeight+gap_;row.clear();used=0;rowHeight=0;
        };
        for(auto* item:items_){
            if(item->isEmpty())continue;
            const QSize minimum=item->minimumSize();
            QSize size=item->sizeHint().expandedTo(minimum).boundedTo(item->maximumSize());
            // Flexible labels may elide, but interactive controls are never
            // compressed below their own preferred/minimum width.
            if(item->expandingDirections()&Qt::Horizontal)
                size.setWidth(std::max(minimum.width(),std::min(size.width(),available)));
            if(!row.empty()&&used+gap_+size.width()>available)flush();
            if(!row.empty())used+=gap_;
            used+=size.width();rowHeight=std::max(rowHeight,size.height());row.push_back({item,size});
        }
        flush();
        return std::max(0,y-geometry.y()-m.top()-gap_)+m.top()+m.bottom();
    }
public:
    explicit ReplayFlowLayout(int gap=5):gap_(gap){setContentsMargins(0,0,0,0);setSpacing(gap);}
    ~ReplayFlowLayout()override{while(auto* item=takeAt(0))delete item;}
    void addItem(QLayoutItem* item)override{
        if(auto* widget=item->widget())widget->setAttribute(Qt::WA_LayoutUsesWidgetRect);
        items_.push_back(item);invalidate();
    }
    int count()const override{return int(items_.size());}
    QLayoutItem* itemAt(int i)const override{return i>=0&&i<count()?items_[std::size_t(i)]:nullptr;}
    QLayoutItem* takeAt(int i)override{
        if(i<0||i>=count())return nullptr;
        auto it=items_.begin()+i;auto* item=*it;items_.erase(it);invalidate();return item;
    }
    Qt::Orientations expandingDirections()const override{return {};}
    bool hasHeightForWidth()const override{return true;}
    int heightForWidth(int w)const override{return arrange(QRect(0,0,w,0),false);}
    QSize minimumSize()const override{
        QSize result(0,0);
        for(auto* item:items_)if(!item->isEmpty()){
            // A non-expanding group should not be allocated less than its hint.
            const auto s=item->sizeHint().expandedTo(item->minimumSize()).boundedTo(item->maximumSize());
            result=result.expandedTo(s);
        }
        const auto m=contentsMargins();return result+QSize(m.left()+m.right(),m.top()+m.bottom());
    }
    QSize sizeHint()const override{
        int width=0,height=0,n=0;
        for(auto* item:items_)if(!item->isEmpty()){
            const auto s=item->sizeHint().expandedTo(item->minimumSize());
            width+=s.width();height=std::max(height,s.height());++n;
        }
        const auto m=contentsMargins();
        return {width+std::max(0,n-1)*gap_+m.left()+m.right(),height+m.top()+m.bottom()};
    }
    void setGeometry(const QRect& rect)override{QLayout::setGeometry(rect);arrange(rect,true);}
};

class ReplayElidedLabel final : public QLabel {
    int preferred_;
public:
    explicit ReplayElidedLabel(const QString& text,int preferred=250):QLabel(text),preferred_(preferred){
        setAttribute(Qt::WA_LayoutUsesWidgetRect);
        setTextFormat(Qt::PlainText);setProperty("visualRole",QString("muted"));
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    }
    QSize sizeHint()const override{
        auto s=QLabel::sizeHint();s.setWidth(std::min(preferred_,s.width()));return s;
    }
    QSize minimumSizeHint()const override{return {0,QLabel::sizeHint().height()};}
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setPen(palette().color(QPalette::WindowText));p.setFont(font());
        const auto r=contentsRect();p.drawText(r,Qt::AlignLeft|Qt::AlignVCenter,
            fontMetrics().elidedText(text(),Qt::ElideRight,r.width()));
    }
};

// A replay zoom changes only the horizontal domain. Use the same normalized
// interval in every synchronized plot, including grid cells with different widths.
inline QRectF replayZoomSelection(const QRectF& origin,const QRectF& target,double startX,double currentX){
    if(origin.width()<=0||target.width()<=0||target.height()<=0)return {};
    const auto fraction=[&](double x){return std::clamp((x-origin.left())/origin.width(),0.,1.);};
    const double a=fraction(startX),b=fraction(currentX);
    return {target.left()+std::min(a,b)*target.width(),target.top(),
            std::abs(a-b)*target.width(),target.height()};
}
} // namespace xu5
