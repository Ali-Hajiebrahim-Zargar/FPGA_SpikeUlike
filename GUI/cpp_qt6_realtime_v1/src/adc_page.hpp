#pragma once
#include "gui_common.hpp"

namespace xu5gui {
class TraceWidget;
class MercuryGui;
class AdcPage : public QWidget {
    friend class MercuryGui;
    std::vector<int> monitorSelected_;
    bool monitorMode_=false;
    MercuryGui* owner_;
    int source_;
    SpikeUlike& system_;
    std::array<QPushButton*,6> pairs_{};
    QComboBox* channel_{};
    QLabel* status_{};
    QPlainTextEdit* log_{};
    QLabel* recordStatus_{};
    QPushButton *recordButton_{},*stopAllRecordButton_{};
    struct RecordControls {
        int channel; // 0 follows the embedded single-channel selection.
        QPointer<QPushButton> button;
        QPointer<QLabel> status;
    };
    std::vector<RecordControls> recordControls_;
    void toggleRecording();
    void toggleChannelRecording(int channel,QWidget* parent);
    void addRecordingControls(QHBoxLayout* row,QVBoxLayout* panel,QWidget* parent,int channel);
    void refreshRecording();
    struct PlotWindow {QPointer<QDialog> dialog;std::vector<TraceWidget*>plots;std::uint64_t baseline=0;int channel=0;QPointer<AdcDisplayControls> controls;};
    QPointer<QDialog>gridWindow_;
    std::vector<TraceWidget*>gridPlots_;
    std::array<PlotWindow,12> singles_;
    QComboBox *embeddedMode_{};
    std::array<AdcDisplaySettings,12> displaySettings_{};
    std::array<AdcDisplayControls*,12> embeddedControls_{};
    std::array<QPointer<AdcDisplayControls>,12> gridControls_{};
    AdcDisplayControls* embeddedSingleControls_{};
    QStackedWidget* embeddedStack_{};
    QGridLayout* embeddedGrid_{};
    std::array<QWidget*,12> embeddedCards_{};
    std::array<TraceWidget*,12> embeddedPlots_{};
    TraceWidget* embeddedSingle_{};
    QLabel* noChannels_{};
    QPushButton* detachSingle_{};
    int embeddedChannel_=0;
    std::uint32_t lastVisiblePlots_=0;
    std::uint64_t lastCount_=0;
    std::uint64_t lastDrawFrames_=std::numeric_limits<std::uint64_t>::max();
    double lastFullScale_=-1.0;
    int lastVersion_=0;
public:
    AdcPage(MercuryGui*owner,SpikeUlike& system,int source,QWidget*parent=nullptr);
    int source()const{return source_;}
    Byte mask()const{
        Byte mask=0;for(int i=0;i<6;++i)if(pairs_[std::size_t(i)]->isChecked())mask|=Byte(1<<i);
        return mask;
    }
    std::vector<int> selected()const{
        if(monitorMode_)return monitorSelected_;
        std::vector<int> out;
        for(int i=0;i<6;++i){
            if(pairs_[std::size_t(i)]->isChecked()){
                out.push_back(i+1);
                out.push_back(i+7);
            }
        }
        return out;
    }
    // Monitor selection is independent of the physical pair mask.
    void setMonitorSelection(const std::vector<int>& channels,Byte mask){
        monitorSelected_=channels;
        for(int i=0;i<6;++i){
            const QSignalBlocker blocker(pairs_[std::size_t(i)]);
            pairs_[std::size_t(i)]->setChecked(mask&(1u<<i));
        }
        setCombo();
    }
    void sendCommand();
    void openGrid();
    void openSingle(int ch,bool restart);
    void refresh(double fullScale);
    void log(const QString&line){addLine(log_,line);}
    void clearCapture();
    void clearChannelCapture(int ch);
private:
    void clearChannelViews(int ch);
    void bindDisplayControls(AdcDisplayControls* controls,TraceWidget* plot,int channel);
    void syncDisplaySettings(int channel,AdcDisplayControls* origin,bool dotsOnly=false);
    void setCombo();
    void updateEmbeddedLayout();
    void invalidatePlots(){lastDrawFrames_=std::numeric_limits<std::uint64_t>::max();}
};
} // namespace xu5gui
