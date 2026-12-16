#include "programming_chain.hpp"
#include "config_decimal.hpp"
#include <boost/json/src.hpp> // Build Boost.JSON without a separate shared library.
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

namespace spikeulike {
namespace {
namespace json = boost::json;

json::value read(const std::filesystem::path& file) {
    std::ifstream input(file);
    if (!input) throw std::runtime_error("Cannot open " + file.string());
    json::parse_options options;
    options.numbers = json::number_precision::precise;
    return json::parse(std::string(std::istreambuf_iterator<char>(input), {}), {}, options);
}

void require(bool condition, const char* message) {
    if (!condition) throw std::invalid_argument(message);
}

bool flag(const json::value& value) {
    if (value.is_bool()) return value.as_bool();
    auto s = value.is_string() ? std::string(value.as_string()) : json::serialize(value);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (s == "true" || s == "1") return true;
    if (s == "false" || s == "0") return false;
    throw std::invalid_argument("Invalid boolean value");
}

bool flag(const json::object& object, const char* key, bool fallback) {
    const auto* value = object.if_contains(key);
    return value ? flag(*value) : fallback;
}

double number(const json::value& value) {
    if (value.is_number()) return value.to_number<double>();
    const auto s = std::string(value.as_string());
    return parseConfigDecimal(s);
}

double current(const json::value& value) {
    const auto s = std::string(value.as_string());
    require(s.size() > 1, "Current requires an SI suffix");
    const std::map<char, double> factors{{'f',1e-15},{'p',1e-12},{'n',1e-9},{'u',1e-6},{'m',1e-3}};
    const auto suffix = factors.find(s.back());
    require(suffix != factors.end(), "Invalid current suffix");
    const double x = parseConfigDecimal(s.substr(0,s.size()-1), "Invalid current") * suffix->second;
    require(std::isfinite(x) && x >= 0, "Invalid current");
    return x;
}

// Python round(): nearest integer, ties to even (not std::round).
double roundEven(double x) {
    const double lo = std::floor(x);
    const double frac = x - lo;
    return lo + (frac > 0.5 || (frac == 0.5 && std::fmod(lo,2.0) != 0.0));
}

char bit(bool value) { return value ? '1' : '0'; }

std::string lsb(unsigned value, int width) {
    std::string bits;
    for (int i=0; i<width; ++i) bits += bit((value >> i) & 1u);
    return bits;
}

std::string biasBits(const json::object& bias, const std::vector<double>& masters) {
    const double target = current(bias.at("current"));
    int best = -1, fraction = 0, used = 0;
    for (std::size_t i=0; i<masters.size(); ++i) {
        const double q = roundEven(target / (masters[i] / 256.0));
        if (!(q >= 0 && q < 256)) continue;
        int significant = 0;
        for (unsigned v=static_cast<unsigned>(q); v; v >>= 1) ++significant;
        if (significant > used) {
            best = static_cast<int>(i); fraction = static_cast<int>(q); used = significant;
        }
    }
    // Match the reference fallback behavior, including zero -> smallest nonzero.
    if (best < 0 && target < masters.front()/256.0) { best=0; fraction=1; }
    else if (best < 0 && target > masters.back()) { best=static_cast<int>(masters.size()-1); fraction=255; }
    require(best >= 0, "Current cannot be encoded by the reference algorithm");
    const auto type = bias.at("type").as_string();
    require(type == "n" || type == "p", "Bias type must be n or p");
    return std::string(1,bit(type=="n")) + lsb(fraction,8) + lsb(best,3);
}

// Match itertools.combinations order: cardinality first, then lexicographic.
void combinations(std::vector<unsigned>& masks, int next, int count, unsigned mask) {
    if (!count) { masks.push_back(mask); return; }
    for (int i=next; i<=8-count; ++i)
        combinations(masks,i+1,count-1,mask | (1u<<i));
}

std::string capacitorBits(double target, const std::array<double,8>& caps) {
    require(std::isfinite(target), "Invalid gain");
    std::vector<unsigned> masks;
    for (int n=1; n<8; ++n) combinations(masks,0,n,0);
    std::array<double,256> sums{};
    for (unsigned m : masks)
        for (int i=0; i<8; ++i) if (m & (1u<<i)) sums[m] += caps[i];

    double bestError = INFINITY, minRatio = INFINITY;
    unsigned bestNum=0, bestDen=0, minNum=0, minDen=0, unused=0;
    for (unsigned num : masks) {
        for (unsigned den : masks) {
            if (num & den) continue;
            const double ratio = sums[num] / sums[den];
            const double error = std::abs(ratio-target);
            if (!bestNum || error < bestError) {
                bestError=error; bestNum=num; bestDen=den; unused=255u & ~(num|den);
            }
            // The Python reference shares the unused mask with the minimum-ratio
            // search. Preserve that behavior for bit-for-bit compatibility.
            if (ratio < minRatio) {
                minRatio=ratio; minNum=num; minDen=den; unused=255u & ~(num|den);
            }
        }
    }
    if (target < minRatio) { bestNum=minNum; bestDen=minDen; }
    std::string bits;
    for (int i=7; i>=0; --i) {
        const unsigned m=1u<<i;
        bits += bit(!(unused&m) && (bestDen&m));
        bits += bit(!(unused&m) && (bestNum&m));
    }
    return bits;
}

std::string voltageBits(double voltage, double vdda) {
    require(std::isfinite(vdda) && vdda>0 && voltage>=0 && voltage<=vdda, "Voltage outside supply range");
    const unsigned code=static_cast<unsigned>(roundEven(255.0*voltage/vdda));
    return lsb(code ^ ((code<<1)&255u),8);
}

void validateNames(const json::array& rows, std::size_t size) {
    require(rows.size()==size, "Unexpected circuit count");
    std::set<std::string> names;
    for (const auto& row : rows)
        require(names.insert(std::string(row.as_object().at("name").as_string())).second,
                "Duplicate circuit name");
}
} // namespace

Configuration Configuration::load(const std::filesystem::path& directory) {
    return {read(directory/"global.json").as_object(),
            read(directory/"biases.json").as_array(),
            read(directory/"voltages.json").as_array(),
            read(directory/"taxels.json").as_array()};
}

std::string generateBitSequence(const Configuration& config) {
    const auto& g=config.global;
    validateNames(config.taxels,66);
    validateNames(config.voltages,6);
    validateNames(config.biases,65);

    std::array<double,8> caps{1,1,2,4,8,16,32,64};
    if (const auto* v=g.if_contains("capacitances_array")) {
        const auto& values=v->as_array();
        require(values.size()==8,"Expected eight capacitors");
        for (std::size_t i=0;i<caps.size();++i) caps[i]=number(values[i]);
    }
    for (double c : caps) require(std::isfinite(c) && c>0,"Invalid capacitance");

    std::vector<double> masters;
    const json::array defaults{"70p","550p","4.45n","35n","0.28u","2.25u"};
    const auto* mc=g.if_contains("master_currents");
    for (const auto& v : mc ? mc->as_array() : defaults) masters.push_back(current(v));
    std::sort(masters.begin(),masters.end());
    require(!masters.empty() && masters.size()<=8 && masters.front()>0 &&
            std::adjacent_find(masters.begin(),masters.end())==masters.end(),
            "Expected one to eight distinct positive master currents");

    std::map<double,std::string> gains;
    auto gainBits=[&](const json::object& amp) -> const std::string& {
        double gain=number(amp.at("gain"));
        require(std::isfinite(gain),"Invalid gain");
        auto it=gains.find(gain);
        if (it==gains.end()) it=gains.emplace(gain,capacitorBits(gain,caps)).first;
        return it->second;
    };
    auto enabled=[](const json::value& v) { return bit(!flag(v.as_object().at("disable"))); };

    std::string bits;
    if (const auto* buffers=g.if_contains("output_buffer_bits")) {
        const auto& values=buffers->as_array();
        require(values.size()==23,"Expected 23 output buffer bits");
        for (const auto& value : values) bits += bit(value.as_bool());
    } else bits = std::string(23,bit(flag(g,"output_buffers_enabled",true)));
    for (auto it=config.taxels.rbegin();it!=config.taxels.rend();++it) {
        const auto& t=it->as_object();
        bits += enabled(t.at("SNBL"));
        bits += enabled(t.at("FA"));
        bits += gainBits(t.at("FA").as_object());
        bits += gainBits(t.at("SA").as_object());
        bits += enabled(t.at("SA"));
        bits += bit(!flag(t.at("SA").as_object().at("sweep_direction_up")));
        bits += enabled(t.at("PSEUDO"));
        bits += enabled(t.at("ACE"));
    }
    bits += bit(flag(g,"sa_direct_pad",false));
    if (const auto* paer=g.if_contains("paer_bits")) {
        const auto& values=paer->as_array();
        require(values.size()==5,"Expected five PAER bits");
        for (const auto& value : values) bits += bit(value.as_bool());
    } else bits += std::string(5,bit(flag(g,"paer_enabled",true)));

    const double vdda=g.if_contains("vdda") ? number(g.at("vdda")) : 1.8;
    for (auto it=config.voltages.rbegin();it!=config.voltages.rend();++it) {
        const auto& v=it->as_object();
        bits += bit(flag(v.at("buffer")));
        bits += voltageBits(number(v.at("voltage")),vdda);
    }
    for (const auto& bias : config.biases) bits += biasBits(bias.as_object(),masters);
    require(bits.size()==3371,"Unexpected programming chain length");
    return bits;
}
} // namespace spikeulike
