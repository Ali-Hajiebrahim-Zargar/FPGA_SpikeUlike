#pragma once
#include "unified_recording.hpp"
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>

namespace xu5 {
namespace recordingjson {
inline QJsonValue exact(std::uint64_t value){return QString::number(qulonglong(value));}
inline QJsonValue null(){return QJsonValue(QJsonValue::Null);}
inline QJsonObject timePoint(const RecordingTimePoint& point){
    return {{"version",int(point.version)},{"tick_ps",exact(point.tickPs)},
            {"fpga_ticks",exact(point.timestamp)},{"received_host_ns",exact(point.hostNs)}};
}
inline QJsonObject span(const RecordingTimeSpan& s){
    QJsonObject result;
    result["first_accepted"]=s.first?QJsonValue(timePoint(*s.first)):null();
    result["last_accepted"]=s.last?QJsonValue(timePoint(*s.last)):null();
    const bool v4=s.first&&s.v4Only;
    result["min_v4_ticks"]=v4?exact(s.minV4):null();
    result["max_v4_ticks"]=v4?exact(s.maxV4):null();
    return result;
}
inline QJsonObject configuration(const RecordedAdcConfiguration& c){
    QJsonObject result{
        {"queued_pair_mask",c.pairs?QJsonValue(int(*c.pairs)):null()},
        {"queued_conversion_period_ticks",c.period?QJsonValue(double(*c.period)):null()},
        {"target_channel_rate_hz",c.targetHz>0?QJsonValue(c.targetHz):null()},
        {"last_host_observation_ns",c.hostNs?exact(c.hostNs):null()}};
    result["queued_nominal_channel_rate_hz"]=c.pairs&&*c.pairs&&c.period&&*c.period>=AdcMinPeriod?
        QJsonValue(adcChannelRate(*c.pairs,*c.period)):null();
    return result;
}
inline QJsonValue readback(const std::optional<RecordedAdcStatus>& s,unsigned field){
    if(!s)return null();
    QJsonObject result{{"raw_value",double(s->value)},{"response_fpga_ticks",exact(s->timestamp)},
                       {"received_host_ns",exact(s->hostNs)}};
    if(field==0){
        result["active_pair_mask"]=int(adcPairMaskFromWire(Byte(s->value>>24)));
        result["busy"]=bool(s->value&(1u<<17));result["configuration_error"]=bool(s->value&(1u<<16));
        result["fifo_level"]=int(std::uint16_t(s->value));
    }else if(field==1)result["conversion_period_ticks"]=double(s->value);
    else result["dropped_conversions"]=double(s->value);
    return result;
}
inline QJsonObject readbacks(const std::array<std::optional<RecordedAdcStatus>,3>& fields){
    QJsonObject result{{"state",readback(fields[0],0)},{"period",readback(fields[1],1)},{"drops",readback(fields[2],2)}};
    const auto mask=fields[0]?adcPairMaskFromWire(Byte(fields[0]->value>>24)):Byte(0);
    // Different register reads need not describe the same instantaneous configuration.
    result["inferred_channel_rate_hz"]=mask&&fields[1]&&fields[1]->value>=AdcMinPeriod?
        QJsonValue(adcChannelRate(mask,fields[1]->value)):null();
    return result;
}
inline QJsonObject upload(const RecordedDdrUpload& u){
    return {{"period_ticks",double(u.period)},{"sample_count",double(u.samples)},{"crc32",double(u.crc)},
            {"loop",u.loop},{"nominal_sample_rate_hz",double(DdrDacClockHz)/u.period},{"confirmed_host_ns",exact(u.hostNs)}};
}
inline QJsonObject ddrEvent(const RecordedDdrEvent& e){
    const char* name=e.op==DdrOp::Commit?"upload":e.op==DdrOp::Start?"start":e.op==DdrOp::Stop?"stop":"query";
    const bool group=e.op==DdrOp::Start||e.op==DdrOp::Stop;
    QJsonObject result{{"type","ddr_dac"},{"operation",name},{"dac",e.dac},
        {group?"channel_mask":"channel",e.argument},{"requested_host_ns",exact(e.requestedNs)},
        {"observed_host_ns",exact(e.observedNs)},{"acknowledged",bool(e.reply&&e.reply->status==0)}};
    if(!e.error.empty())result["error"]=QString::fromStdString(e.error);
    if(e.upload)result["upload"]=upload(*e.upload);
    if(e.reply){
        const auto& r=*e.reply;
        result["token"]=int(r.token);result["status"]=int(r.status);result["origin"]=r.ps?"PS":"PL";
        // START/STOP counters and flags describe bank channel 0, not the mask.
        // Do not mistake COMMIT/START/STOP response time for an LDAC edge.
        if(e.op==DdrOp::Query){
            result["flags"]=int(r.flags);result["fault_flags"]=int(r.faults);
            result["ddr"]=r.ddr();result["armed"]=r.armed();result["running"]=r.running();
            result["finished"]=r.finished();result["stopped"]=r.stopped();result["loop"]=r.looping();
            result["faulted"]=r.faulted();
            result["samples_total"]=double(r.total);result["samples_applied"]=double(r.applied);
            result["samples_remaining"]=double(r.remaining);
            result["last_ldac_fpga_ticks"]=r.timestampValid()?exact(r.timestamp):null();
        }
    }
    return result;
}
inline QJsonObject hardware(const RecordingHardwareSnapshot& snapshot,const std::array<std::uint16_t,4>& selected){
    QJsonArray adc,ddr;
    for(int i=0;i<4;++i)if(selected[i])adc.append(QJsonObject{{"adc",i+1},
        {"configuration",configuration(snapshot.adc[i])},{"latest_readback",readbacks(snapshot.adcReadbacks[i])}});
    for(int i=0;i<32;++i)if(snapshot.ddrUploads[i]||snapshot.ddrQueries[i]){
        QJsonObject item{{"dac",i/8+1},{"channel",i%8}};
        if(snapshot.ddrUploads[i])item["last_confirmed_upload"]=upload(*snapshot.ddrUploads[i]);
        if(snapshot.ddrQueries[i])item["last_query"]=ddrEvent(*snapshot.ddrQueries[i]);
        ddr.append(item);
    }
    return {{"adc",adc},{"ddr_dac",ddr}};
}
inline QJsonObject synchronization(const UnifiedRecordingStatus& s,const RecordingSynchronization& sync,
                                    bool final,bool continuous){
    const auto& t=s.timing.all;
    // Accepted anchors describe the actual binary record order when writing
    // completes. Replay uses the minimum timestamp, not first receive order.
    const bool aligned=final&&continuous&&s.phase==UnifiedRecordingPhase::Completed&&s.fpgaTimeError.empty()&&
        s.writer.dropped==0&&s.writer.written==s.adcSamplesAccepted+s.aerEventsAccepted&&t.first&&t.v4Only;
    QJsonObject root{{"version",1},{"record_time_bounds",span(t)},
        {"v4_tick_ps",exact(10000)},{"v4_replay_origin_ticks",aligned?exact(t.minV4):null()},
        {"v4_alignment_available",aligned},
        {"hardware_at_start",hardware(sync.start,s.selection.adcChannels)},
        {"hardware_at_end",sync.sealed?QJsonValue(hardware(sync.end,s.selection.adcChannels)):null()},
        {"omitted_control_observations",exact(sync.omitted)},
        {"clock_note","One V4 FPGA counter; ADC conversion start, AER event capture, DAC QUERY last LDAC. No PC clock synchronization or proof of simultaneous analog transitions."},
        {"control_note","Host-observed commands/acknowledgements, not readback unless explicitly labelled. ADC readbacks are independent register replies, possibly stale, not boundary-aligned."}};
    QJsonArray sources,events,readbackWindows;
    for(int i=0;i<5;++i)if(s.timing.sources[i].first){
        auto item=span(s.timing.sources[i]);item["source"]=i+5;sources.append(item);
    }
    for(const auto& e:sync.events){
        if(const auto* adc=std::get_if<RecordedAdcEvent>(&e)){
            const char* kind=adc->kind==RecordedAdcEvent::Kind::Queued?"queued":
                adc->kind==RecordedAdcEvent::Kind::TargetChanged?"target_changed":"unknown";
            events.append(QJsonObject{{"type","adc_configuration"},{"adc",adc->adc},
                {"observation",kind},{"configuration",configuration(adc->configuration)}});
        }else events.append(ddrEvent(std::get<RecordedDdrEvent>(e)));
    }
    for(int i=0;i<4;++i)if(s.selection.adcChannels[i]){
        const auto& first=sync.firstAdcReadback[i];
        const auto& last=sync.lastAdcReadback[i];
        QJsonObject item{{"adc",i+1},{"first_during_recording",readbacks(first)},{"last_during_recording",readbacks(last)}};
        // An observed counter increase over two readings, not an estimate of
        // losses across the entire session. A reset/wrap invalidates the delta.
        item["observed_dropped_conversion_delta"]=continuous&&first[2]&&last[2]&&
            last[2]->hostNs>first[2]->hostNs&&last[2]->timestamp>=first[2]->timestamp&&last[2]->value>=first[2]->value?
            QJsonValue(double(last[2]->value-first[2]->value)):null();
        readbackWindows.append(item);
    }
    root["source_time_bounds"]=sources;root["control_observations"]=events;root["adc_readback_windows"]=readbackWindows;
    return root;
}
} // namespace recordingjson
} // namespace xu5
