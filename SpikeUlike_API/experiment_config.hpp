#pragma once
#include "experiment_controller.hpp"
#include "programming_chain.hpp"
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>
#include <cmath>
#include <filesystem>
#include <optional>
#include <limits>

namespace xu5 {
namespace experimentjson {
inline QString qpath(const std::filesystem::path& p){return QString::fromUtf8(p.u8string().c_str());}
inline std::filesystem::path path(const QString& s){return std::filesystem::u8path(s.toUtf8().constData());}
inline QJsonValue required(const QJsonObject& o,const char* key){
    const auto v=o.value(QString::fromLatin1(key));
    if(v.isUndefined()||v.isNull())throw std::invalid_argument(std::string("Missing field: ")+key);
    return v;
}
inline QJsonObject object(const QJsonValue& v,const char* key){
    if(!v.isObject())throw std::invalid_argument(std::string("Expected object: ")+key);
    return v.toObject();
}
inline QJsonArray array(const QJsonValue& v,const char* key){
    if(!v.isArray())throw std::invalid_argument(std::string("Expected array: ")+key);
    return v.toArray();
}
inline QString string(const QJsonValue& v,const char* key){
    if(!v.isString()||v.toString().trimmed().isEmpty())throw std::invalid_argument(std::string("Expected nonempty string: ")+key);
    return v.toString();
}
inline double real(const QJsonValue& v,const char* key,double lo,double hi){
    const auto n=v.toDouble(std::numeric_limits<double>::quiet_NaN());
    if(!v.isDouble()||!std::isfinite(n)||n<lo||n>hi)throw std::invalid_argument(std::string("Out of range: ")+key);
    return n;
}
inline int integer(const QJsonValue& v,const char* key,int lo,int hi){
    const auto n=real(v,key,lo,hi);
    if(std::floor(n)!=n)throw std::invalid_argument(std::string("Expected integer: ")+key);
    return int(n);
}
inline bool boolean(const QJsonValue& v,const char* key){
    if(!v.isBool())throw std::invalid_argument(std::string("Expected boolean: ")+key);
    return v.toBool();
}
inline void keys(const QJsonObject& o,std::initializer_list<const char*> allowed){
    for(auto i=o.begin();i!=o.end();++i){
        bool known=false;for(auto k:allowed)if(i.key()==QString::fromLatin1(k)){known=true;break;}
        if(!known)throw std::invalid_argument("Unknown field: "+i.key().toStdString());
    }
}
inline QJsonObject read(const std::filesystem::path& p){
    QFile file(qpath(p));if(!file.open(QIODevice::ReadOnly))throw std::runtime_error("Cannot open experiment configuration: "+p.u8string());
    if(file.size()>16*1024*1024)throw std::runtime_error("Experiment configuration exceeds 16 MB");
    QJsonParseError error;const auto doc=QJsonDocument::fromJson(file.readAll(),&error);
    if(error.error!=QJsonParseError::NoError||!doc.isObject())throw std::invalid_argument("Invalid experiment JSON: "+error.errorString().toStdString());
    return doc.object();
}
inline void write(const std::filesystem::path& p,const QJsonObject& o){
    QSaveFile file(qpath(p));const auto bytes=QJsonDocument(o).toJson();
    if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())throw std::runtime_error("Cannot save experiment configuration");
}
inline QString waveName(Wave wave){
    switch(wave){case Wave::Sine:return "sine";case Wave::Cosine:return "cosine";case Wave::Pulse:return "pulse";case Wave::Triangle:return "triangle";}
    throw std::invalid_argument("Unknown waveform");
}
inline Wave wave(const QString& name){
    for(auto w:{Wave::Sine,Wave::Cosine,Wave::Pulse,Wave::Triangle})if(name==waveName(w))return w;
    throw std::invalid_argument("Unknown waveform: "+name.toStdString());
}
inline QJsonObject chipSnapshot(const spikeulike::Configuration& c){
    // Retain original ordered arrays and configuration values.
    const boost::json::object root{{"global",c.global},{"biases",c.biases},{"voltages",c.voltages},{"taxels",c.taxels}};
    const auto encoded=boost::json::serialize(root);
    return QJsonDocument::fromJson(QByteArray::fromStdString(encoded)).object();
}
inline spikeulike::Configuration chipFromSnapshot(const QJsonObject& snapshot){
    keys(snapshot,{"global","biases","voltages","taxels"});
    (void)object(required(snapshot,"global"),"global");
    (void)array(required(snapshot,"biases"),"biases");
    (void)array(required(snapshot,"voltages"),"voltages");
    (void)array(required(snapshot,"taxels"),"taxels");
    const auto decoded=boost::json::parse(QJsonDocument(snapshot).toJson(QJsonDocument::Compact).toStdString()).as_object();
    return {decoded.at("global").as_object(),decoded.at("biases").as_array(),
            decoded.at("voltages").as_array(),decoded.at("taxels").as_array()};
}
inline QJsonObject acquisition(const RecordingSelection& selection,const std::array<double,4>& scale){
    QJsonArray adc,aer,scales;
    for(int a=1;a<=4;++a){
        QJsonArray channels;for(int ch=1;ch<=12;++ch)if(selection.adcChannels[a-1]&(1u<<(ch-1)))channels.append(ch);
        if(!channels.isEmpty())adc.append(QJsonObject{{"adc",a},{"channels",channels}});
        scales.append(scale[a-1]);
    }
    for(int i=0;i<AerAddressCount;++i)if(selection.aerAddresses.test(std::size_t(i)))aer.append(i);
    return {{"adc",adc},{"aer_addresses",aer},{"adc_full_scale_v",scales}};
}
inline void prefixValid(const QString& s){
    if(s.size()>100||s=="."||s=="..")throw std::invalid_argument("Invalid output prefix");
    for(auto c:s){
        const auto u=c.unicode();
        if(!((u>='a'&&u<='z')||(u>='A'&&u<='Z')||(u>='0'&&u<='9')||u=='_'||u=='-'))
            throw std::invalid_argument("Output prefix must contain only ASCII letters, digits, underscores or hyphens");
    }
}
}
struct ExperimentFile {
    ExperimentPlan plan;
    QString name="Experiment",prefix="experiment";
    std::filesystem::path chipDirectory,outputDirectory;
    std::array<double,4> scale{{0,0,0,0}};
    QJsonObject protocol;
    static ExperimentFile load(const std::filesystem::path& file){
        using namespace experimentjson;
        const auto root=read(file);ExperimentFile e;
        keys(root,{"schema_version","name","programming","acquisition","stimulation","timing","output"});
        const auto version=integer(required(root,"schema_version"),"schema_version",1,2);
        if(root.contains("name"))e.name=string(root.value("name"),"name");
        const auto base=std::filesystem::absolute(file).parent_path();
        const auto p=object(required(root,"programming"),"programming");
        keys(p,{"enabled","configuration","settling_ms"});
        e.plan.program=boolean(required(p,"enabled"),"enabled");
        e.plan.settleMs=integer(required(p,"settling_ms"),"settling_ms",0,3600000);
        if(e.plan.program){
            spikeulike::Configuration c;
            if(version==1){
                e.chipDirectory=(base/path(string(required(p,"configuration"),"configuration"))).lexically_normal();
                c=spikeulike::Configuration::load(e.chipDirectory);
            }else c=chipFromSnapshot(object(required(p,"configuration"),"configuration"));
            e.plan.bits=spikeulike::generateBitSequence(c);(void)packProgrammingBits(e.plan.bits);
            e.plan.chipConfiguration=chipSnapshot(c);
        }
        const auto a=object(required(root,"acquisition"),"acquisition");
        keys(a,{"adc","adc_signals","aer","aer_addresses","adc_full_scale_v"});
        if(a.contains("adc"))for(const auto v:array(a.value("adc"),"adc")){
            const auto item=object(v,"adc entry");keys(item,{"adc","channels"});
            const int id=integer(required(item,"adc"),"adc",1,4);
            for(const auto ch:array(required(item,"channels"),"channels"))e.plan.selection.addAdcChannel(id,integer(ch,"channel",1,12));
        }
        if(a.contains("adc_signals"))for(const auto v:array(a.value("adc_signals"),"adc_signals"))
            e.plan.selection.addAdcSignal(string(v,"signal").toStdString());
        if(a.contains("aer_addresses"))for(const auto v:array(a.value("aer_addresses"),"aer_addresses"))
            e.plan.selection.addAerAddress(integer(v,"address",0,AerAddressCount-1));
        if(a.contains("aer"))for(const auto v:array(a.value("aer"),"aer")){
            const auto item=object(v,"aer entry");keys(item,{"taxel","circuits"});
            const int taxel=integer(required(item,"taxel"),"taxel",1,AerTaxelCount);
            for(const auto c:array(required(item,"circuits"),"circuits")){
                const auto n=string(c,"circuit");
                if(n=="FA"){e.plan.selection.addAerTaxel(taxel,{AerCircuit::FAEbb,AerCircuit::FAFlood});continue;}
                bool found=false;for(std::size_t i=0;i<AerCircuitNames.size();++i){
                    const auto label=AerCircuitNames[i];
                    if(n==QString::fromLatin1(label.data(),int(label.size()))){
                        e.plan.selection.addAerAddress(aerAddress(taxel,static_cast<AerCircuit>(i)));found=true;break;
                    }
                }
                if(!found)throw std::invalid_argument("Unknown AER circuit: "+n.toStdString());
            }
        }
        e.plan.selection.validate();
        if(a.contains("adc_full_scale_v")){
            const auto v=a.value("adc_full_scale_v");
            if(v.isArray()){
                const auto arr=v.toArray();if(arr.size()!=4)throw std::invalid_argument("Expected four ADC full scales");
                for(int i=0;i<4;++i)e.scale[i]=real(arr.at(i),"adc_full_scale_v",0,100);
            }else e.scale.fill(real(v,"adc_full_scale_v",0,100));
        }
        const auto s=object(required(root,"stimulation"),"stimulation");
        keys(s,{"dac","channel","waveform","frequency_hz","amplitude_v","offset_v","samples_per_cycle","full_scale_v","pulse_duty_pct"});
        auto& d=e.plan.dac;
        d.dac=integer(required(s,"dac"),"dac",1,4);d.channel=integer(required(s,"channel"),"channel",0,7);
        d.waveform=wave(string(required(s,"waveform"),"waveform"));
        d.frequencyHz=real(required(s,"frequency_hz"),"frequency_hz",.000001,1e8);
        d.amplitudeV=real(required(s,"amplitude_v"),"amplitude_v",0,100);
        if(s.contains("offset_v"))d.offsetV=real(s.value("offset_v"),"offset_v",0,100);
        d.samples=integer(required(s,"samples_per_cycle"),"samples_per_cycle",1,125);
        d.fullScaleV=real(required(s,"full_scale_v"),"full_scale_v",.001,100);
        if(s.contains("pulse_duty_pct"))d.dutyPct=real(s.value("pulse_duty_pct"),"pulse_duty_pct",.01,99.99);
        (void)dacPeriod(d.clockHz,d.frequencyHz,d.samples);
        (void)dacWaveform(d.waveform,d.samples,d.amplitudeV,d.fullScaleV,d.dutyPct,d.offsetV);
        const auto t=object(required(root,"timing"),"timing");keys(t,{"baseline_ms","stimulation_ms","recovery_ms"});
        e.plan.preMs=integer(required(t,"baseline_ms"),"baseline_ms",0,3600000);
        e.plan.stimMs=integer(required(t,"stimulation_ms"),"stimulation_ms",100,3600000);
        e.plan.postMs=integer(required(t,"recovery_ms"),"recovery_ms",100,3600000);
        const auto o=object(required(root,"output"),"output");keys(o,{"directory","prefix"});
        e.outputDirectory=(base/path(string(required(o,"directory"),"directory"))).lexically_normal();
        e.prefix=string(required(o,"prefix"),"prefix");prefixValid(e.prefix);
        e.protocol=root;e.plan.requestedProtocol=root;e.plan.adcFullScale=e.scale;
        return e;
    }
    QJsonObject json(const QString& outputReference)const{
        using namespace experimentjson;
        QJsonObject p{{"enabled",plan.program},{"settling_ms",plan.settleMs}};
        if(plan.program){
            // Ensure the embedded parameters reproduce the exact working chain.
            const auto bits=spikeulike::generateBitSequence(chipFromSnapshot(plan.chipConfiguration));
            (void)packProgrammingBits(bits);
            if(!plan.bits.empty()&&bits!=plan.bits)throw std::runtime_error("Embedded chip configuration does not reproduce the working bitstream");
            p["configuration"]=plan.chipConfiguration;
        }
        const auto& d=plan.dac;
        return {{"schema_version",2},{"name",name},{"programming",p},
            {"acquisition",acquisition(plan.selection,scale)},
            {"stimulation",QJsonObject{{"dac",d.dac},{"channel",d.channel},{"waveform",waveName(d.waveform)},
                {"frequency_hz",d.frequencyHz},{"amplitude_v",d.amplitudeV},{"offset_v",d.offsetV},{"samples_per_cycle",d.samples},
                {"full_scale_v",d.fullScaleV},{"pulse_duty_pct",d.dutyPct}}},
            {"timing",QJsonObject{{"baseline_ms",plan.preMs},{"stimulation_ms",plan.stimMs},{"recovery_ms",plan.postMs}}},
            {"output",QJsonObject{{"directory",outputReference},{"prefix",prefix}}}};
    }
    std::filesystem::path newOutput()const{
        experimentjson::prefixValid(prefix);
        return outputDirectory/experimentjson::path(prefix+"_"+QDateTime::currentDateTimeUtc().toString("yyyyMMdd_HHmmss_zzz")+".xu5sig");
    }
};
}
