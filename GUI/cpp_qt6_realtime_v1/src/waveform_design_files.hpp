#pragma once
#include "waveform_presets.hpp"
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>
#include <QtCore/QTextStream>
#include <QtCore/QLocale>

namespace xu5::waveformdesign {
inline double jsonNumber(const QJsonObject& obj,const QString& field){
    const auto value=obj.value(field);
    if(!value.isDouble()||!std::isfinite(value.toDouble()))throw std::invalid_argument("Missing or invalid waveform field: "+field.toStdString());
    return value.toDouble();
}
inline QJsonObject encodeDefinition(const Definition& def,double scale){
    QJsonObject out{{"format","xu5-waveform"},{"version",1},{"full_scale_v",scale}};
    if(def.mode==Mode::Sampled){
        validateSampled(def.sampled);out["mode"]="sampled";out["period_ticks"]=double(def.sampled.period);
        QJsonArray codes;for(auto code:def.sampled.samples)codes.append(int(code));out["codes"]=codes;
    }else{
        out["duration_s"]=def.duration;out["sample_rate_hz"]=def.rate;
        if(def.mode==Mode::Analytical){out["mode"]="analytical";out["expression"]=QString::fromStdString(def.formula);}
        else{
            out["mode"]="points";out["interpolation"]=def.interpolation==Interpolation::Step?"step":"linear";
            QJsonArray points;for(const auto& p:def.points)points.append(QJsonArray{p.phase,p.voltage});out["points"]=points;
        }
    }
    return out;
}
inline Definition decodeDefinition(const QJsonObject& obj,double scale){
    if(obj.value("format").toString()!="xu5-waveform"||jsonNumber(obj,"version")!=1||
       jsonNumber(obj,"full_scale_v")!=scale)
        throw std::invalid_argument("Unsupported waveform definition version or DAC full scale");
    Definition def;const auto mode=obj.value("mode").toString();
    if(mode=="sampled"){
        def.mode=Mode::Sampled;
        const double period=jsonNumber(obj,"period_ticks");
        if(period<DdrDacMinPeriod||period>std::numeric_limits<std::uint32_t>::max()||period!=std::floor(period))
            throw std::invalid_argument("Invalid sample period");
        if(!obj.value("codes").isArray())throw std::invalid_argument("Missing sampled codes");
        const auto codes=obj.value("codes").toArray();
        if(codes.size()<2||std::size_t(codes.size())>MaxSamples)throw std::invalid_argument("Invalid sampled code count");
        def.sampled.period=std::uint32_t(period);def.sampled.samples.reserve(std::size_t(codes.size()));
        for(const auto& code:codes){
            const double n=code.toDouble(-1);
            if(!code.isDouble()||!std::isfinite(n)||n<0||n>65535||n!=std::floor(n))throw std::invalid_argument("Invalid DAC code");
            def.sampled.samples.push_back(std::uint16_t(n));
        }
        validateSampled(def.sampled);return def;
    }
    def.duration=jsonNumber(obj,"duration_s");def.rate=jsonNumber(obj,"sample_rate_hz");
    // Match the editable UI's supported ranges and six decimal places: never
    // silently round/clamp a loaded definition into a different stimulus.
    if(def.duration<.000001||def.duration>3600||def.rate<.023284||def.rate>625000||
       std::abs(def.duration-std::round(def.duration*1e6)/1e6)>1e-12||
       std::abs(def.rate-std::round(def.rate*1e6)/1e6)>1e-10)
        throw std::invalid_argument("Duration or rate outside designer field precision/range");
    timing(def.duration,def.rate);
    if(mode=="analytical"){
        def.mode=Mode::Analytical;
        if(!obj.value("expression").isString())throw std::invalid_argument("Missing expression");
        def.formula=obj.value("expression").toString().toStdString();Expression expression(def.formula);
    }else if(mode=="points"){
        def.mode=Mode::Points;const auto interpolation=obj.value("interpolation").toString();
        if(interpolation=="linear")def.interpolation=Interpolation::Linear;
        else if(interpolation=="step")def.interpolation=Interpolation::Step;
        else throw std::invalid_argument("Unknown interpolation");
        if(!obj.value("points").isArray())throw std::invalid_argument("Missing control points");
        const auto points=obj.value("points").toArray();if(points.size()<2||std::size_t(points.size())>MaxPoints)throw std::invalid_argument("Invalid point count");
        def.points.clear();for(const auto& value:points){
            const auto pair=value.toArray();
            if(pair.size()!=2||!pair[0].isDouble()||!pair[1].isDouble())throw std::invalid_argument("Invalid control point");
            def.points.push_back({pair[0].toDouble(),pair[1].toDouble()});
        }
        validatePoints(def.points,scale);
    }else throw std::invalid_argument("Unknown waveform mode");
    return def;
}
inline Definition loadDefinition(const QString& path,double scale){
    QFile file(path);if(!file.open(QIODevice::ReadOnly))throw std::runtime_error(file.errorString().toStdString());
    constexpr qint64 limit=16*1024*1024;
    if(file.size()>limit)throw std::invalid_argument("Waveform definition exceeds 16 MiB");
    const auto bytes=file.read(limit+1);if(bytes.size()>limit||file.error()!=QFileDevice::NoError)
        throw std::runtime_error("Cannot read waveform definition");
    QJsonParseError err;const auto doc=QJsonDocument::fromJson(bytes,&err);
    if(err.error!=QJsonParseError::NoError||!doc.isObject())throw std::invalid_argument("Invalid waveform JSON");
    return decodeDefinition(doc.object(),scale);
}
inline void saveDefinition(const QString& path,const Definition& def,double scale){
    const auto bytes=QJsonDocument(encodeDefinition(def,scale)).toJson(def.mode==Mode::Sampled?QJsonDocument::Compact:QJsonDocument::Indented);
    QSaveFile file(path);file.setDirectWriteFallback(false);
    if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())
        throw std::runtime_error("Cannot save waveform definition: "+file.errorString().toStdString());
}
inline void exportCsv(const QString& path,const PreparedDdrSamples& data,double scale,DdrPlayback::Cancel cancel={}){
    validateSampled(data);
    QSaveFile file(path);file.setDirectWriteFallback(false);
    if(!file.open(QIODevice::WriteOnly))throw std::runtime_error(file.errorString().toStdString());
    QTextStream stream(&file);stream.setLocale(QLocale::c());stream.setRealNumberNotation(QTextStream::SmartNotation);stream.setRealNumberPrecision(17);
    stream<<"time_s,voltage_v\n";
    for(std::size_t i=0;i<data.samples.size();++i){
        if(i%4096==0&&cancel&&cancel())throw std::runtime_error("CSV export canceled");
        stream<<double(i)*data.period/DdrDacClockHz<<','<<data.samples[i]*scale/65535.<<'\n';
    }
    stream.flush();if((cancel&&cancel())||stream.status()!=QTextStream::Ok||!file.commit())
        throw std::runtime_error("Cannot finish CSV export");
}
} // namespace xu5::waveformdesign
