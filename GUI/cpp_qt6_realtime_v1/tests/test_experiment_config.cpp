#ifdef NDEBUG
#undef NDEBUG
#endif
#include "experiment_config.hpp"
#include "configuration_editor.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QTemporaryDir>
#include <cassert>
using namespace xu5;
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);
    assert(argc==2);
    QTemporaryDir tmp;assert(tmp.isValid());
    const auto root=experimentjson::path(tmp.path());
    const auto file=root/"experiment.json";
    ExperimentFile original;
    original.name="test";
    original.plan.program=true;
    original.plan.dac.waveform=Wave::Triangle;
    original.plan.dac.frequencyHz=2;
    original.plan.dac.amplitudeV=.5;
    original.plan.dac.offsetV=.3;
    original.plan.selection.addAdcSignal("sa.mem");
    original.plan.selection.addAerTaxel(12,{AerCircuit::SA});
    original.scale={{2.5,2.5,1.8,1.8}};
    const auto configPath=std::filesystem::absolute(std::filesystem::u8path(argv[1]));
    original.plan.chipConfiguration=experimentjson::chipSnapshot(spikeulike::Configuration::load(configPath));
    original.plan.bits=spikeulike::generateBitSequence(spikeulike::Configuration::load(configPath));
    auto json=original.json("results");
    // Legacy files still resolve external configuration directories.
    json["schema_version"]=1;
    auto programming=json.value("programming").toObject();
    programming["configuration"]=experimentjson::qpath(configPath);
    json["programming"]=programming;
    // Include both readable names and numeric channel/address selections.
    auto acquisition=json.value("acquisition").toObject();
    acquisition["adc_signals"]=QJsonArray{"input_stage.in_insulated","sa.mem"};
    acquisition["aer"]=QJsonArray{QJsonObject{{"taxel",12},{"circuits",QJsonArray{"FA","SA"}}}};
    json["acquisition"]=acquisition;
    experimentjson::write(file,json);
    auto loaded=ExperimentFile::load(file);
    assert(loaded.plan.bits.size()==3371);
    assert(loaded.plan.bits==spikeulike::generateBitSequence(spikeulike::Configuration::load(configPath)));
    assert(loaded.plan.chipConfiguration.value("taxels").toArray().size()==66);
    assert(loaded.plan.selection.adcChannels[2]==((1u<<7)|(1u<<1)));
    assert(loaded.plan.selection.aerAddresses.count()==3);
    assert(loaded.plan.selection.aerAddresses.test(aerAddress(12,AerCircuit::SA)));
    assert(loaded.plan.dac.waveform==Wave::Triangle&&loaded.plan.dac.frequencyHz==2);
    assert(loaded.plan.dac.offsetV==.3);
    assert(loaded.scale==original.scale);
    assert(loaded.outputDirectory==(root/"results"));
    assert(loaded.newOutput().parent_path()==loaded.outputDirectory);
    assert(!std::filesystem::exists(loaded.outputDirectory));
    auto roundtrip=loaded.json("results");
    assert(roundtrip.value("schema_version").toInt()==2);
    assert(roundtrip.value("programming").toObject().value("configuration").isObject());
    // Move the recipe to a new directory without copying any chip files.
    const auto portable=root/"portable";
    std::filesystem::create_directory(portable);
    experimentjson::write(portable/"experiment.json",roundtrip);
    const auto moved=ExperimentFile::load(portable/"experiment.json");
    assert(moved.chipDirectory.empty()&&moved.plan.bits==loaded.plan.bits);
    assert(moved.outputDirectory==portable/"results");
    assert(std::filesystem::directory_iterator(portable)->path().filename()=="experiment.json");
    spikeulike::ConfigurationEditor editor;
    editor.load(experimentjson::chipFromSnapshot(moved.plan.chipConfiguration));
    assert(editor.bits()==loaded.plan.bits&&!editor.dirty());
    const auto enabled=spikeulike::parameter(editor.config(),spikeulike::Block::Taxels,0,"fa_enabled").as_bool();
    editor.edit(spikeulike::Block::Taxels,{0},"fa_enabled",!enabled);
    assert(editor.dirty()&&editor.bits()!=loaded.plan.bits);
    auto edited=moved;edited.plan.bits=editor.bits();
    edited.plan.chipConfiguration=experimentjson::chipSnapshot(editor.config());
    experimentjson::write(portable/"experiment.json",edited.json("results"));
    assert(ExperimentFile::load(portable/"experiment.json").plan.bits==edited.plan.bits);
    editor.reload();
    assert(editor.bits()==loaded.plan.bits&&!editor.dirty()&&!editor.canUndo()&&!editor.canRedo());
    experimentjson::write(file,roundtrip);
    const auto again=ExperimentFile::load(file);
    assert(again.plan.bits==loaded.plan.bits&&again.plan.selection.adcChannels==loaded.plan.selection.adcChannels);
    assert(again.plan.selection.aerAddresses==loaded.plan.selection.aerAddresses);
    assert(again.plan.dac.offsetV==.3);
    auto legacy=roundtrip;auto legacyDac=legacy.value("stimulation").toObject();
    legacyDac.remove("offset_v");legacy["stimulation"]=legacyDac;
    experimentjson::write(file,legacy);
    assert(ExperimentFile::load(file).plan.dac.offsetV==0);
    auto reject=[&](QJsonObject bad){
        experimentjson::write(file,bad);bool failed=false;
        try{(void)ExperimentFile::load(file);}catch(const std::exception&){failed=true;}
        assert(failed);
    };
    auto bad=json;bad["schema_version"]=3;reject(bad);
    bad=json;bad["schema_version"]=2;reject(bad); // path is not a v2 snapshot
    bad=roundtrip;bad["schema_version"]=1;reject(bad); // object is not a v1 path
    bad=roundtrip;auto prog=bad.value("programming").toObject();
    auto chip=prog.value("configuration").toObject();chip.remove("taxels");
    prog["configuration"]=chip;bad["programming"]=prog;reject(bad);
    bad=roundtrip;prog=bad.value("programming").toObject();
    chip=prog.value("configuration").toObject();chip["taxels"]=QJsonArray{};
    prog["configuration"]=chip;bad["programming"]=prog;reject(bad);
    bad=json;auto dac=bad.value("stimulation").toObject();dac["channel"]=8;bad["stimulation"]=dac;reject(bad);
    bad=json;dac=bad.value("stimulation").toObject();dac["amplitude_v"]=2.;bad["stimulation"]=dac;reject(bad);
    bad=json;dac=bad.value("stimulation").toObject();dac["offset_v"]=1.4;bad["stimulation"]=dac;reject(bad);
    bad=json;dac=bad.value("stimulation").toObject();dac["offset_v"]=-.1;bad["stimulation"]=dac;reject(bad);
    bad=json;auto acq=bad.value("acquisition").toObject();acq["adc_signals"]=QJsonArray{"unknown.signal"};bad["acquisition"]=acq;reject(bad);
    bad=json;bad["acquisition"]=QJsonObject{};reject(bad);
    bad=json;auto output=bad.value("output").toObject();output["prefix"]="../wrong";bad["output"]=output;reject(bad);
    original.plan.program=false;
    experimentjson::write(file,original.json("results"));
    const auto skipped=ExperimentFile::load(file);
    assert(!skipped.plan.program&&skipped.plan.bits.empty()&&skipped.plan.chipConfiguration.isEmpty());
    assert(!experimentjson::read(file).value("programming").toObject().contains("configuration"));
}
