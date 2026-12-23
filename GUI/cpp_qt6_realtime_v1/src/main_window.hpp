#pragma once
#include "gui_common.hpp"
#include "application_session.hpp"
#include <QtGui/QCloseEvent>
#include <QtWidgets/QButtonGroup>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QStackedWidget>

namespace xu5 {class DdrPreviewData;}

namespace xu5gui {
class TraceWidget;
class DdrFilePreview;
class RecordingMonitor;
class SignalReplayPage;
class AdcPage;
class SnowballPage;
class MercuryGui : public QMainWindow {
    friend class AdcPage;
    ApplicationSession& session_;
    SpikeUlike& system_;
    QComboBox* mode_{};
    QLineEdit* ip_{};
    QSpinBox* port_{},*localPort_{};
    quint16 activeLocalPort_=0;
    QLabel* connection_{},*counters_{},*tmStatus_{};
    QPushButton *themeButton_{},*connectionIndicator_{};
    std::array<QLabel*,6> healthMetrics_{};
    QLabel* healthNotice_{};
    std::array<QLabel*,14> connectionMetrics_{};
    QLabel* timestampReason_{};
    std::array<QLabel*,4> adcTxMetrics_{};
    void updateConnectionIndicator(const ConnectionStatus& connection);
    int themeMode_=0;
    bool systemDark_=QApplication::styleHints()->colorScheme()==Qt::ColorScheme::Dark;
    void applyTheme();
    QCheckBox* logTelemetry_{},*logRaw_{};
    QDoubleSpinBox* vref_{},*tick_{};
    QComboBox* adcRange_{};
    QTabBar* tabs_{};
    RecordingMonitor* recordingMonitor_{};
    SignalReplayPage* replayPage_{};
    int recordingTab_=-1,replayTab_=-1,experimentTab_=-1;
    QPushButton* openRecordingReplay_{};
    QWidget* buildRecording();
    ChipEditor* chipEditor_{};
    QPlainTextEdit* dacLog_{},*hpuLog_{},*centralLog_{};
    QComboBox *logSource_{},*logDirection_{},*logKind_{};
    std::deque<LogRecord> centralRecords_;
    QLabel *packetStatus_{},*aerRecordStatus_{};
    std::vector<QLabel*> unifiedLabels_;
    std::vector<QPushButton*> unifiedButtons_;
    std::vector<QLabel*> unifiedStateLabels_;
    AdcAcquisitionManager& acquisition_;
    AdcAcquisitionManager::States presentedAcquisition_{};
    void updateAcquisitionUi();
    void startManagedRecording(const std::filesystem::path& path,const RecordingSelection& selection,const std::array<double,4>& scale);
    void addUnifiedRecordingPanel(QVBoxLayout* layout,QWidget* parent,QWidget* extraAction=nullptr);
    void toggleUnifiedRecording();
    bool chooseRecordingSelection(RecordingSelection& selection,bool experiment=false);
    QWidget* buildExperiment();
    void refreshExperimentSetup();
    void styleExperiment();
    void updateExperimentPhase(ExperimentPhase phase,const QString& detail);
    void startExperiment();
    void loadExperimentConfig();
    void saveExperimentConfig();
    ExperimentFile currentExperimentFile()const;
    std::optional<ExperimentFile> importedExperiment_;
    void runExperiment(ExperimentPlan plan,const std::array<double,4>& scale);
    RecordingSelection experimentSelection_;
    QPushButton* experimentProgram_{};
    QSpinBox *experimentSettle_{},*experimentPre_{},*experimentStim_{},*experimentPost_{};
    QLabel *experimentChipSummary_{},*experimentDacSummary_{},*experimentSelectionSummary_{},
           *experimentDuration_{},*experimentPhase_{},*experimentCounts_{},*experimentOutput_{};
    QPushButton* experimentStart_{};
    QLabel *experimentReady_{},*experimentAdcCount_{},*experimentAerCount_{},*experimentRecordingTime_{};
    std::array<QFrame*,4> experimentCards_{};
    std::array<QLabel*,5> experimentStages_{};
    TraceWidget* experimentWaveform_{};
    std::vector<std::uint16_t> experimentPreviewSamples_;
    double experimentPreviewStep_=0,experimentPreviewScale_=0;
    ExperimentPhase experimentUiPhase_=ExperimentPhase::Idle;
    QPushButton *packetButton_{},*aerRecordButton_{};
    bool matchesLog(const LogRecord& r)const;
    void rebuildLog();
    void togglePacketRecording();
    void toggleAerRecording();
    void refreshRecording();
    QComboBox* dacWave_{};
    QDoubleSpinBox *dacFreq_{},*dacAmp_{},*dacOffset_{},*dacDuty_{};
    QSpinBox* dacSamples_{};
    QPushButton* dacReset_{};
    QPlainTextEdit* dacPreview_{};
    TraceWidget* dacPlot_{};
    QStackedWidget* dacPreviewStack_{};
    DdrFilePreview* ddrFilePreview_{};
    QWidget *dacEditor_{},*dacModeSelector_{},*dacPeriodicFields_{},*dacBramFields_{},*dacDutyField_{},
            *dacBramActions_{},*ddrActions_{};
    enum class DacMode {Periodic,Raw,Csv,Designed};
    DacMode dacMode_=DacMode::Periodic;
    QButtonGroup* dacModes_{};
    QComboBox* dacEngine_{};
    struct DdrDraft {QString path;double rate=10000;bool loop=false;};
    std::array<DdrDraft,4> ddrDrafts_{};
    std::shared_ptr<const DdrPreviewData> designedWaveform_;
    void useDesignedWaveform(std::shared_ptr<const DdrPreviewData> data);
    bool dacDdrMode()const{return dacMode_!=DacMode::Periodic||dacEngine_->currentIndex()==1;}
    void selectDacMode(DacMode mode);
    QLabel *dacSelectionSummary_{},*dacConfigSummary_{},*dacCommandSummary_{},*dacValidation_{};
    QPushButton *dacLoadArm_{},*dacLoadStart_{},*dacStartSelected_{},*dacStopSelected_{},*dacStopAll_{},*dacSelectActive_{};
    std::array<QPushButton*,32> dacActivity_{};
    std::array<QPushButton*,4> dacRowSelectors_{};
    QPushButton *dacSelectAll_{},*dacClearSelection_{};
    DacController& dacControl_;
    DacController::Clock::time_point dacNextPaint_{};
    std::uint64_t dacUiRevision_=0;
    bool dacDraftValid_=false;
    QWidget *ddrPanel_{},*ddrFileRow_{},*ddrSamplesField_{},*ddrRateField_{};
    QSpinBox* ddrSamples_{};
    QDoubleSpinBox* ddrRate_{};
    QCheckBox *ddrLoop_{},*ddrAutoRate_{};
    QLineEdit* ddrFile_{};
    QPushButton* ddrBrowse_{},*ddrUpload_{},*ddrQuery_{},*ddrStop_{},*ddrCancel_{};
    QLabel* ddrInfo_{},*ddrStatus_{};
    QProgressBar* ddrProgress_{};
    void refreshDdrPanel();
    void refreshDdrPreview(bool reload=false);
    void uploadDdr();
    void queryDdr();
    void stopDdr(std::uint32_t mask);
    bool ddrAvailable()const{return activeLocalPort_&&system_.supportsDdrPlayback()&&dacControl_.ready();}
    void requireDdrAvailable()const;
    QPointer<QDialog> adcRateDialog_;
    void showAdcRates();

    int dacTab_=-1;
    std::array<AdcPage*,4> adcPages_{};
    QWidget* signalMonitor_{};
    struct CircuitCard {
        QFrame* frame{};
        QToolButton* header{};
        QLabel* count{};
        QPushButton* selectAll{};
        QWidget* body{};
        std::vector<std::size_t> indices;
    };
    std::array<CircuitCard,9> circuitCards_{};
    std::array<QFrame*,5> metricPanels_{};
    std::array<QLabel*,48> signalCircuitLabels_{};
    QLineEdit* signalSearch_{};
    void styleSignalMonitor();
    void filterSignalCircuits();
    void updateCircuitCounts();
    QGridLayout* signalGrid_{};
    QLabel* signalSelectionStatus_{};
    std::array<QPushButton*,48> signalItems_{},signalStartButtons_{};
    std::array<QWidget*,48> signalCards_{};
    std::array<QLabel*,48> signalValues_{},signalStates_{},signalTitles_{};
    std::array<QLabel*,5> signalMetrics_{};
    std::array<std::uint64_t,48> signalPreviousCounts_{};
    std::array<qint64,48> signalLastRxMs_{},signalRequestMs_{};
    QLabel* signalEmpty_{};
    int signalColumns_=2;
    void refreshSignalDashboard();
    void layoutSignalCards();
    void updateSignalSelection();
    void resetSignalAcquisitionUi();
    void setAdcSignalRequests(int adc,std::uint16_t channels);
    void toggleSignalAcquisition(std::size_t i);
    void startSelectedSignals();
    void updateSignalItemLabel(std::size_t i);
    void stopAllSignalAcquisition();
    QTableWidget* regsTable_{},*eventTable_{};
    QLineEdit* hpuAddress_{},*hpuValue_{},*hpuStrobe_{};
    QCheckBox* autoPoll_{};
    QSpinBox* autoPollMs_{};
    QLabel* hpuStatus_{},*paerState_{},*paerDetail_{},*paerReadback_{};
    QLabel* firmwareMonitor_{},*hardwareSummary_{},*hardwareProgram_{},*hardwareCount_{},*dacActivitySummary_{};
    QComboBox* paerProfileChoice_{};
    std::array<QLabel*,19> hardwareDebug_{};
    std::array<QLabel*,32> hardwareDac_{};
    void refreshHardwareMonitor();
    QCheckBox* autoPaer_{};
    QPushButton* paerReapply_{};
    HpuEventMonitor* hpuMonitor_{};
    SnowballPage* snowballPage_{};

    std::uint64_t lastRx_=0;
    qint64 lastCounterMs_=0;
    QElapsedTimer clock_;
    void buildInterface();
    QWidget* buildConnection();
    QWidget* buildSpike();
    QWidget* buildDac();
    QWidget* buildAdc();
    QWidget* buildHpu();
    void refreshDac();
    DacConfig dacEditorConfig()const;
    DacConfig dacConfig()const;
    std::uint32_t dacSelection()const;
    void setDacSelection(std::uint32_t mask);
    void updateDacSelection(bool restore);
    void refreshDacDashboard();
    void resetDacUi();
    void refreshDacController();
    void sendDacLoad(bool start);
    void startSelectedDacs();
    void stopDacs(std::uint32_t mask);
    void sendHpuRead(Byte addr);
    void sendHpuWrite(Byte addr,std::uint32_t data,Byte strobe);
    void refreshHpu();
    void flushLogs();
    void refreshCounters();
    void refreshProgramming();
    void refreshPlots();
protected:
    void closeEvent(QCloseEvent* event)override;
public:
    explicit MercuryGui(ApplicationSession& session);
    bool isOpen()const{return system_.status().requested;}
    bool signalRequested(int adc,int channel)const{
        return (acquisition_.state(adc).requestedChannels&(1u<<(channel-1)))!=0;
    }
    bool canRecordSignal(int adc,int channel)const{
        return system_.status().linkUp&&signalRequested(adc,channel)&&acquisition_.state(adc).commandKnown&&
            (acquisition_.state(adc).commandedPairs&adcSignalPairBit(channel));
    }
    void reconcileSignalRecordings(int adc);
    double fullScale()const{return vref_->value()*(adcRange_->currentIndex()==0?1.0:2.0);}
    void open(){
        if(dacControl_.ddrBusy()){errorBox(this,"Wait for the DDR operation to finish before reconnecting.");return;}
        ConnectionSettings settings{ip_->text().toStdString(),quint16(port_->value()),quint16(localPort_->value()),
                                    mode_->currentText()=="UDP"?Transport::UDP:Transport::TCP};
        if(system_.ddrReservedMask()&&QMessageBox::question(this,"Reconnect with DDR reservations?",
            "DDR waveforms may still run or occupy memory. Stop/release them before reconnecting, or use the same local UDP port for recovery. Continue?",
            QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
        try{session_.connect(settings);activeLocalPort_=settings.localPort;}catch(const std::exception& e){errorBox(this,errorString(e));return;}
        resetDacUi();resetSignalAcquisitionUi();
        if(signalSelectionStatus_)signalSelectionStatus_->setText("Connection requested | Start signals from cards; previous hardware state unknown.");
    }
    void close(){
        if(dacControl_.ddrBusy()){errorBox(this,"Wait for the DDR operation to finish before disconnecting.");return;}
        if(system_.ddrReservedMask()&&QMessageBox::question(this,"Disconnect with DDR reservations?",
            "DDR waveforms are not stopped or released by disconnecting. Use the same UDP endpoint to recover. Continue?",
            QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
        try{session_.disconnect();activeLocalPort_=0;}catch(const std::exception& e){errorBox(this,errorString(e));return;}
        resetDacUi();resetSignalAcquisitionUi();
        if(signalSelectionStatus_)signalSelectionStatus_->setText("Disconnected | Start signals after reconnecting; hardware state unknown.");
    }
};
} // namespace xu5gui
