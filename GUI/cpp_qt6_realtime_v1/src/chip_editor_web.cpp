#include "chip_editor.hpp"
#include "experiment_config.hpp"
#include "programming_status_widget.hpp"
#include "configuration_editor.hpp"
#include "config_decimal.hpp"
#include <QtCore/QDir>
#include <QtCore/QByteArray>
#include <QtCore/QObject>
#include <QtCore/QSaveFile>
#include <QtCore/QUrl>
#include <QtGui/QClipboard>
#include <QtGui/QTextDocument>
#include <QtWidgets/QApplication>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>
#include <QtWebChannel/QWebChannel>
#include <QtWebEngineCore/QWebEnginePage>
#include <QtWebEngineCore/QWebEngineSettings>
#include <QtWebEngineWidgets/QWebEngineView>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace {
namespace json=boost::json;
using spikeulike::Block;
using spikeulike::ConfigurationEditor;
constexpr std::array<Block,6> blocks{Block::Buffers,Block::Taxels,Block::SaPad,Block::Paer,Block::Voltages,Block::Biases};
const std::array<std::string,6> names{"Buffers","Taxel","SA direct pad connection","PAER Encoder","Voltage Generator","Bias Generator"};
struct Field {const char* label;const char* key;bool invert=false;};
std::vector<Field> fields(Block b){
    switch(b){
    case Block::Buffers:return {{"Output buffer enabled","output_buffer_enabled"}};
    case Block::Taxels:return {{"FA gain","fa_gain"},{"SA gain","sa_gain"},{"FA disabled","fa_enabled",true},{"SA disabled","sa_enabled",true},{"SA sweep up","sa_sweep_up"},{"AER disabled","aer_enabled",true},{"Pseudo-resistor disabled","pseudo_enabled",true},{"ACE disabled","ace_enabled",true}};
    case Block::SaPad:return {{"SA direct pad enabled","sa_direct_pad"}};
    case Block::Paer:return {{"bit_0","bit_0"},{"bit_1","bit_1"},{"bit_2","bit_2"},{"bit_3","bit_3"},{"bit_4","bit_4"}};
    case Block::Voltages:return {{"Target voltage (V)","voltage"},{"Buffer enabled","buffer"}};
    case Block::Biases:return {{"Target current (A)","current"},{"Transistor type","type"}};
    }
    throw std::invalid_argument("Unknown block");
}
std::string str(const json::value& v){return std::string(v.as_string());}
QString q(const std::string& s){return QString::fromStdString(s);}
std::filesystem::path fsPath(const QString& s){return std::filesystem::u8path(s.toUtf8().constData());}
std::string webUnitName(const spikeulike::Configuration& c,Block b,std::size_t u){
    if(b==Block::Paer)return "PAER";
    if(b==Block::SaPad)return "SA pad";
    if(b==Block::Buffers)return "buf_"+std::to_string(u+1);
    return spikeulike::unitName(c,b,u);
}
std::size_t count(const spikeulike::Configuration& c,Block b){return b==Block::Buffers?23:spikeulike::unitCount(c,b);}
std::string fieldName(const spikeulike::BitRecord& r){
    if(r.block==Block::Taxels){
        if(r.field=="AER switch")return "AER Switch";
        if(r.field=="FA")return "FA / Circuit Disable";
        if(r.field=="SA")return "SA / Circuit Disable";
        if(r.field=="FA gain")return "FA / Amplifier";
        if(r.field=="SA gain")return "SA / Amplifier";
        if(r.field=="SA sweep")return "SA / Bit Polarity";
        if(r.field=="Pseudo-resistor")return "Pseudo-Resistor Enable";
        if(r.field=="ACE")return "ACE Enable";
    }
    if(r.block==Block::Buffers)return "Buffer Bit";
    if(r.block==Block::Paer)return "PAER bits";
    if(r.block==Block::SaPad)return "SA Pad Connection Bit";
    if(r.block==Block::Voltages)return r.field=="Buffer"?"Buffers":"Voltage Ladder";
    if(r.block==Block::Biases)return std::string(r.unit==0?"Drive Block / ":"Biases Block / ")+r.field;
    return r.field;
}
std::string bitLabel(const spikeulike::BitRecord& r){
    if(r.block==Block::Buffers)return "Enable";
    if(r.block==Block::Taxels && (r.field=="FA gain"||r.field=="SA gain"))
        return std::string(r.label[0]=='b'?"denominator (b)":"numerator (a)")+r.label.substr(1);
    if(r.block==Block::Taxels && (r.field=="FA"||r.field=="SA"))return "Control";
    if(r.block==Block::Biases && r.field=="NMOS/PMOS")return "Type";
    return r.label;
}
double number(const json::value& v){return v.is_number()?v.to_number<double>():spikeulike::parseConfigDecimal(str(v));}
double supply(const spikeulike::Configuration& c,const char* key){auto* v=c.global.if_contains(key);return v?number(*v):1.8;}
unsigned lsb(const std::string& bits,std::size_t start,int n){
    unsigned code=0;for(int i=0;i<n;++i)if(bits.at(start+i)=='1')code|=1u<<i;return code;
}
double current(const std::string& s){
    const std::string units="fpnum"; const std::array<double,5> factors{1e-15,1e-12,1e-9,1e-6,1e-3};
    return spikeulike::parseConfigDecimal(s.substr(0,s.size()-1), "Invalid current")*factors.at(units.find(s.back()));
}
json::object idealResults(const ConfigurationEditor& model){
    const auto& c=model.config();const auto& bits=model.bits();
    std::array<double,8> caps{1,1,2,4,8,16,32,64};
    if(auto* v=c.global.if_contains("capacitances_array"))for(std::size_t i=0;i<8;++i)caps[i]=number(v->as_array().at(i));
    auto ratio=[&](std::size_t start)->json::value{
        double a=0,b=0;for(int i=0;i<8;++i){if(bits.at(start+2*i)=='1')b+=caps[7-i];if(bits.at(start+2*i+1)=='1')a+=caps[7-i];}
        return b?json::value(a/b):json::value(nullptr);
    };
    std::vector<std::pair<double,std::string>> masters;
    const json::array defaults{"70p","550p","4.45n","35n","0.28u","2.25u"};
    auto* v=c.global.if_contains("master_currents");
    for(const auto& m:v?v->as_array():defaults){auto s=str(m);masters.emplace_back(current(s),s);}
    std::sort(masters.begin(),masters.end());
    json::object taxels,voltages,biases;
    for(const auto& r:model.layout()){
        if(r.block==Block::Taxels && r.field=="AER switch"){
            taxels[webUnitName(c,r.block,r.unit)]=json::object{{"Ideal FA gain",ratio(r.index+2)},{"Ideal SA gain",ratio(r.index+18)}};
        }else if(r.block==Block::Voltages && r.field=="Buffer"){
            unsigned code=lsb(bits,r.index+1,8);
            for(int shift:{1,2,4})code^=(code<<shift)&255u;
            voltages[webUnitName(c,r.block,r.unit)]=json::object{{"Ideal voltage (V)",supply(c,"vdda")*code/255.0},{"DAC code",code}};
        }else if(r.block==Block::Biases && r.field=="NMOS/PMOS"){
            const unsigned fraction=lsb(bits,r.index+1,8),master=lsb(bits,r.index+9,3);
            if(master<masters.size())biases[webUnitName(c,r.block,r.unit)]=json::object{{"Master current",masters[master].second},{"Ideal current (A)",masters[master].first*fraction/256.0},{"Current fraction",fraction}};
        }
    }
    return {{"Taxel",std::move(taxels)},{"Voltage Generator",std::move(voltages)},{"Bias Generator",std::move(biases)}};
}
class LocalPage final:public QWebEnginePage {
public:using QWebEnginePage::QWebEnginePage;
protected:
    bool acceptNavigationRequest(const QUrl& url,NavigationType,bool) override {
        return url.scheme()=="qrc" && url.path().startsWith("/spikeulike/");
    }
};
} // namespace

class ChipBridge final:public QObject {
    Q_OBJECT
public:
    ChipBridge(QWidget* parent,ChipEditor::Program p,QPlainTextEdit* log)
        :QObject(parent),owner(parent),program(std::move(p)),log(log){}
    ConfigurationEditor model;
    QString directory,lastQueued,embeddedSource;
    bool programmingBusy=false;
    void load(const QString& path){model.load(fsPath(path));directory=path;embeddedSource.clear();log->appendPlainText("Loaded "+path);}
    Q_INVOKABLE QString request(const QString& action,const QString& payload){
        try{
            if(!model.ready())throw std::runtime_error("No valid configuration loaded");
            auto args=json::parse(payload.toStdString()).as_object();
            if(action=="state")return reply({},true);
            if(action=="update"){
                const auto blockName=str(args.at("block"));
                auto it=std::find(names.begin(),names.end(),blockName);
                if(it==names.end())throw std::invalid_argument("Unknown block");
                const Block b=blocks[std::size_t(it-names.begin())];
                const auto label=str(args.at("field"));const auto fs=fields(b);
                auto f=std::find_if(fs.begin(),fs.end(),[&](const Field& x){return label==x.label;});
                if(f==fs.end())throw std::invalid_argument("Unknown field");
                std::vector<std::size_t> targets;
                for(const auto& unit:args.at("units").as_array()){
                    const auto name=str(unit);bool found=false;
                    for(std::size_t i=0;i<count(model.config(),b);++i)if(webUnitName(model.config(),b,i)==name){
                        targets.push_back(i);found=true;break;
                    }
                    if(!found)throw std::invalid_argument("Unknown instance");
                }
                auto value=args.at("value");if(f->invert)value=!value.as_bool();
                model.edit(b,targets,f->key,value);return reply({},true);
            }
            if(action=="undo"){model.undo();return reply({},true);}
            if(action=="redo"){model.redo();return reply({},true);}
            if(action=="reset"){model.reset();return reply({},true);}
            if(action=="program"){
                if(programmingBusy)throw std::runtime_error("Programming already in progress");
                program(model.bits());lastQueued=q(model.bits());
                const QString msg="Programming command queued. Hardware completion not confirmed.";
                log->appendPlainText(msg);return reply(msg,true);
            }
            if(action=="save"){
                const auto parent=QFileDialog::getExistingDirectory(owner,"Choose parent directory",directory);
                if(parent.isEmpty())return reply("Save cancelled.");
                bool ok=false;const auto name=QInputDialog::getText(owner,"Save configuration","New directory name:",QLineEdit::Normal,"configuration",&ok).trimmed();
                if(!ok||name.isEmpty())return reply("Save cancelled.");
                if(name=="."||name==".."||name.contains('/')||name.contains('\\'))throw std::invalid_argument("Enter a directory name, not a path");
                const auto dest=QDir(parent).filePath(name);model.save(fsPath(dest));return reply("Saved configuration to "+dest);
            }
            if(action=="copy"||action=="export"){
                const auto bits=str(args.at("bits"));
                if(bits.empty()||bits.size()>3371||bits.find_first_not_of("01")!=std::string::npos)throw std::invalid_argument("Invalid binary sequence");
                if(action=="copy"){QApplication::clipboard()->setText(q(bits));return reply("Copied bits.");}
                const auto filename=QFileDialog::getSaveFileName(owner,"Export bits",QDir(directory).filePath(q(str(args.at("filename")))),"Text (*.txt)");
                if(filename.isEmpty())return reply("Export cancelled.");
                QSaveFile file(filename);auto data=QByteArray::fromStdString(bits+"\n");
                if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit())throw std::runtime_error("Cannot write bit file");
                return reply("Exported bits.");
            }
            throw std::invalid_argument("Unknown action");
        }catch(const std::exception& e){return q(json::serialize(json::object{{"error",e.what()}}));}
    }
private:
    QWidget* owner;
    ChipEditor::Program program;
    QPlainTextEdit* log;
    QString reply(const QString& message={},bool includeState=false){
        json::object result{{"message",message.toStdString()}};
        if(includeState)result["state"]=state();
        return q(json::serialize(result));
    }
    json::object state(){
        const auto& c=model.config();json::array records;records.reserve(model.layout().size());
        for(const auto& r:model.layout()){
            const auto u=r.block==Block::Buffers?r.index:r.unit;
            records.push_back(json::object{{"index",r.index},{"block",names[std::size_t(r.block)]},{"unit",webUnitName(c,r.block,u)},{"field",fieldName(r)},{"label",bitLabel(r)},{"value",std::string(1,model.bits().at(r.index))},{"path",nullptr}});
        }
        json::object parameters;
        for(auto b:blocks){
            json::object units;
            for(std::size_t i=0;i<count(c,b);++i){
                json::object params;
                for(const auto& f:fields(b)){
                    auto v=spikeulike::parameter(c,b,i,f.key);
                    if(f.invert)v=!v.as_bool();
                    params[f.label]=std::move(v);
                }
                units[webUnitName(c,b,i)]=std::move(params);
            }
            parameters[names[std::size_t(b)]]=std::move(units);
        }
        const QString status=lastQueued.isEmpty()?"No command queued.":lastQueued==q(model.bits())?"Matches last queued chain.":"Differs from last queued chain.";
        return {{"config",(embeddedSource.isEmpty()?directory:embeddedSource).toStdString()},{"vdda",supply(c,"vdda")},{"vddd",supply(c,"vddd")},{"records",std::move(records)},{"sequence",model.bits()},{"baseline",model.baselineBits()},{"parameters",std::move(parameters)},{"results",idealResults(model)},{"editable",true},{"dirty",model.dirty()},{"can_undo",model.canUndo()},{"can_redo",model.canRedo()},{"program_status",status.toStdString()}};
    }
};

struct ChipEditor::Impl {
    ChipEditor* self;
    QWebEngineView* view;
    ChipBridge* bridge;
    QPlainTextEdit* log;
    QLabel* path;
    guitheme::ProgrammingStatusWidget* programStatus;
    QPushButton* reload;
    bool dark=false;
    Impl(ChipEditor* owner,Program callback):self(owner){
        auto* layout=new QVBoxLayout(self);layout->setContentsMargins(0,0,0,0);
        auto* toolbar=new QHBoxLayout;
        auto* open=new QPushButton("Open configuration");reload=new QPushButton("Reload");
        path=new QLabel;path->setTextFormat(Qt::PlainText);path->setWordWrap(true);
        toolbar->addWidget(open);toolbar->addWidget(reload);toolbar->addWidget(path,1);layout->addLayout(toolbar);
        log=new QPlainTextEdit;log->setReadOnly(true);log->document()->setMaximumBlockCount(1000);log->setMaximumHeight(140);log->hide();
        view=new QWebEngineView(self);auto* page=new LocalPage(view);view->setPage(page);
        QObject::connect(view,&QWebEngineView::loadFinished,self,[this](bool ok){if(ok)applyTheme();});
        page->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls,false);
        page->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls,false);
        bridge=new ChipBridge(self,std::move(callback),log);
        auto* channel=new QWebChannel(page);channel->registerObject("chip",bridge);page->setWebChannel(channel);
        programStatus=new guitheme::ProgrammingStatusWidget;layout->addWidget(programStatus);
        layout->addWidget(view,1);
        auto* toggle=new QPushButton("Show programming log");toggle->setCheckable(true);layout->addWidget(toggle,0,Qt::AlignLeft);layout->addWidget(log);
        QObject::connect(toggle,&QPushButton::toggled,self,[this,toggle](bool on){log->setVisible(on);toggle->setText(on?"Hide programming log":"Show programming log");});
        QObject::connect(open,&QPushButton::clicked,self,[this](){auto dir=QFileDialog::getExistingDirectory(self,"Open configuration",bridge->directory);if(!dir.isEmpty()&&confirm())load(dir);});
        QObject::connect(reload,&QPushButton::clicked,self,[this](){if(confirm())reloadSource();});
    }
    void applyTheme(){view->page()->runJavaScript(dark?"document.documentElement.dataset.theme=\'dark\'":"document.documentElement.dataset.theme=\'light\'");}
    bool confirm(){return !bridge->model.dirty()||QMessageBox::question(self,"Discard edits?","Discard working edits and reload the source configuration?")==QMessageBox::Yes;}
    void load(const QString& dir,bool propagate=false){
        try{bridge->load(dir);path->setText(dir);}
        catch(const std::exception& e){if(propagate)throw;path->setText(bridge->model.ready()?(bridge->embeddedSource.isEmpty()?bridge->directory:bridge->embeddedSource):"No configuration loaded");QMessageBox::warning(self,"Configuration load",QString::fromUtf8(e.what()));}
        reload->setEnabled(bridge->model.ready());
        view->load(QUrl("qrc:/spikeulike/index.html"));
    }
    void loadEmbedded(const QJsonObject& snapshot,const std::filesystem::path& file){
        bridge->model.load(xu5::experimentjson::chipFromSnapshot(snapshot));
        bridge->directory=xu5::experimentjson::qpath(file.parent_path());
        bridge->embeddedSource=xu5::experimentjson::qpath(file);
        path->setText("Embedded: "+bridge->embeddedSource);
        log->appendPlainText("Loaded "+bridge->embeddedSource);
        reload->setEnabled(true);
        view->load(QUrl("qrc:/spikeulike/index.html"));
    }
    void reloadSource(){
        if(bridge->embeddedSource.isEmpty()){load(bridge->directory);return;}
        try{
            bridge->model.reload();
            view->load(QUrl("qrc:/spikeulike/index.html"));
        }catch(const std::exception& e){QMessageBox::warning(self,"Configuration load",QString::fromUtf8(e.what()));}
    }
};
ChipEditor::ChipEditor(const QString& directory,Program program,QWidget* parent)
    :QWidget(parent),ui_(std::make_unique<Impl>(this,std::move(program))){ui_->load(directory);}
ChipEditor::~ChipEditor()=default;
std::string ChipEditor::programmingBits()const{
    if(!ui_->bridge->model.ready())throw std::runtime_error("No valid chip configuration loaded");
    return ui_->bridge->model.bits();
}
QJsonObject ChipEditor::configurationSnapshot()const{
    if(!ui_->bridge->model.ready())throw std::runtime_error("No valid chip configuration loaded");
    return xu5::experimentjson::chipSnapshot(ui_->bridge->model.config());
}
void ChipEditor::saveConfiguration(const std::filesystem::path& directory)const{ui_->bridge->model.save(directory);}
bool ChipEditor::loadConfiguration(const std::filesystem::path& directory){
    if(!ui_->confirm())return false;
    ui_->load(xu5::experimentjson::qpath(directory),true);return true;
}
bool ChipEditor::loadConfiguration(const QJsonObject& snapshot,const std::filesystem::path& experimentFile){
    if(!ui_->confirm())return false;
    ui_->loadEmbedded(snapshot,experimentFile);return true;
}
void ChipEditor::setTheme(bool dark){ui_->dark=dark;ui_->applyTheme();ui_->programStatus->setTheme(dark);}
void ChipEditor::appendLog(const QString& text){ui_->log->appendPlainText(text);}
void ChipEditor::setProgrammingStatus(const xu5::ProgrammingProgress& progress){
    ui_->programStatus->setProgress(progress);
    ui_->bridge->programmingBusy=xu5::presentProgramming(progress).inProgress;
}

#include "chip_editor_web.moc"
