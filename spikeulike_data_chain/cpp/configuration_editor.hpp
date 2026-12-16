#pragma once
#include "programming_chain.hpp"
#include <optional>
#include <vector>

namespace spikeulike {

enum class Block { Buffers, Taxels, SaPad, Paer, Voltages, Biases };

struct BitRecord {
    std::size_t index;
    Block block;
    std::size_t unit;  // Index in the original JSON array, not transmission order.
    std::string field, label;
};

// Describes the existing encoder layout, without doing any electrical encoding.
std::vector<BitRecord> inspectLayout(const Configuration& config);
std::string unitName(const Configuration& config, Block block, std::size_t unit);
std::size_t unitCount(const Configuration& config, Block block);
boost::json::value parameter(const Configuration& config, Block block,
                             std::size_t unit, const std::string& key);

class ConfigurationEditor {
public:
    void load(const std::filesystem::path& directory);
    void load(Configuration config);
    void reload();
    void save(const std::filesystem::path& newDirectory) const;
    void edit(Block block, const std::vector<std::size_t>& units,
              const std::string& key, const boost::json::value& value);
    void reset();
    void undo();
    void redo();
    bool ready() const { return current_.has_value(); }
    bool dirty() const;
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    const Configuration& config() const { return current_.value().config; }
    const std::string& bits() const { return current_.value().bits; }
    const std::string& baselineBits() const { return original_.value().bits; }
    const std::vector<BitRecord>& layout() const { return layout_; }
private:
    struct Snapshot { Configuration config; std::string bits; };
    static Snapshot encode(Configuration config);
    void commit(Configuration candidate);
    std::optional<Snapshot> original_, current_;
    std::vector<Snapshot> undo_, redo_;
    std::vector<BitRecord> layout_;
};

} // namespace spikeulike
